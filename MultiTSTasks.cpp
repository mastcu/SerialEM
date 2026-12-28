// MultiTSTasks.cpp  - module for more complex tasks related to multiple tilt series
//
// Copyright (C) 2008-2109-2026 by the Regents of the University of
// Colorado.  See Copyright.txt for full notice of copyright and limitations.
//
// Author: David Mastronarde
//

#include "stdafx.h"
#include "SerialEM.h"
#include "SerialEMDoc.h"
#include "SerialEMView.h"
#include ".\MultiTSTasks.h"
#include "ComplexTasks.h"
#include "EMscope.h"
#include "ShiftManager.h"
#include "BeamAssessor.h"
#include "TSController.h"
#include "NavigatorDlg.h"
#include "CameraController.h"
#include "AutocenSetupDlg.h"
#include "VPPConditionSetup.h"
#include "ProcessImage.h"
#include "ParticleTasks.h"
#include "TSRangeDlg.h"
#include "TSViewRange.h"
#include "FocusManager.h"
#include "Utilities\XCorr.h"
#include "Image\KStoreIMOD.h"
#include "Shared\b3dutil.h"
#include "Shared\autodoc.h"

#if defined(_DEBUG) && defined(_CRTDBG_MAP_ALLOC)
#define new DEBUG_NEW
#endif

enum {TRACK_SHOT_DONE, SCREEN_DROPPED, START_WAITING, DOSE_DONE, TILT_RESTORED,
  SCREEN_RESTORED, ALIGN_TRACK_SHOT, RESET_SHIFT_DONE};

enum {TSR_ZERO_SHOT_DONE, TSR_EUCEN_DONE, TSR_AUTOFOCUS, TSR_TAKE_IMAGE, TSR_IMAGE_DONE,
TSR_BACK_AT_ZERO, TSR_ALIGN_ZERO_SHOT};

enum {
  CPP_VISIT_NAV_POS, CPP_GOTO_NEXT_POS, CPP_NEXT_POS_WAIT, CPP_DROP_SCREEN,
  CPP_START_EXPOSURE, CPP_RETURN_TO_POS, CPP_TRACK_SHOT, CPP_RESTORE_SCREEN, CPP_FINISHED
};


#define MAX_STEPS 20

CMultiTSTasks::CMultiTSTasks(void)
{
  SEMBuildTime(__DATE__, __TIME__);
  mWinApp = (CSerialEMApp *)AfxGetApp();
  mImBufs = mWinApp->GetImBufs();
  mCkParams = mWinApp->GetCookParams();
  mTrParams = mWinApp->GetTSRangeParams();
  mCooking = false;
  mNumDoseReports = 10;
  mMinCookField = 8.;
  mCkISLimit = 2.0f;
  mCkNumAlignSteps = 7;
  mCkAlignStep = 0.02f;
  mCkNumStepCuts = 2;
  mCkProbeOrAlpha = -999;
  mAutoCentering = false;
  mAutoCenUseMagInd = 0;
  mRangeConsets[0] = TRIAL_CONSET;
  mRangeConsets[1] = RECORD_CONSET;
  mRangeConsets[2] = -1;
  mRangeConsets[3] = VIEW_CONSET;
  mRangeConsets[4] = TRIAL_CONSET;
  mRangeConsets[5] = PREVIEW_CONSET;
  mMaxTrStackMemory = 320;
  mAssessingRange = false;
  mTrMeanCrit = 0.25f;
  mTrPrevMeanCrit = 0.17f;
  mTrFirstMeanCrit = 0.125;
  mTrMaxAngleErr = 1.;
  mRangeViewer = NULL;
  mTrAutoLowAngle = mTrAutoHighAngle = mTrUserLowAngle = mTrUserHighAngle = -999.;
  mTiltRangeLowStamp = 0.;
  mTiltRangeHighStamp = 0.;
  mAcPostSettingDelay = 200;
  mUseEasyAutocen = false;
  mAutoCenIterate = false;
  mAutoCenIterThresh = 0.1f;
  mBfcCopyIndex = -1;
  mBfcDoingCopy = 0;
  mBfcStopFlag = false;
  mBfcIgnoreNextStop = false;
  mBaiSavedViewMag = -9;
  mSkipNextBeamShift = false;
  mVppParams.lowDoseArea = -1;
  mVppParams.magIndex = -1;
  mVppParams.probeMode = 1;
  mVppParams.alpha = -999;
  mVppParams.spotSize = 3;
  mVppParams.intensity = 0.5f;
  mVppParams.whichSettings = 0;
  mVppParams.seconds = 100;
  mVppParams.nanoCoulombs = 50;
  mVppParams.timeInstead = false;
  mVppParams.useNearestNav = false;
  mVppParams.navText = "VPPC";
  mVppParams.useNavNote = false;
  mVppParams.postMoveDelay = 15;
  mMinNavVisitField = 8.;
  mConditioningVPP = false;
  mAutoCenFOVLimit = 1.f;
}

CMultiTSTasks::~CMultiTSTasks(void)
{
  ClearAutocenParams();
}

void CMultiTSTasks::ClearAutocenParams()
{
  AutocenParams *parmP;
  for (int index = 0; index < mAcParamArray.GetSize(); index++) {
    parmP = mAcParamArray[index];
    delete parmP;
  }
  mAcParamArray.SetSize(0);
}

// Set module pointers
void CMultiTSTasks::Initialize(void)
{
  mScope = mWinApp->mScope;
  mCamera = mWinApp->mCamera;
  mComplexTasks = mWinApp->mComplexTasks;
  mShiftManager = mWinApp->mShiftManager;
  mBeamAssessor = mWinApp->mBeamAssessor;
  mBufferManager = mWinApp->mBufferManager;
}

// Start the cooking operation
int CMultiTSTasks::StartCooker(void)
{
  int targetSize = B3DMAX(512, mCamera->TargetSizeForTasks());
  int mDoseTimeout = 0;
  double dose, stretch;
  ControlSet  *conSet = mWinApp->GetConSets() + TRACK_CONSET;

  if (mCkParams->timeInstead && mCkParams->minutes <= 0. || !mCkParams->timeInstead &&
    (mCkParams->magIndex <= 0 || mCkParams->spotSize <= 0 || mCkParams->intensity < 0)) {
    SEMMessageBox("Parameters for cooking are not defined - run Cooker Setup",
      MB_EXCLAME);
    return 1;
  }

  if (!mCkParams->timeInstead) {
    dose = mWinApp->mBeamAssessor->GetElectronDose(mCkParams->spotSize,
      mCkParams->intensity, 1.);
    if (!dose) {
      SEMMessageBox("Dose is not calibrated for the selected spot size and intensity"
        "\n\nRun Cooker Setup to see what settings have a calibrated dose,\n"
        "calibrate the dose, \nor just use a timed exposure instead", MB_EXCLAME);
      return 1;
    }

    // Set the timeout to something past the expected time
    mDoseTimeout = (int)(1200 * mCkParams->targetDose / dose);
    mExpectedMin = mCkParams->targetDose / (60. * dose);
  } else
    mExpectedMin = mCkParams->minutes;

  // Record current conditions and determine whether to tilt
  mCkIntensity = mScope->GetIntensity();
  mCkMagInd = mScope->GetMagIndex();
  mCkSpot = mScope->GetSpotSize();
  GetProbeOrAlpha(mCkProbeOrAlpha);
  mCkDoTilted = false;
  if (mCkParams->cookAtTilt) {
    mCkTiltAngle = mScope->GetTiltAngle();
    stretch = cos(DTOR * mCkTiltAngle) / cos(DTOR * mCkParams->tiltAngle);
    mCkDoTilted = stretch < 0.95 || stretch > 1.05;
  }
  mCkLowDose = mWinApp->LowDoseMode();
  if (mCkLowDose)
    mWinApp->mLowDoseDlg.SetLowDoseMode(false);
  mWinApp->mScopeStatus.SetWatchDose(true);
  mDoseStart = mWinApp->mScopeStatus.GetFullCumDose();
  mDoseNextReport = (mCkParams->timeInstead ? mCkParams->minutes : mCkParams->targetDose)
    / mNumDoseReports;

  mCooking = true;
  mAcquiring = mTilting = mMovingScreen = mWaitingForDose = mResettingShift = false;
  mDidReset = mLoweredMag = false;
  mWinApp->UpdateBufferWindows();
  mWinApp->SetStatusText(MEDIUM_PANE, "COOKING SPECIMEN");

  // Start with tracking image if called for
  if (mCkParams->trackImage) {
    mComplexTasks->MakeTrackingConSet(conSet, targetSize);
    mCamera->SetRequiredRoll(2);
    StartTrackingShot(true, TRACK_SHOT_DONE);
    return 0;
  }

  // Check screen and see if tilt needed
  if (mScope->GetScreenPos() != spDown || mCkDoTilted)
    CookerNextTask(TRACK_SHOT_DONE);
  else
    CookerNextTask(START_WAITING);
  return 0;
}

// Do the next task
void CMultiTSTasks::CookerNextTask(int param)
{
  double shiftX, shiftY;
  float scaleMax;
  if (!mCooking)
    return;

  switch(param) {

    // Starting out or after acquire: save buffer, clear flags
    case TRACK_SHOT_DONE:
      if (mAcquiring) {
        mImBufs->mCaptured = BUFFER_TRACKING;
        mComplexTasks->RestoreMagIfNeeded();
        //mBufferManager->CopyImageBuffer(6, 0);  // For testing
      }
      mAcquiring = false;
      mLoweredMag = false;

      // Set state before dropping the screen
      mScope->SetMagIndex(mCkParams->magIndex);
      mScope->DelayedSetIntensity(mCkParams->intensity, GetTickCount(),
        mCkParams->spotSize);
      mScope->SetSpotSize(mCkParams->spotSize);
      SetProbeOrAlpha(mCkParams->probeOrAlpha);
      if (mScope->GetScreenPos() != spDown) {
        TiltAndMoveScreen(false, mCkParams->tiltAngle, true, spDown);
        mWinApp->AddIdleTask(TASK_COOKER, mCkDoTilted ? SCREEN_DROPPED : START_WAITING,
          60000);
        return;
      }
      if (mCkDoTilted) {
        TiltAndMoveScreen(true, mCkParams->tiltAngle, false, spDown);
        mWinApp->AddIdleTask(TASK_COOKER, START_WAITING, 60000);
        return;
      }
      // DROP THROUGH TO WAITING

      // Waiting: clear flags, then just start the task
    case START_WAITING:
      mTilting = false;
      mMovingScreen = false;
      mDoseTime = GetTickCount();
      mWaitingForDose = true;
      mWinApp->AddIdleTask(TASK_COOKER, DOSE_DONE, mDoseTimeout);
      TimeToSimplePane(mExpectedMin);
      if (!mCkParams->timeInstead)
        mExpectedMin = 0;
      return;

    case SCREEN_DROPPED:
      mMovingScreen = false;
      TiltAndMoveScreen(true, mCkParams->tiltAngle, false, spDown);
      mWinApp->AddIdleTask(TASK_COOKER, START_WAITING, 60000);
      return;

      // When done, tilt back if needed, raise screen unconditionally
    case DOSE_DONE:
      mWaitingForDose = false;
      mWinApp->SetStatusText(SIMPLE_PANE, "");
      if (mCkDoTilted) {
        TiltAndMoveScreen(true, mCkTiltAngle, false, spUp);
        mCkDoTilted = false;
        mWinApp->AddIdleTask(TASK_COOKER, TILT_RESTORED, 60000);
        return;
      }
      // FALL THROUGH to TILT_RESTORED

    case TILT_RESTORED:
      TiltAndMoveScreen(false, mCkTiltAngle, true, spUp);
      mWinApp->AddIdleTask(TASK_COOKER, SCREEN_RESTORED, 60000);
      return;

      // After restoring screen/tilt, restore beam, take track shot if needed
    case SCREEN_RESTORED:
      mTilting = false;
      mMovingScreen = false;
      RestoreScopeState();
      if (mCkParams->trackImage) {
        StartTrackingShot(true, ALIGN_TRACK_SHOT);
        return;
      }

      // Otherwise it is done
      StopCooker();
      break;

      // Align tracking shot and reset image shift if it is high
    case ALIGN_TRACK_SHOT:
      mAcquiring = false;
      //mBufferManager->CopyImageBuffer(mDidReset ? 8 : 7, 0); // for testing
      mImBufs->mCaptured = BUFFER_TRACKING;
      if (AlignWithScaling(mDidReset ? 2 : 1, true, scaleMax)) {
        SEMMessageBox(_T("Failure to autoalign after cooking specimen"));
        StopCooker();
        return;
      }
      if (!mDidReset) {
        mScope->GetImageShift(shiftX, shiftY);
        if (mShiftManager->RadialShiftOnSpecimen(shiftX, shiftY,
          mScope->FastMagIndex()) > mCkISLimit) {
          if (mShiftManager->ResetImageShift(true, false)) {
            CookerCleanup(1);
            return;
          }
          mResettingShift = true;
          mWinApp->AddIdleTask(TASK_COOKER, RESET_SHIFT_DONE, 0);
          return;
        }
      }

      // Otherwise again it is done
      StopCooker();
      break;

      // After reset image shift, redo the tracking shot and align
    case RESET_SHIFT_DONE:
      mDidReset = true;
      mResettingShift = false;
      StartTrackingShot(false, ALIGN_TRACK_SHOT);
      return;
  }

}

// The busy function actually watches for the dose too
int CMultiTSTasks::TaskCookerBusy(void)
{
  double diff, dose, togo;
  CString report;
  if (!mCooking)
    return 0;
  if (mAcquiring)
    return mCamera->CameraBusy() ? 1 : 0;
  if (mResettingShift)
    return mShiftManager->ResettingIS() ? 1 : 0;
  if (mTilting || mMovingScreen) {

    // Check busy only if was busy last time
    if (mTilting && mStageBusy > 0)
      mStageBusy = mScope->StageBusy();
    if (mMovingScreen && mScreenBusy > 0)
      mScreenBusy = mScope->ScreenBusy();

    //If either still busy, it's busy
    if (mScreenBusy > 0 || mStageBusy > 0)
      return 1;

    // If either errored, it's an error
    if (mScreenBusy < 0 || mStageBusy < 0)
      return -1;
    return 0;
  }

  // If accumulating dose: do periodic reports
  if (mWaitingForDose) {

    if (mCkParams->timeInstead) {
      diff = SEMTickInterval(mDoseTime) / 60000.;
      togo = mCkParams->minutes - diff;
      if (togo > 0.) {
        if (B3DNINT(10. * mExpectedMin) != B3DNINT(10. * togo))
          TimeToSimplePane(togo);
        if (diff >= mDoseNextReport) {
          report.Format("Time elapsed %.1f minutes, time remaining %.1f minutes", diff,
            mCkParams->minutes - diff);
          mWinApp->AppendToLog(report, LOG_OPEN_IF_CLOSED);
          mDoseNextReport += mCkParams->minutes / mNumDoseReports;
        }
        Sleep(10);
        return 1;
      }

    } else {

      dose = mWinApp->mScopeStatus.GetFullCumDose() - mDoseStart;
      if (dose < mCkParams->targetDose) {
        diff = SEMTickInterval(mDoseTime);
        if (dose > 0. && diff > 0.) {
          togo = (mCkParams->targetDose - dose) * (diff / dose) / 60000.;
          if (mExpectedMin && togo < mExpectedMin &&
            B3DNINT(10. * mExpectedMin) != B3DNINT(10. * togo))
            TimeToSimplePane(togo);
        }
        if (dose >= mDoseNextReport) {
          report.Format("Dose so far %.1f electrons/A2, time remaining ~%.1f minutes",
            dose, togo);
          mWinApp->AppendToLog(report, LOG_OPEN_IF_CLOSED);
          TimeToSimplePane(togo);
          mDoseNextReport += mCkParams->targetDose / mNumDoseReports;
        }
        Sleep(10);
        return 1;
      }
    }
    mWinApp->AppendToLog("Specimen cooking completed", LOG_OPEN_IF_CLOSED);
  }
  return 0;
}

void CMultiTSTasks::CookerCleanup(int error)
{
  if (error == IDLE_TIMEOUT_ERROR)
    SEMMessageBox(_T("Time out in some operation involved in "
    "cooking specimen"));
  StopCooker();
  mWinApp->ErrorOccurred(error);
}

void CMultiTSTasks::StopCooker(void)
{
  if (!mCooking)
    return;
  bool moveScreen = mScope->GetScreenPos() != spUp;

  // If haven't tilted back yet or restored screen, do it now, wait a bit
  // This will only happen in case of error or stop, so it should be returning
  // to user control
  if (mCkDoTilted || moveScreen) {
    TiltAndMoveScreen(mCkDoTilted, mCkTiltAngle, moveScreen, spUp);
    mWinApp->AddIdleTask(CEMscope::TaskStageBusy, -1, 0, 0);
    Sleep(1000);
    mScope->WaitForStageReady(1000);
  }

  // Restore mag if still lowered; otherwise restore state
  if (mLoweredMag)
    mComplexTasks->RestoreMagIfNeeded();
  else
    RestoreScopeState();
  mCooking = false;
  if (mCkLowDose)
    mWinApp->mLowDoseDlg.SetLowDoseMode(true);

  mWinApp->UpdateBufferWindows();
  mWinApp->SetStatusText(MEDIUM_PANE, "");
  mWinApp->SetStatusText(SIMPLE_PANE, "");
  mWinApp->mScopeStatus.SetWatchDose(false);
  mCamera->SetRequiredRoll(0);
}

// Helper function to set alpha value or probe mode
void CMultiTSTasks::SetProbeOrAlpha(int probe, int alpha)
{
  if (FEIscope)
    mScope->SetProbeMode(probe);
  if (!mScope->GetHasNoAlpha())
    mScope->SetAlpha(alpha);
}

// Helper function to set alpha value or probe mode
void CMultiTSTasks::SetProbeOrAlpha(int probeOrAlpha)
{
  SetProbeOrAlpha(probeOrAlpha, probeOrAlpha);
}

// Helper function to get alpha value or probe mode
void CMultiTSTasks::GetProbeOrAlpha(int &probe, int &alpha)
{
  if (FEIscope)
    probe = mScope->ReadProbeMode();
  if (!mScope->GetHasNoAlpha())
    alpha = mScope->GetAlpha();
}

// Helper function to get alpha value or probe mode
void CMultiTSTasks::GetProbeOrAlpha(int &probeOrAlpha)
{
  GetProbeOrAlpha(probeOrAlpha, probeOrAlpha);
}

// Potentially start both screen move and stage tilt, but now both only on a stop, and
// try to let the stage finish before starting the screen
void CMultiTSTasks::TiltAndMoveScreen(bool tilt, double angle, bool move, int position)
{
  mStageBusy = 0;
  mScreenBusy = 0;

  if (tilt) {
    mScope->WaitForStageReady(5000);
    mScope->TiltTo(angle);
    mTilting = true;
    mStageBusy = 1;
  }
  if (move) {
    if (mTilting)
      mScope->WaitForStageReady(10000);
    mScope->SetScreenPos(position);
    mMovingScreen = true;
    mScreenBusy = 1;
  }
}

// Align images, with search for best scaling and possible rotation
// Pass startScale of <= 0 to use the raw peak value (0 is default)
// Otherwise it will use the overlap-adjusted CCC
// Pass startScale negative to do symmetric search around 1 with twice the number of steps
// doPart can be 1 to do just the scan, and 2 to resume from that and do search after
// simple bracketing of the incoming scale value
int CMultiTSTasks::AlignWithScaling(int buffer, bool doImShift, float &scaleMax,
  float startScale, float rotation, float scaleRange, int doPart, float *maxPtr,
  float shiftLimit, int corrFlags)
{
  int numSteps, baseSteps = mCkNumAlignSteps;
  int ist, idir;
  FloatVec vecScale, vecPeak;
  float peakmax = -1.e30f;
  float scale, curMax, peak, shiftX, shiftY, CCC, fracPix, usePeak;
  float step = mCkAlignStep;
  int smallPad = shiftLimit > 0 ? 1 : 0;
  float *CCCp = &CCC, *fracPixP = &fracPix;
  double overlapPow = 0.166667;
  CString report;

  if (doPart && !maxPtr) {
    mWinApp->AppendToLog("Program error, no pointer for max peak supplied for doing part"
      " of scaling alignment");
    return 4;
  }
  if (scaleRange > 0)
    baseSteps = (int)ceil(scaleRange / step) + 1;
  if (doPart > 1)
    baseSteps = 2;
  numSteps = baseSteps;

  if (startScale <= 0.) {
    if (startScale < 0) {
      numSteps = 2 * baseSteps - 1;
      startScale = (float)((doPart > 1 ? -startScale : 1.) - step * (baseSteps - 1));
    } else
      startScale = 1.;
    CCCp = NULL;
    fracPixP = NULL;
  }

  // Scan for the number of steps
  for (ist = 0; ist < numSteps; ist++) {
    scale = startScale + (float)ist * step;

    // It did not work to use passed in max for middle of search on restart,
    // rotation used CCC
    if (shiftLimit > 0)
      mShiftManager->SetNextAutoalignLimit(shiftLimit);
    if (mShiftManager->AutoAlign(buffer, smallPad, false,
      (corrFlags & AUTOALIGN_SEARCH_KEEP) ?
      (corrFlags & ~AUTOALIGN_FILL_SPOTS) | AUTOALIGN_KEEP_SPOTS : corrFlags, &peak, 0.,
      0., 0., scale, rotation, CCCp, fracPixP, true, &shiftX, &shiftY)) {
      if (shiftLimit > 0)
        continue;
      return 3;
    }
    usePeak = peak;
    if (CCCp)
      usePeak = (float)(CCC * pow((double)fracPix, overlapPow));
    vecScale.push_back(scale);
    vecPeak.push_back(usePeak);
    if (usePeak > peakmax) {
      peakmax = usePeak;
      scaleMax = scale;
    }
    if (CCCp) {
      SEMTrace('p', "Scale %.3f  peak  %g  CCC %.4f  frac %.3f  shift %.1f %.1f", scale,
        usePeak, CCC, fracPix, shiftX, shiftY);
    } else {
      report.Format("Scale %.3f  peak  %g  shift %.1f %.1f", scale, peak, shiftX,
        shiftY);
      if (mComplexTasks->GetVerbose())
        mWinApp->AppendToLog(report, LOG_OPEN_IF_CLOSED);
    }
  }
  if (!vecPeak.size()) {
    mWinApp->AppendToLog("No correlation peak was found within the limits for any "
      "scaling tested");
    return 2;
  }

  if (doPart == 1) {
    *maxPtr = peakmax;
    return 0;
  }

  // Cut the step and look on either side of the peak
  for (ist = 0; ist < mCkNumStepCuts; ist++) {
    step /= 2.f;
    curMax = scaleMax;
    for (idir = -1; idir <= 1; idir += 2) {
      scale = curMax + idir * step;
      if (shiftLimit > 0)
        mShiftManager->SetNextAutoalignLimit(shiftLimit);
      if (mShiftManager->AutoAlign(buffer, smallPad, false,
        (corrFlags & AUTOALIGN_SEARCH_KEEP) ?
        ((corrFlags & ~AUTOALIGN_FILL_SPOTS) | AUTOALIGN_KEEP_SPOTS): corrFlags, &peak,
        0., 0., 0., scale, rotation, CCCp, fracPixP, true, &shiftX, &shiftY)) {
        if (shiftLimit > 0)
          continue;
        return 1;
      }
      if (CCCp)
        peak = (float)(CCC * pow((double)fracPix, overlapPow));
      vecScale.push_back(scale);
      vecPeak.push_back(peak);
      if (peak > peakmax) {
        peakmax = peak;
        scaleMax = scale;
      }
      if (CCCp) {
        SEMTrace('p', "Scale %.3f  peak  %g  CCC %.4f  frac %.3f  shift %.1f %.1f", scale,
          peak, CCC, fracPix, shiftX, shiftY);
      } else {
        report.Format("Scale %.3f  peak  %g  shift %.1f %.1f", scale, peak, shiftX,
          shiftY);
        if (mComplexTasks->GetVerbose())
          mWinApp->AppendToLog(report, LOG_OPEN_IF_CLOSED);
      }
    }
  }
  UtilInterpolatePeak(vecScale, vecPeak, step, peakmax, scaleMax);

  // Align for real at the best peak.  Need to reset shifts of image for
  // scope image shift to work right
  if (!CCCp) {
    if (numSteps > baseSteps)
      report.Format("The two images correlate most strongly with a scaling of %.3f",
        scaleMax);
    else
      report.Format("The two images correlate most strongly assuming a shrinkage of "
        "%.1f%%", 100. * (scaleMax - 1.));
    if (!mWinApp->mNavHelper->GetSuppressRotScaleMsg())
      mWinApp->AppendToLog(report, LOG_OPEN_IF_CLOSED);
  }
  if (shiftLimit > 0.)
    mShiftManager->SetNextAutoalignLimit(shiftLimit);
  ist = mShiftManager->AutoAlign(buffer, smallPad, doImShift, corrFlags, &peak, 0., 0.,
    0., scaleMax, rotation, CCCp, fracPixP, false);
  mImBufs->mImage->getShifts(shiftX, shiftY);
  mWinApp->mNavHelper->SetAlignWithSclRotResults(peak, CCC, fracPix, shiftX, shiftY);
  return ist;
}

// Do common actions for starting a tracking shot
void CMultiTSTasks::StartTrackingShot(bool lowerMag, int nextAction)
{
  int newMagInd;
  if (lowerMag) {
    newMagInd = mComplexTasks->FindMaxMagInd(mMinCookField, -2);
    mComplexTasks->LowerMagIfNeeded(newMagInd, 0.75f, 0.5f, TRACK_CONSET);
    mLoweredMag = true;
  }
  mComplexTasks->StartCaptureAddDose(TRACK_CONSET);
  mAcquiring = true;
  mWinApp->AddIdleTask(TASK_COOKER, nextAction, 0);
}

// Restore the scope state
void CMultiTSTasks::RestoreScopeState(void)
{
  DWORD postMag;
  mScope->SetMagIndex(mCkMagInd);
  postMag = GetTickCount();
  mScope->SetSpotSize(mCkSpot);
  mScope->DelayedSetIntensity(mCkIntensity, postMag);
  SetProbeOrAlpha(mCkProbeOrAlpha);
}

// Display time to go in simple pane
void CMultiTSTasks::TimeToSimplePane(double time)
{
  CString timeStr;
  timeStr.Format("~%.1f MIN TO GO", time);
  mWinApp->SetStatusText(SIMPLE_PANE, timeStr);
  mExpectedMin = time;
}

///////////////////////////////////////////////////////////////////////////////////////
// AUTOCENTER BEAM


AutocenParams *CMultiTSTasks::GetAutocenSettings(int camera, int magInd, int spot,
  int probe, double roughInt, bool & synthesized, int &bestMag,int &bestSpot, int alpha)
{
  static AutocenParams acParams;
  AutocenParams *parmP;
  int index, i, j, newbin, bin, indTab, aboveCross, aboveNeeded, special = 0;
  SpotTable *tables = mBeamAssessor->GetSpotTables();
  CameraParameters *camParam = mWinApp->GetCamParams() + camera;
  int camsize = B3DMIN(camParam->sizeX, camParam->sizeY);
  int minCamsize = 400;
  double newIntensity, newexp, intChg, posSpotChg, lowestSpotChg, posMagChg;
  double lowestMagChg, outFactor;
  double minSpotChg = 0.1;
  double maxSpotChg = 5.;
  double maxMagChg = 5.;
  double maxExposure = 2.;
  float pixel2, ratio, useRatio, roundFac;
  float deadTime = camParam->deadTime;
  float minExposure = B3DMAX(mComplexTasks->GetMinTaskExposure(), camParam->minExposure);
  float pixelSize = mShiftManager->GetPixelSize(camera, magInd);
  ControlSet *conSet = mWinApp->GetConSets() + TRIAL_CONSET;

  // If there is an exact match, return it
  synthesized = false;
  bestMag = magInd;
  bestSpot = spot;
  parmP = LookupAutocenParams(camera, magInd, spot, probe, roughInt, index, alpha);
  if (parmP)
    return parmP;
  synthesized = true;
  aboveNeeded = mBeamAssessor->GetAboveCrossover(spot, roughInt, probe);

  // Set up fallback params
  bestMag = -1;
  bestSpot = -1;
  lowestMagChg = lowestSpotChg = 1.e20;
  acParams.camera = camera;
  acParams.magIndex = magInd;
  acParams.spotSize = spot;
  acParams.intensity = -1.;
  acParams.binning = conSet->binning;
  acParams.exposure = ((mWinApp->LowDoseMode() ? 1.f : 0.25f) * conSet->exposure -
    deadTime) + deadTime;
  acParams.exposure = B3DMAX(acParams.exposure, minExposure);
  SET_SPECIAL_FOR_K2(camParam, conSet->K2ReadMode);
  mCamera->ConstrainExposureTime(camParam, false, conSet->K2ReadMode, conSet->binning,
    0, 2, acParams.exposure, conSet->frameTime, special);
  roundFac = mCamera->ExposureRoundingFactor(camParam);
  if (roundFac)
    acParams.exposure = (float)(B3DNINT(acParams.exposure * roundFac) / roundFac);
  acParams.useCentroid = false;
  acParams.probeMode = probe;
  acParams.alpha = alpha;
  acParams.shiftBeamForCen = false;
  acParams.beamShiftUm = 0.;
  acParams.addedShiftX = 0.;
  acParams.addedShiftY = 0.;
  if (camera < 0) {
    acParams.spotSize = 20;
    synthesized = true;
    return &acParams;
  }

  // Now look at each setting and evaluate feasibility of adapting it
  for (i = 0; i < mAcParamArray.GetSize(); i++) {
    parmP = mAcParamArray[i];

    // skip if no camera match, or no spot match and spot has matched, or other side of
    // crossover
    if (parmP->camera != camera || (parmP->spotSize != spot && minSpotChg == 1.) ||
      parmP->intensity < 0. || parmP->probeMode != probe ||
      (parmP->alpha >= 0 && parmP->alpha != alpha))
      continue;
    aboveCross = mBeamAssessor->GetAboveCrossover(parmP->spotSize, parmP->intensity,
      parmP->probeMode);
    if (aboveCross != aboveNeeded)
      continue;

    newbin = parmP->binning;
    newexp = parmP->exposure;
    if (parmP->spotSize != spot) {

      // If spot doesn't match, first find ratio of intensities
      indTab = mBeamAssessor->FindSpotTableIndex(aboveCross, probe);
      if (indTab < 0 || !tables[indTab].ratio[spot] ||
        !tables[indTab].ratio[parmP->spotSize])
        continue;
      intChg = tables[indTab].ratio[spot] / tables[indTab].ratio[parmP->spotSize];
      posSpotChg = intChg > 1. ? intChg : 1. / intChg;
      if (posSpotChg > lowestSpotChg || intChg > maxSpotChg || intChg < minSpotChg)
        continue;

      // Modify binning and exposure to work with this intensity change
      if (intChg < 1.) {

        // Dimmer beam, increased exposure is needed, take it up with binning first
        useRatio = 1.;
        for (j = 0; j < camParam->numBinnings; j++) {
          bin = camParam->binnings[j];
          ratio = (float)(bin * bin * mWinApp->GetGainFactor(camera, bin)) /
            (float)(parmP->binning * parmP->binning *
              mWinApp->GetGainFactor(camera, parmP->binning));
          if (bin < parmP->binning || camsize / bin < minCamsize || ratio > posSpotChg)
            continue;
          newbin = bin;
          useRatio = ratio;
        }
        newexp = (parmP->exposure - deadTime) * (posSpotChg / useRatio) + deadTime;
        if (newexp > maxExposure)
          continue;

      } else {

        // Brighter beam, decrease exposure time first, then binning
        newexp = (parmP->exposure - deadTime) / intChg + deadTime;
        if (newexp <  minExposure) {

          // Search for a binning that allows an exposure above limits
          for (j = camParam->numBinnings - 1; j >= 0; j--) {
            bin = camParam->binnings[j];
            if (bin >= parmP->binning)
              continue;
            ratio = (float)(bin * bin * mWinApp->GetGainFactor(camera, bin)) /
              (float)(parmP->binning * parmP->binning *
                mWinApp->GetGainFactor(camera, parmP->binning));
            newexp = (parmP->exposure - deadTime) / (intChg * ratio) + deadTime;
            if (newexp >= minExposure) {
              newbin = bin;
              break;
            }
          }
          if (newbin == parmP->binning)
            continue;

        }
      }
    } else
      posSpotChg = 1.;

    // Now if mag doesn't match, evaluate intensity change needed for that
    newIntensity = parmP->intensity;
    if (parmP->magIndex != magInd) {
      pixel2 = mShiftManager->GetPixelSize(camera, parmP->magIndex);
      intChg = (pixel2 * pixel2) / (pixelSize * pixelSize);
      posMagChg = intChg > 1. ? intChg : 1. / intChg;

      // Skip it if outside limits, or spot is same as best spot and it is worse than
      // best change due to mag so far
      if (posMagChg > maxMagChg ||
        (posSpotChg >= lowestSpotChg && posMagChg > lowestMagChg))
        continue;
      if (mBeamAssessor->AssessBeamChange(parmP->intensity, spot, probe, intChg,
        newIntensity, outFactor))
        continue;
    } else
      posMagChg = 1.;

    // If it is either a better spot size, or a better mag at same spot size, take it as
    // new best source
    if (posSpotChg < lowestSpotChg || posMagChg < lowestMagChg) {
      lowestSpotChg = posSpotChg;
      lowestMagChg = posMagChg;
      bestMag = parmP->magIndex;
      bestSpot = parmP->spotSize;
      acParams.intensity = newIntensity;
      acParams.binning = newbin;
      acParams.exposure = (float)(0.001 * B3DNINT(1000. * newexp));
      SET_SPECIAL_FOR_K2(camParam, conSet->K2ReadMode);
      mCamera->ConstrainExposureTime(camParam, false, conSet->K2ReadMode, conSet->binning,
        0, 2, acParams.exposure, conSet->frameTime, special);
      if (roundFac)
        acParams.exposure = (float)(B3DNINT(acParams.exposure * roundFac) / roundFac);
      acParams.useCentroid = parmP->useCentroid;
      acParams.shiftBeamForCen = parmP->shiftBeamForCen;
      acParams.beamShiftUm = parmP->beamShiftUm;
      acParams.addedShiftX = parmP->addedShiftX;
      acParams.addedShiftY = parmP->addedShiftY;
    }
  }
  return &acParams;
}

// Add a set of params to the array
void CMultiTSTasks::AddAutocenParams(AutocenParams *params)
{
  AutocenParams *parmP = new AutocenParams;
  *parmP = *params;
  mAcParamArray.Add(parmP);
}

// Delete matching params from the array
int CMultiTSTasks::DeleteAutocenParams(int camera, int magInd, int spot, int probe,
  double roughInt, int alpha)
{
  int index;
  AutocenParams *parmP = LookupAutocenParams(camera, magInd, spot, probe, roughInt,
    index, alpha);
  if (index < 0)
    return 1;
  delete parmP;
  mAcParamArray.RemoveAt(index);
  return 0;
}

// Find a matching param
AutocenParams * CMultiTSTasks::LookupAutocenParams(int camera, int magInd, int spot,
                                                   int probe, double roughInt, int &index,
                                                   int alpha)
{
  int aboveCross, aboveNeeded;
  AutocenParams *parmP;
  aboveNeeded = spot > MAX_SPOT_SIZE ||
    mBeamAssessor->GetAboveCrossover(spot, roughInt, probe);
  for (index = 0; index < mAcParamArray.GetSize(); index++) {
    parmP = mAcParamArray[index];
    aboveCross = parmP->spotSize > MAX_SPOT_SIZE || mBeamAssessor->GetAboveCrossover
    (parmP->spotSize, parmP->intensity, parmP->probeMode);
    if (parmP->camera == camera && (camera < 0 || (parmP->magIndex == magInd &&
      parmP->spotSize == spot && aboveCross == aboveNeeded && parmP->probeMode == probe
      && (parmP->alpha < 0 || parmP->alpha == alpha))))
      return parmP;
  }
  index = -1;
  return NULL;
}

// Determine if a param exists for this camera and mag index
bool CMultiTSTasks::AutocenParamExists(int camera, int magInd, int probe, int alpha)
{
  AutocenParams *parmP;
  for (int index = 0; index < mAcParamArray.GetSize(); index++) {
    parmP = mAcParamArray[index];
    if (parmP->camera == camera && (camera < 0 ||
      (parmP->magIndex == magInd && parmP->probeMode == probe
      && (parmP->alpha < 0 || parmP->alpha == alpha))))
      return true;
  }
  return false;
}

// Open the autocenter setup dialog
void CMultiTSTasks::SetupAutocenter()
{
  BOOL lowDose = mWinApp->LowDoseMode();
  int magInd, probe, alpha;
  LowDoseParams *ldParm = mWinApp->GetLowDoseParams() + TRIAL_CONSET;
  ScaleMat bsCal;
  if (lowDose) {
    if (!ldParm->magIndex || !ldParm->spotSize || !ldParm->intensity) {
      SEMMessageBox("You need to set up the Trial low dose area\nbefore trying to "
        "set up autocentering in low dose", MB_EXCLAME);
      return;
    }
    magInd = ldParm->magIndex;
    probe = ldParm->probeMode;
    alpha = (int)ldParm->beamAlpha;
  } else {
    magInd = mScope->GetMagIndex();
    probe = mScope->ReadProbeMode();
    alpha = mScope->GetAlpha();
  }

  bsCal = mWinApp->mShiftManager->GetBeamShiftCal(magInd, alpha, probe);
  if (!bsCal.xpx) {
    AfxMessageBox("There is no beam shift calibration in the current\n"
      "magnification range.\n\nCalibrate beam shift to use autocentering.", MB_EXCLAME);
    return;
  }
  CAutocenSetupDlg *dlg = new CAutocenSetupDlg;
  mWinApp->mAutocenDlg = dlg;
  if (lowDose) {
    mAcSavedLDDownArea = mScope->GetLowDoseDownArea();
    mWinApp->mLowDoseDlg.SetContinuousUpdate(false);
    mWinApp->mLowDoseDlg.UpdateSettings();
  }
  mWinApp->mLowDoseDlg.Update();
  dlg->Create(IDD_AUTOCENSETUP);
  mWinApp->SetPlacementFixSize(dlg, &mAutocenDlgPlace);
  mWinApp->RestoreViewFocus();
  if (lowDose)
    mScope->SetLowDoseDownArea(TRIAL_CONSET);
}

// Do appropriate things like restoring state and getting placement when dialog closes
void CMultiTSTasks::AutocenClosing()
{
  if (!mWinApp->mAutocenDlg)
    return;
  GetAutocenPlacement();
  if (AutocenTrackingState() && !mWinApp->GetAppExiting() && !mWinApp->LowDoseMode())
    mWinApp->mAutocenDlg->RestoreScopeState();
  mWinApp->mAutocenDlg->DestroyWindow();
  if (mWinApp->LowDoseMode()) {
    mScope->SetLowDoseDownArea(mAcSavedLDDownArea);
    mWinApp->mLowDoseDlg.UpdateSettings();
  }
  mWinApp->mAutocenDlg = NULL;
  mWinApp->mLowDoseDlg.Update();
}

WINDOWPLACEMENT *CMultiTSTasks::GetAutocenPlacement(void)
{
  if (mWinApp->mAutocenDlg) {
    mWinApp->mAutocenDlg->GetWindowPlacement(&mAutocenDlgPlace);
  }
  return &mAutocenDlgPlace;
}

// Test for whether autocenter setup is tracking the state in general:
// when not doing tasks, and either with option on in non-low dose, or if the area is
// Trial or we are going to Trial in Low dose
bool CMultiTSTasks::AutocenTrackingState(int changing)
{
  return mWinApp->mAutocenDlg && (!mWinApp->DoingTasks() ||
    mWinApp->GetJustChangingLDarea() || mWinApp->GetJustDoingSynchro()) &&
    ((!mWinApp->LowDoseMode() && mWinApp->mAutocenDlg->m_bSetState) ||
    (mWinApp->LowDoseMode() && !mUseEasyAutocen &&
      (mScope->GetLowDoseArea() == TRIAL_CONSET || changing == ACTRACK_TO_TRIAL)));
}

// Test for whether intensity specifically is being tracked: in low dose mode this is only
// when screen is down or camera is in continuous mode
bool CMultiTSTasks::AutocenMatchingIntensity(int changing)
{
  LowDoseParams *ldParm = mWinApp->GetLowDoseParams() + TRIAL_CONSET;
  return AutocenTrackingState(changing) && (!mWinApp->LowDoseMode() ||
    (!mWinApp->mLowDoseDlg.m_bContinuousUpdate && (mCamera->DoingContinuousAcquire() ||
      changing == ACTRACK_START_CONTIN || mScope->FastScreenPos() == spDown) &&
      (changing || (ldParm->magIndex == mScope->FastMagIndex() && ldParm->spotSize ==
        mScope->FastSpotSize() && ldParm->probeMode == mScope->GetProbeMode()
        && (ldParm->beamAlpha < 0 || ldParm->beamAlpha == mScope->FastAlpha())))));
}

// Call from the dialog to do the test shot
void CMultiTSTasks::TestAutocenAcquire()
{
  CAutocenSetupDlg *dlg = mWinApp->mAutocenDlg;
  AutocenParams *param;
  LowDoseParams *ldParm = mWinApp->GetLowDoseParams() + TRIAL_CONSET;
  bool synth;
  double pctDone;
  int bestMag, bestSpot, err;
  mAcSavedMagInd = dlg->mSavedMagInd;
  mAcSavedSpot = dlg->mSavedSpot;
  mAcSavedProbe = dlg->mSavedProbe;
  mAcSavedAlpha = dlg->mSavedAlpha;
  if (mWinApp->LowDoseMode())
    mAcSavedIntensity = ldParm->intensity;
  else if (AutocenTrackingState())
    mAcSavedIntensity = dlg->mSavedIntensity;
  else
    mAcSavedIntensity = mScope->GetIntensity();
  mAcSavedScreen = mScope->GetScreenPos();
  param = GetAutocenSettings((mWinApp->LowDoseMode() && mUseEasyAutocen) ?
    -1 : dlg->mCamera, dlg->mCurMagInd, dlg->mCurSpot,
    dlg->mCurProbe, dlg->mParam->intensity, synth, bestMag, bestSpot, dlg->mCurAlpha);
  if (mWinApp->LowDoseMode()) {
    mWinApp->mLowDoseDlg.SetContinuousUpdate(false);
    mAcLDTrialIntensity = ldParm->intensity;
    if (mUseEasyAutocen) {
      if (param->spotSize > 0) {
        err = mWinApp->mBeamAssessor->AssessChangeForSmallerBeam(param->spotSize,
          ldParm->intensity, pctDone, TRIAL_CONSET);
        if (err == BEAM_ENDING_OUT_OF_RANGE)
          PrintfToLog("WARNING: Reached the end of calibrated beam intensity with a "
            "size change of only %.1f%%", pctDone);
        else if (err)
          mWinApp->AppendToLog("WARNING: Trial beam intensity is not in the calibrated"
            " range, size was not changed");
      }
    } else
      ldParm->intensity = param->intensity;
    mScope->GotoLowDoseArea(TRIAL_CONSET);
  }
  MakeAutocenConset(param);
  ShiftBeamForCentering(param, 2);
  mCamera->InitiateCapture(TRACK_CONSET);
  mWinApp->AddIdleTask(CCameraController::TaskCameraBusy, TASK_TEST_AUTOCEN, 0, 0);

}

// Restore beam position and intensity after shot
void CMultiTSTasks::AutocenTestAcquireDone()
{
  LowDoseParams *ldParm = mWinApp->GetLowDoseParams() + TRIAL_CONSET;

  if (mAcShiftedBeamX || mAcShiftedBeamY)
    mWinApp->mProcessImage->MoveBeam(NULL, -mAcShiftedBeamX, -mAcShiftedBeamY);

  // Do not drop screen again in low dose mode, intensity gets set to the Trial value
  if (mWinApp->LowDoseMode())
    ldParm->intensity = mAcLDTrialIntensity;
  else if (mAcSavedScreen == spDown)
    mScope->SetScreenPos(spDown);
}

// Make a control set for taking an autocenter image
void CMultiTSTasks::MakeAutocenConset(AutocenParams * param)
{
  int sizeX, sizeY, left, top, bottom, right, err;
  LowDoseParams *ldParm = mWinApp->GetLowDoseParams();
  ControlSet  *conSets = mWinApp->GetConSets();
  bool useView = param->camera < -1;
  double linearThresh = .3, outFactor, threshIntensity, useIntensity;
  ControlSet *conSet = conSets + (useView ? VIEW_CONSET : TRACK_CONSET);
  CameraParameters *camParams = mWinApp->GetCamParams() + mWinApp->GetCurrentCamera();
  if (!useView)
    conSets[TRACK_CONSET] = conSets[TRIAL_CONSET];
  else {
    mAcSavedViewBinning = conSet->binning;
    mAcSavedViewContin = conSet->mode;
    mAcSavedReadMode = conSet->K2ReadMode;
  }
  if (param->camera >= 0) {
    conSet->binning = param->binning;
    conSet->exposure = (float)param->exposure;
  } else {
    conSet->binning = NextLowerNonSuperResBinning(conSet->binning);
  }
  conSet->onceDark = false;
  conSet->mode = SINGLE_FRAME;

  // Switch a direct detector to linear mode if there is a big enough intensity change
  // The centering intensity has already been set by the caller either on the scope or
  // or in the low dose param, so the threshold is determined by finding the intensity
  // of a beam weaker than what was set
  if (mCamera->IsDirectDetector(camParams) && conSet->K2ReadMode > 0) {
    err = mWinApp->mBeamAssessor->AssessBeamChange(linearThresh, threshIntensity,
      outFactor,
      B3DCHOICE(mWinApp->LowDoseMode(), useView ? VIEW_CONSET : TRIAL_CONSET, -1));
    if (mWinApp->LowDoseMode()) {
      useIntensity = ldParm[useView ? VIEW_CONSET : TRIAL_CONSET].intensity;
    } else {
      useIntensity = param->intensity;
    }

    // If the intensity being used is more a extreme change from the original value than
    // the threshold, then it should be switched
    if (!err && ((threshIntensity < mAcSavedIntensity && useIntensity < threshIntensity)
      || (threshIntensity > mAcSavedIntensity && useIntensity > threshIntensity)))
      conSet->K2ReadMode = LINEAR_MODE;
  }
  if (!useView) {
    conSet->drift = 0.;
    conSet->forceDark = false;
    conSet->processing = GAIN_NORMALIZED;

    // Use the largest centered square that fits in the field
    sizeX = sizeY = B3DMIN(camParams->sizeX, camParams->sizeY) / param->binning;
    mCamera->CenteredSizes(sizeX, camParams->sizeX, camParams->moduloX, left, right,
      sizeY, camParams->sizeY, camParams->moduloY, top, bottom, param->binning, conSet);
    conSet->left = left * param->binning;
    conSet->top = top * param->binning;
    conSet->right = right * param->binning;
    conSet->bottom = bottom * param->binning;
  }
}

// Find the next lower binning, excluding super-resolution mode
int CMultiTSTasks::NextLowerNonSuperResBinning(int binning)
{
  CameraParameters *camParams = mWinApp->GetCamParams() + mWinApp->GetCurrentCamera();
  for (int ind = 0; ind < camParams->numBinnings; ind++) {
    if (binning == camParams->binnings[ind]) {
      if (ind >= BinDivisorI(camParams) && !(ind == 1 && camParams->DE_camType &&
        (camParams->CamFlags & DE_APOLLO_CAMERA)))
        return camParams->binnings[ind - 1];
      break;
    }
  }
  return binning;
}

// Apply a beam shift for autocentering if one is specified and beam edges are being used
// or if there is a shift after centering defined.  Call with 0 to skip the shift after
// centering (for restoring the shift when iterating), 1 to apply the post-shift but not
// include it in stored shift values (for initial shift before centering), 2 to set the
// stored shift values to the total moved (for testing)
void CMultiTSTasks::ShiftBeamForCentering(AutocenParams *param, int fullInitial)
{
  double angle = 45.;
  float moveX, moveY;
  LowDoseParams *ldParm = mWinApp->GetLowDoseParams() + TRIAL_CONSET;
  mAcShiftedBeamX = mAcShiftedBeamY = 0.;
  if (param->shiftBeamForCen && !param->useCentroid && param->beamShiftUm) {

    // Put it on diagonalfor perhaps more edges for normal dose, but in low dose move the
    // beam perpendicular to the low dose axis
    if (mWinApp->LowDoseMode()) {
      angle = mShiftManager->GetImageRotation(mWinApp->GetCurrentCamera(), ldParm->magIndex)
        - 90.;
      if (mWinApp->mLowDoseDlg.m_bRotateAxis)
        angle += mWinApp->mLowDoseDlg.m_iAxisAngle;
    }
    mAcShiftedBeamX = param->beamShiftUm * (float)cos(DTOR * angle);
    mAcShiftedBeamY = param->beamShiftUm * (float)sin(DTOR * angle);
  }
  moveX = mAcShiftedBeamX - (fullInitial ? param->addedShiftX : 0.f);
  moveY = mAcShiftedBeamY - (fullInitial ? param->addedShiftY : 0.f);
  if (moveX || moveY)
    mWinApp->mProcessImage->MoveBeam(NULL, moveX, moveY);
  if (fullInitial > 1) {
    mAcShiftedBeamX = moveX;
    mAcShiftedBeamY = moveY;
  }

}

// Autocenter beam: takes an optional maximum radius in microns
int CMultiTSTasks::AutocenterBeam(float maxShift, int pctSmallerView)
{
  int magInd, spotSize, probe, alpha, err;
  int bestMag, bestSpot, camForParam = mWinApp->GetCurrentCamera();
  bool synth, raise, smallerTrial = false;
  double pctDone;
  CString report;
  CString *names = mWinApp->GetModeNames();
  AutocenParams *param;
  LowDoseParams *ldParm;
  FilterParams *filtParm = mWinApp->GetFilterParams();
  mAcMaxShift = maxShift;
  mAcLDarea = TRIAL_CONSET;
  mAcConset = TRACK_CONSET;

  mAcSavedMagInd = 0;
  if (mWinApp->LowDoseMode()) {
    smallerTrial = mUseEasyAutocen || pctSmallerView >= 0;
    if (pctSmallerView >= 0) {
      mAcLDarea = VIEW_CONSET;
      mAcConset = VIEW_CONSET;
      camForParam = -2;
    } else if (mUseEasyAutocen)
      camForParam = -1;
    ldParm = mWinApp->GetLowDoseParams() + mAcLDarea;
    magInd = ldParm->magIndex;
    spotSize = ldParm->spotSize;
    mAcSavedIntensity = ldParm->intensity;
    probe = ldParm->probeMode;
    alpha = (int)ldParm->beamAlpha;
    if (!magInd || !spotSize || !mAcSavedIntensity) {
      SEMMessageBox("You need to set up the " + names[mAcLDarea] + " low dose area\n"
        "before trying to autocenter in low dose", MB_EXCLAME);
      return 1;
    }
  } else {
    if (pctSmallerView >= 0) {
      SEMMessageBox("You cannot autocenter beam with View outside low dose mode");
      return 1;
    }

    // Save and set mag index if option set
    magInd = mScope->GetMagIndex();
    if (mAutoCenUseMagInd) {
      mAcSavedMagInd = magInd;
      magInd = mAutoCenUseMagInd;
    }
    spotSize = mScope->GetSpotSize();
    mAcSavedIntensity = mScope->GetIntensity();
    probe = mScope->ReadProbeMode();
    alpha = mScope->GetAlpha();
  }
  SEMTrace('I', "AutocenBeam saving intensity %.5f  %.3f%%", mAcSavedIntensity,
    mScope->GetC2Percent(spotSize, mAcSavedIntensity, probe));
  mAcSavedProbe = probe;
  mAcSavedSpot = spotSize;
  mAcSavedAlpha = alpha;

  // Get the param and make sure it works
  param = mWinApp->mMultiTSTasks->GetAutocenSettings(camForParam, magInd,
    spotSize, probe, mAcSavedIntensity, synth, bestMag, bestSpot, alpha);
  if (!smallerTrial && param->intensity < 0) {
    SEMMessageBox("There are no usable settings for autocentering at this magnification"
      " and spot size", MB_EXCLAME);
    return 1;
  }
  if (!smallerTrial && bestSpot != spotSize) {
    report.Format("Warning: using intensity setting for spot %d to center beam at spot"
      " %d", bestSpot, spotSize);
    mWinApp->AppendToLog(report, LOG_OPEN_IF_CLOSED);
  }

  // Zero image shift except in low dose, set the intensity and get an image
  if (!mWinApp->LowDoseMode()) {
    if (mAutoCenUseMagInd)
      mScope->SetMagIndex(magInd);
    mScope->GetLDCenteredShift(mAcISX, mAcISY);
    mScope->IncImageShift(-mAcISX, -mAcISY);
  }

  // Have to raise screen before setting intensity if in EFTEM with auto mag changes
  // Otherwise set it now or set LD intensity
  raise = !mWinApp->LowDoseMode() && mWinApp->GetEFTEMMode() && filtParm->autoMag &&
    mScope->GetScreenPos() == spDown;
  if (mWinApp->LowDoseMode()) {
    if (smallerTrial) {
      if (pctSmallerView >= 0)
        param->spotSize = pctSmallerView;
      if (param->spotSize > 0) {
        err = mWinApp->mBeamAssessor->AssessChangeForSmallerBeam(param->spotSize,
          ldParm->intensity, pctDone, mAcLDarea);
        if ((!err || err == BEAM_ENDING_OUT_OF_RANGE) && synth && pctSmallerView < 0)
          PrintfToLog("WARNING: No parameters found for autocentering with %s,"
            " using %d%% smaller beam", (LPCTSTR)names[mAcLDarea],  param->spotSize);
        if (err == BEAM_ENDING_OUT_OF_RANGE)
          PrintfToLog("WARNING: Autocentering reached the end of calibrated beam "
            "intensity with a size change of only %.1f%%, not %d%%", pctDone);
        else if (err) {
          SEMMessageBox("Cannot autocenter beam with smaller " + names[mAcLDarea] +
            " beam.\n" + names[mAcLDarea] + " intensity is not in the calibrated range");
          return 1;
        }
      }
    } else
      ldParm->intensity = param->intensity;
  } else if (!raise) {
    SEMTrace('I', "AutocenBeam setting intensity to %.5f  %.3f%%", param->intensity,
      mScope->GetC2Percent(spotSize, param->intensity, param->probeMode));
    mScope->SetIntensity(param->intensity, spotSize, param->probeMode);
    Sleep(mAcPostSettingDelay);
  }
  MakeAutocenConset(param);
  mAcUseParam = param;

  mAutoCentering = true;
  mAcUseCentroid = param->useCentroid ? 1 : 0;
  mAcDoIteration = (!mAcUseCentroid && mAutoCenIterate) ? 1 : 0;
  mWinApp->UpdateBufferWindows();
  mWinApp->SetStatusText(MEDIUM_PANE, "AUTOCENTERING BEAM");
  if (raise) {
    mScope->SetScreenPos(spUp);
    mWinApp->AddIdleTask(CEMscope::TaskScreenBusy, TASK_AUTOCEN_BEAM, 1, 60000);
    mWinApp->SetStatusText(SIMPLE_PANE, "RAISING SCREEN");
  } else {
    if (mWinApp->LowDoseMode())
      mScope->GotoLowDoseArea(mAcLDarea);
    ShiftBeamForCentering(param, 1);
    mCamera->InitiateCapture(mAcConset);
    mWinApp->AddIdleTask(CCameraController::TaskCameraBusy, TASK_AUTOCEN_BEAM, 0, 0);
  }
  return 0;
}

// The next task is simply to center the beam based on the image
void CMultiTSTasks::AutocenNextTask(int param)
{
  LowDoseParams *ldp = mWinApp->GetLowDoseParams() + TRIAL_CONSET;
  float postShiftX = 0, postShiftY = 0;
  float maxShift;
  bool iterate;
  int err;
  if (!mAutoCentering)
    return;

  // If an image was taken, center beam with it
  if (!param) {
    mImBufs->mCaptured = BUFFER_TRACKING;

    // use FOV if max shift argument was negative
    if (mAcMaxShift < 0) {
      maxShift = (-mAcMaxShift) * mShiftManager->GetPixelSize(mImBufs) *
        0.5f * (mImBufs->mImage->getHeight() + mImBufs->mImage->getWidth());
    } else {
      maxShift = mAcMaxShift;
    }

    // Center the beam: if it fails, restore original shift
    err = mWinApp->mProcessImage->CenterBeamFromActiveImage(0., 0., mAcUseCentroid > 0,
      maxShift);

    iterate = mAcUseCentroid == 1 || (!err && mAcDoIteration == 1 &&
      mWinApp->mProcessImage->GetBeamShiftFromImage() > mAutoCenIterThresh);

    // Set up the post-shift as the imposed shift after
    postShiftX = mAcUseParam->addedShiftX;
    postShiftY = mAcUseParam->addedShiftY;

    // If there was an error and the beam wasn't used, take off the initial shift too.
    if (err) {
      postShiftX -= mAcShiftedBeamX;
      postShiftY -= mAcShiftedBeamY;
    }
  }

  // Need another shot if screen was raised or centroid being used or iterating and above
  // threshold; save and set intensity now if screen was raised in EFTEM mode
  if (param || iterate) {
    if (param) {
      mAcSavedIntensity = mScope->GetIntensity();
      SEMTrace('I', "AutocenNextTask saving intensity %.5f  setting %.5f",
        mAcSavedIntensity, mAcUseParam->intensity);
      mScope->SetIntensity(mAcUseParam->intensity, mAcUseParam->spotSize,
        mAcUseParam->probeMode);
      Sleep(mAcPostSettingDelay);
      if (mWinApp->LowDoseMode())
        mScope->GotoLowDoseArea(mAcLDarea);
      ShiftBeamForCentering(mAcUseParam, 1);
    } else if (mAcUseCentroid) {
      mAcUseCentroid++;
    } else {
      mAcDoIteration++;
      ShiftBeamForCentering(mAcUseParam, 0);
    }
    mCamera->InitiateCapture(mAcConset);
    mWinApp->AddIdleTask(CCameraController::TaskCameraBusy, TASK_AUTOCEN_BEAM, 0, 0);
    return;
  }


  // If there is an added beam shift after centering, apply it now (or restore after err)
  if (postShiftX || postShiftY)
    mWinApp->mProcessImage->MoveBeam(NULL, postShiftX, postShiftY);

  StopAutocen();
}

void CMultiTSTasks::AutocenCleanup(int error)
{
  if (error == IDLE_TIMEOUT_ERROR)
    mWinApp->mTSController->TSMessageBox(_T("Timeout getting image for autocentering "
    "beam"));
  StopAutocen();
  mWinApp->ErrorOccurred(error);
}

void CMultiTSTasks::StopAutocen(void)
{
  LowDoseParams *ldParm;
  ControlSet *conSet = mWinApp->GetConSets() + VIEW_CONSET;
  if (!mAutoCentering)
    return;
  SEMTrace('I', "StopAutocen restoring intensity %.5f", mAcSavedIntensity);
  mScope->SetIntensity(mAcSavedIntensity, mAcSavedSpot, mAcSavedProbe);

  if (mWinApp->LowDoseMode()) {

    // Restore both trial and focus if tied, in case the trial value leaked into focus
    ldParm = mWinApp->GetLowDoseParams();
    ldParm[mAcLDarea].intensity = mAcSavedIntensity;
    if (mWinApp->mLowDoseDlg.m_bTieFocusTrial && mAcLDarea == TRIAL_CONSET)
      ldParm[FOCUS_CONSET].intensity = mAcSavedIntensity;

    // Go back to area to restore the intensity in case continuous update is on
    mScope->GotoLowDoseArea(mAcLDarea);
    if (mAcLDarea == VIEW_CONSET) {
      conSet->binning = mAcSavedViewBinning;
      conSet->mode = mAcSavedViewContin;
      conSet->K2ReadMode = mAcSavedReadMode;
    }
  } else {
    mScope->IncImageShift(mAcISX, mAcISY);
    if (mAcSavedMagInd)
      mScope->SetMagIndex(mAcSavedMagInd);
  }
  mAutoCentering = false;
  mWinApp->UpdateBufferWindows();
  mWinApp->SetStatusText(MEDIUM_PANE, "");
}

////////////////////////////////////////////////////////////////////////////////////
// TILT SERIES RANGE FINDER
//
void CMultiTSTasks::RangeFinder()
{
  int targetSize = B3DMAX(512, mCamera->TargetSizeForTasks());
  ControlSet  *conSet = mWinApp->GetConSets() + TRACK_CONSET;
  int numShots, maxSize;
  double stageZ;

  if (mRangeViewer) {
    mRangeViewer->BringWindowToTop();
    return;
  }

  CTSRangeDlg dlg;
  if (dlg.DoModal() != IDOK)
    return;

  // Make conset if needed for zero-deg shots
  if (mWinApp->LowDoseMode()) {
    mTrZeroDegConSet = 0;
  } else {
    mComplexTasks->MakeTrackingConSet(conSet, targetSize);
    mTrZeroDegConSet = TRACK_CONSET;
  }

  mShiftsOnAcquireSave = mBufferManager->GetShiftsOnAcquire();
  mBufferManager->SetShiftsOnAcquire(1);
  mTrPostActions = mWinApp->ActPostExposure();
  mLowDose = mWinApp->LowDoseMode() ? 1 : 0;

  // Allow a large field in case there is a pole touch that moves X/Y
  mMinTrZeroDegField = mComplexTasks->GetMinRSRAField();
  if (mTrParams[mLowDose].eucentricity)
    mMinTrZeroDegField = B3DMAX(mMinTrZeroDegField,
    mComplexTasks->GetMinFEFineAlignField());

  mTrZeroRefBuf = 2;
  if (mTrParams[mLowDose].walkup)
    mTrZeroRefBuf = 3;

  // Save these regardless, as a signature of the position
  mScope->GetImageShift(mTrISXstart, mTrISYstart);
  mScope->GetStagePosition(mTrStageX, mTrStageY, stageZ);

  // Figure out size for stack window limit
  mStackWinMaxSave = mBufferManager->GetStackWinMaxXY();
  numShots = 1 + B3DNINT((mTrParams[mLowDose].endAngle - mTrParams[mLowDose].startAngle)
    / mTrParams[mLowDose].angleInc);
  if (mTrParams[mLowDose].direction == 0)
    numShots *= 2;
  maxSize = (int)sqrt(mMaxTrStackMemory * 1024. * 1024. / numShots);
  mBufferManager->SetStackWinMaxXY(maxSize);
  mWinApp->DetachStackView();

  // Start with minus direction unless doing plus only
  mTrDirection = mTrParams[mLowDose].direction == 2 ? 1 : -1;
  mTrDoingEucen = mTrWalkingUp = mTrTilting = mTrFocusing = false;
  if (mTrParams[mLowDose].direction < 2)
    mTrAutoLowAngle = mTrUserLowAngle = -999.;
  if (mTrParams[mLowDose].direction != 1)
    mTrAutoHighAngle =  mTrUserHighAngle = -999.;
  mAssessingRange = true;
  mWinApp->UpdateBufferWindows();
  mWinApp->SetStatusText(COMPLEX_PANE, "ASSESSING TILT RANGE");
  StartZeroDegShot(TSR_ZERO_SHOT_DONE);

}

void CMultiTSTasks::TiltRangeNextTask(int param)
{
  float curMean;
  int action, nx, ny, maxsize = 1024;
  KImage *image;
  StageMoveInfo smi;
  double shiftX, shiftY;
  bool convert = mRangeConsets[3 * mLowDose + mTrParams[mLowDose].imageType] ==
    RECORD_CONSET;
  if (!mAssessingRange)
    return;

  if (param == TSR_ZERO_SHOT_DONE || param == TSR_IMAGE_DONE) {
    image = mImBufs->mImage;
    nx = image->getWidth();
    ny = image->getHeight();
    image->Lock();
    curMean = (float)ProcImageMean(image->getData(), image->getType(),
      nx, ny, nx / 4, 3 * nx / 4, ny / 4, 3 * ny / 4);
    image->UnLock();
  }

  switch (param) {
    case TSR_ZERO_SHOT_DONE:

      // Save the image in buffer C and restore mag
      mImBufs->mCaptured = BUFFER_TRACKING;
      mAcquiring = false;
      mBufferManager->CopyImageBuffer(0, mTrZeroRefBuf);
      RestoreFromZeroShot();
      mTrZeroMean = curMean;
      if (mTrParams[mLowDose].eucentricity) {

        // Start eucentricity and return
        action = FIND_EUCENTRICITY_FINE;
        if (mTrParams[mLowDose].walkup)
          action |= REFINE_EUCENTRICITY_ALIGN;
        mComplexTasks->FindEucentricity(action);
        mTrDoingEucen = true;
        mWinApp->AddIdleTask(TASK_TILT_RANGE, TSR_EUCEN_DONE, 0);
        return;
      }

      // Otherwise go to the starting angle
      WalkupOrTilt();
      return;

    case TSR_EUCEN_DONE:
      mTrDoingEucen = false;
      WalkupOrTilt();
      return;

    case TSR_AUTOFOCUS:
      if (mTrWalkingUp)
        mNeedStageRestore = mComplexTasks->GetWalkDidResetShift();
      mTrWalkingUp = mTrTilting = false;
      mWinApp->mFocusManager->AutoFocusStart(1);
      mTrFocusing = true;
      mWinApp->AddIdleTask(TASK_TILT_RANGE, TSR_TAKE_IMAGE, 0);
      return;

    case TSR_TAKE_IMAGE:
      if (mTrWalkingUp)
        mNeedStageRestore = mComplexTasks->GetWalkDidResetShift();
      mTrWalkingUp = mTrTilting = mTrFocusing = false;
      TiltRangeCapture(-1.e10);
      return;

    case TSR_IMAGE_DONE:
      mAcquiring = false;

      // For Record, do not limit size but convert to bytes; otherwise limit to 1024
      // and leave as integers
      if (convert)
        maxsize = B3DMAX(nx, ny);
      mBufferManager->AddToStackWindow(0, maxsize, -1, convert, 0);

      // Autoalign if did walkup and it is past the first image and shift is not too big
      if (mTrParams[mLowDose].walkup && fabs(mImBufs->mTiltAngleOrig) -
        mTrParams[mLowDose].startAngle > mTrParams[mLowDose].angleInc / 2.) {
        mScope->GetLDCenteredShift(shiftX, shiftY);
        if (mShiftManager->RadialShiftOnSpecimen(shiftX, shiftY, mScope->FastMagIndex())
          < (mWinApp->LowDoseMode() ?
          mComplexTasks->GetWULowDoseISLimit() : mComplexTasks->GetWalkShiftLimit()))
          mShiftManager->AutoAlign(1, 0);
      }

      // If there were post actions and tilt was not needed, get the shot (it will make
      // sure we are at zero)  Include a test for the last picture
      if (mTrPostActions && !mTrTiltNeeded) {
        MeansDropped(curMean);
        StartZeroDegShot(TSR_ALIGN_ZERO_SHOT);
        return;
      }

      // If doing post actions, start next shot, but only if this image was bright enough
      if (mTrPostActions && !MeansDropped(curMean) && !mEndTiltRange) {
        TiltRangeCapture(curMean);
      } else {

        // otherwise tilt up or back down; in latter case restore starting IS and stage
        if (IsTiltNeeded(curMean)) {
          smi.axisBits = axisA;
          smi.alpha = mTrCurTilt;
          action = TSR_TAKE_IMAGE;
        } else {
          if (mTrParams[mLowDose].walkup)
            mScope->SetImageShift(mTrISXstart, mTrISYstart);
          SetupStageReturnInfo(&smi);
          action = TSR_BACK_AT_ZERO;
        }
        mScope->MoveStage(smi);
        mTrTilting = true;
        mWinApp->AddIdleTask(TASK_TILT_RANGE, action, 60000);
      }

      // Roll the means and return
      mTrPrevTilt = mTrLastTilt;
      mImBufs->GetTiltAngle(mTrLastTilt);
      mTrPreviousMean = mTrCenterMean;
      mTrCenterMean = curMean;
      return;

    case TSR_BACK_AT_ZERO:
      mTrTilting = false;
      StartZeroDegShot(TSR_ALIGN_ZERO_SHOT);
      return;

    case TSR_ALIGN_ZERO_SHOT:

      // After aligning zero shot, start other direction
      mImBufs->mCaptured = BUFFER_TRACKING;
      mAcquiring = false;
      mShiftManager->AutoAlign(mTrZeroRefBuf, 0);

      // Restore after autoalign so autoalign will call trimming routine
      RestoreFromZeroShot();
      if (mTrDirection < 0 && mTrParams[mLowDose].direction == 0) {
        mTrDirection = 1;
        WalkupOrTilt();
        return;
      }
      break;

  }
  FinishTiltRange();
}

int CMultiTSTasks::TiltRangeBusy(void)
{
  //if (mTrWalkingUp)
   // SEMTrace('1', "Testing busy acq %d ti %d euc %d wal %d task %d", mAcquiring?1:0, mTrTilting?1:0,
    //mTrDoingEucen?1:0, mTrWalkingUp?1:0, mComplexTasks->DoingTasks() ? 1 : 0);
  if (mAcquiring)
    return mCamera->CameraBusy();
  if (mTrTilting)
    return mScope->TaskStageBusy();
  return ((mTrDoingEucen && mComplexTasks->DoingEucentricity()) ||
    (mTrWalkingUp && mComplexTasks->DoingWalkUp()) ||
    (mTrFocusing && mWinApp->mFocusManager->DoingFocus())) ? 1 : 0;
}

void CMultiTSTasks::TiltRangeCleanup(int error)
{
  if (error == IDLE_TIMEOUT_ERROR)
    mWinApp->mTSController->TSMessageBox(_T("Timeout during tilt range assessment"));
  StopTiltRange();
  mWinApp->ErrorOccurred(error);
}

// For external stops - restore image shift and stage positions
void CMultiTSTasks::StopTiltRange(void)
{
  StageMoveInfo smi;
  if (!mAssessingRange)
    return;
  RestoreFromZeroShot();
  if (mTrParams[mLowDose].walkup)
    mScope->SetImageShift(mTrISXstart, mTrISYstart);
  SetupStageReturnInfo(&smi);
  mScope->MoveStage(smi);
  mWinApp->AddIdleTask(CEMscope::TaskStageBusy, -1, 0, 0);
  FinishTiltRange();
}

// The finishing up steps
void CMultiTSTasks::FinishTiltRange(void)
{
  CRect rect;
  int dialogOffset;
  mAssessingRange = false;
  mWinApp->UpdateBufferWindows();
  mWinApp->SetStatusText(COMPLEX_PANE, "");
  mBufferManager->SetShiftsOnAcquire(mShiftsOnAcquireSave);
  mBufferManager->SetStackWinMaxXY(mStackWinMaxSave);
  if (mTrParams[mLowDose].direction < 2)
    mTiltRangeLowStamp = GetTickCount();
  if (mTrParams[mLowDose].direction != 1)
    mTiltRangeHighStamp = GetTickCount();
  if (mWinApp->mStackView) {
    mWinApp->ResizeStackView(70, 70);
    mRangeViewer = new CTSViewRange();
    mRangeViewer->Create(IDD_TSSETANGLE);
    mWinApp->GetMainRect(&rect, dialogOffset);
    mRangeViewer->SetWindowPos(&CWnd::wndTopMost, rect.left + dialogOffset + 70,
      rect.top + 60, 100, 100, SWP_NOSIZE | SWP_SHOWWINDOW);
    mWinApp->mStackView->SetFocus();
  }
}


// Start a shot at zero degrees, lower mag if necessary
void CMultiTSTasks::StartZeroDegShot(int nextAction)
{
  StageMoveInfo smi;
  int newMagInd;

  // But first make sure we actually got to zero!
  if (nextAction == TSR_ALIGN_ZERO_SHOT && fabs(mScope->GetTiltAngle()) > 1.) {
    SEMTrace('1', "StartZeroDegShot found stage not at 0, returning to zero first");
    SetupStageReturnInfo(&smi);
    mScope->MoveStage(smi);
    mTrTilting = true;
    mWinApp->AddIdleTask(TASK_TILT_RANGE, TSR_BACK_AT_ZERO, 60000);
    return;
  }

  newMagInd = mComplexTasks->FindMaxMagInd(mMinTrZeroDegField, -2);
  mComplexTasks->LowerMagIfNeeded(newMagInd, 0.75f, 0.5f, TRACK_CONSET);
  mCamera->SetObeyTiltDelay(true);
  mCamera->SetCancelNextContinuous(true);
  mCamera->InitiateCapture(mTrZeroDegConSet);
  mAcquiring = true;
  mLoweredMag = true;
  mEndTiltRange = false;

  // Clear this flag here: in every case the restore is no longer needed
  mNeedStageRestore = false;
  mWinApp->AddIdleTask(TASK_TILT_RANGE, nextAction, 0);
}

// Restore mag and other settings after zero-deg shot
void CMultiTSTasks::RestoreFromZeroShot(void)
{
  if (mLoweredMag)
    mComplexTasks->RestoreMagIfNeeded();
  mLoweredMag = false;
  mCamera->SetObeyTiltDelay(false);
}

// Either start a walkup or tilt to the starting angle, and set the next action as needed
void CMultiTSTasks::WalkupOrTilt(void)
{
  float angle = mTrDirection * mTrParams[mLowDose].startAngle;
  int timeout = 0;
  int action = mTrParams[mLowDose].autofocus ? TSR_AUTOFOCUS : TSR_TAKE_IMAGE;
  if (mTrParams[mLowDose].walkup) {
    mComplexTasks->WalkUp(angle, -1, 0.);
    mTrWalkingUp = true;
  } else {
    mScope->TiltTo((double)angle);
    mTrTilting = true;
    timeout = 60000;
  }
  mTrCurTilt = angle;
  mTrLastTilt = 0.;
  mTrCenterMean = -1.e10;
  mTrPreviousMean = -1.e10;
  mTrDidStopMessage = false;
  mWinApp->AddIdleTask(TASK_TILT_RANGE, action, timeout);
}

// Determine if another tilt is needed and set flag and angle if so
BOOL CMultiTSTasks::IsTiltNeeded(float curMean)
{
  CString str;
  mTrTiltNeeded = false;
  double curAngle = mScope->GetTiltAngle();
  if (mEndTiltRange) {
    str.Format("Stopping at %1.f because End was pressed", curAngle);
    mWinApp->AppendToLog(str, LOG_OPEN_IF_CLOSED);
    return FALSE;
  }

  // Test in order so lowest angle will show up in stop message
  if (MeansDropped(curMean) || fabs(mTrCurTilt) + 0.75 * mTrParams[mLowDose].angleInc >
    mTrParams[mLowDose].endAngle ||
    fabs(mTrCurTilt) - fabs(curAngle) > mTrMaxAngleErr) {
    if (fabs(mTrCurTilt) - fabs(curAngle) > mTrMaxAngleErr) {
      str.Format("Stopped at %.1f because the stage failed to tilt to %.1f",
        curAngle, mTrCurTilt);
      mNeedStageRestore = true;
      LogStopMessage(str);
      StoreLimitAngle(true, (float)(curAngle - mTrDirection * 1.));
    }
    return FALSE;
  }
  mTrTiltNeeded = true;
  mTrCurTilt += mTrDirection * mTrParams[mLowDose].angleInc;
  return TRUE;
}

// Test for whether image center means dropped enough to stop
bool CMultiTSTasks::MeansDropped(float curMean)
{
  CString str;
  if ((mTrCenterMean > -1.e6 && curMean / mTrCenterMean < mTrMeanCrit) ||
      (mTrPreviousMean > -1.e6 && curMean / mTrPreviousMean < mTrPrevMeanCrit) ||
      (!mTrLastTilt && curMean > -1.e6 &&  // Only compare first shot for same image type
      ((mLowDose && mRangeConsets[3 + mTrParams[1].imageType] == 0) ||
      (!mLowDose && mRangeConsets[mTrParams[0].imageType] == TRIAL_CONSET)) &&
      curMean / mTrZeroMean < mTrFirstMeanCrit * cos(DTOR * mTrCurTilt))) {
    if (!mTrLastTilt) {
      str.Format("Stopped because center mean of %.0f for first shot is much less than "
        "mean of %.0f at zero degrees", curMean, mTrZeroMean);
    } else if (curMean / mTrCenterMean < mTrMeanCrit) {
      str.Format("Stopped because center mean dropped from %.0f to %.0f; last good tilt "
        "= %.1f", mTrCenterMean, curMean, mTrLastTilt);
      StoreLimitAngle(true, mTrLastTilt);
    } else {
      str.Format("Stopped because center mean dropped from %.0f to %.0f over two tilts; "
        "last good tilt = %.1f or %.1f", mTrPreviousMean, curMean, mTrPrevTilt,
        mTrLastTilt);
      StoreLimitAngle(true, mTrPrevTilt);
    }
    LogStopMessage(str);
    return true;
  }
  return false;
}

// Send out the stop message only once
void CMultiTSTasks::LogStopMessage(CString str)
{
  if (!mTrDidStopMessage)
    mWinApp->AppendToLog(str, LOG_OPEN_IF_CLOSED);
  mTrDidStopMessage = true;
}

// Start a capture with tilting if appropriate
void CMultiTSTasks::TiltRangeCapture(float curMean)
{
  StageMoveInfo smi;
  smi.axisBits = axisA;
  int delay;
  if (mTrPostActions) {

    // If doing post-actions, either tilt to next angle or tilt back to zero
    if (IsTiltNeeded(curMean)) {
      smi.alpha = mTrCurTilt;
      delay = mShiftManager->GetMinTiltDelay();
    } else {
      SetupStageReturnInfo(&smi);
      delay = mShiftManager->GetAdjustedTiltDelay(mTrCurTilt);
    }
    mCamera->QueueStageMove(smi, delay);
  }

  mCamera->SetCancelNextContinuous(true);
  mCamera->InitiateCapture(mRangeConsets[3 * mLowDose + mTrParams[mLowDose].imageType]);
  mAcquiring = true;
  mWinApp->AddIdleTask(TASK_TILT_RANGE, TSR_IMAGE_DONE, 0);
}

// Set info for return to zero, and add X/Y movement if needed
void CMultiTSTasks::SetupStageReturnInfo(StageMoveInfo * smi)
{
  smi->alpha = 0;
  smi->axisBits = axisA;
  if (mNeedStageRestore) {
    SEMTrace('1', "Moving stage during tilt back to zero");
    smi->x = mTrStageX;
    smi->y = mTrStageY;
    smi->axisBits |= (axisX | axisY);
  }
}

// Store an angle as appropriate
void CMultiTSTasks::StoreLimitAngle(bool userAuto, float angle)
{
  if (angle < 0) {
    if (userAuto)
      mTrAutoLowAngle = angle;
    else
      mTrUserLowAngle = angle;
  } else {
    if (userAuto)
      mTrAutoHighAngle = angle;
    else
      mTrUserHighAngle = angle;
  }
}


////////////////////////////////////////
//  BIDIRECTIONAL TILT SERIES FILE COPY
////////////////////////////////////////

// Top-level routine starts file inversion for single-frame and inverts piece list Z for
// montage
int CMultiTSTasks::InvertFileInZ(int zmax, float *tiltAngles, bool synchronous,
  CString *errStr)
{
  int ind, err = 0;
  CString mess;
  IntVec sectMap;
  if (mBufferManager->CheckAsyncSaving())
    return 1;
  mBfcReorderWholeFile = tiltAngles != NULL;
  CLEAR_RESIZE(mBfcSectOrder, int, zmax);
  for (ind = 0; ind < zmax; ind++)
    mBfcSectOrder[ind] = tiltAngles ? ind : (zmax - 1 - ind);
  if (tiltAngles)
    rsSortIndexedFloats(tiltAngles, &mBfcSectOrder[0], zmax);

  // Both of the cases of immediate reordering require a map to what each section should,
  // become, while the actual restacking requires a list of order in which to stack
  sectMap.resize(zmax);
  for (ind = 0; ind < zmax; ind++)
    sectMap[mBfcSectOrder[ind]] = ind;
  mBfcSecZeroMapsTo = sectMap[0];

  if (mWinApp->Montaging()) {
    err = mWinApp->mStoreMRC->ReorderPieceZCoords(&sectMap[0]);
    if (err && err < 3)
      mess.Format("An error (code %d) occurred trying to reorder the\nZ coordinates in "
        "the image file header.\nThe state of the file is unknown.\n\n", err);
    else
      mess.Format("An error (code %d) occurred trying to reorder the Z coordinates in the"
        "\n.mdoc file, although the coordinates in the image file header inverted OK.\n\n"
        , err);
  } else if (mWinApp->mStoreMRC->getStoreType() == STORE_TYPE_HDF) {
    err = ((KStoreIMOD *)(mWinApp->mStoreMRC))->ReorderHdfStackZvalues(&sectMap[0]);
    if (err)
      mess = "An error occurred trying to invert the Z coordinates\n of images in the"
      " HDF stack";
    if (err == 1)
      mess = mess + ":\n" + b3dGetError();

  } else {

    // If it hasn't been set up on a previous call before, start it now
    if (mBfcCopyIndex < 0)
      err = SetupBidirFileCopy(zmax);
    if (err) {
      if (err != 2 && err > 0 && err < 11) {
        mWinApp->mParticleTasks->CloseSeparateMultiFiles();
        ResetFromBidirFileCopy();
      }
      mess.Format("An error (code %d) occurred trying to initialize the\ncopying of the"
        " file to a new one with reordered Z values.\n\n", err);
      if (err > 10)
        mess += "The file is probably open in another program;\n"
        " try closing any other program accessing the file";
    } else {
      err = StartBidirFileCopy(synchronous);
      if (err > 0)
        mess.Format("An error (code %d) occurred trying to start or resume copying\n"
        "the file to a new one with reordered Z values.\n\n", err);
    }
  }
  if (err > 0 && err < 11 && !errStr)
    mess += "This error cannot be recovered from;\nthe tilt series is being terminated.";
  if (err > 0) {
    if (errStr)
      *errStr = mess;
    else
      SEMMessageBox(mess);
  }
  return err;
}

// Set up the copy operation
int CMultiTSTasks::SetupBidirFileCopy(int zmax)
{
  int err, ifil, fileType, storeInd, savedBufToSave = mBufferManager->GetBufToSave();
  int firstStore = mWinApp->mDocWnd->GetCurrentStore();
  CString ext, root, adocName;
  KImageStore *storeMRC;
  FileOptions *fileOptp;
  if (!mWinApp->mStoreMRC)
    return 1;
  if (mBfcCopyIndex >= 0)
    return 2;
  mBfcNumFilesToDo = 1;
  if (mWinApp->mTSController->GetParTSNavItem() != NULL) {
    firstStore = mWinApp->mParticleTasks->GetMSFirstSepFile();
    mBfcNumFilesToDo = mWinApp->mParticleTasks->GetMSNumSepFiles();
  }
  mBfcNameFirstHalf = new CString[mBfcNumFilesToDo];
  mBfcAdocFirstHalf = new CString[mBfcNumFilesToDo];
  mBfcStoreFirstHalf = new KImageStore *[mBfcNumFilesToDo];
  mBfcSortedStore = new KImageStore *[mBfcNumFilesToDo];
  for (ifil = 0; ifil < mBfcNumFilesToDo; ifil++) {
    mBfcStoreFirstHalf[ifil] = NULL;
    mBfcSortedStore[ifil] = NULL;
  }

  for (ifil = 0; ifil < mBfcNumFilesToDo; ifil++) {
    storeInd = ifil + firstStore;
    storeMRC = mWinApp->mDocWnd->GetStoreMRC(storeInd);
    CString filename = storeMRC->getFilePath();
    if (filename.IsEmpty())
      return 3;
    if (mBfcReorderWholeFile)
      fileOptp = mWinApp->mDocWnd->GetStoreFileOptions(storeInd);


    // Compose the filename for the first half
    UtilSplitExtension(filename, root, ext);
    mBfcNameFirstHalf[ifil] = filename + (mBfcReorderWholeFile ? "-unsorted" : "-half1");
    mBfcAdocFirstHalf[ifil] = "";
    fileType = storeMRC->getStoreType();

    if (storeMRC->GetAdocIndex() >= 0 && fileType != STORE_TYPE_HDF) {
      adocName = storeMRC->getAdocName();
      UtilSplitExtension(adocName, root, ext);
      mBfcAdocFirstHalf[ifil] = mBfcNameFirstHalf[ifil] + ext;
    }

    // Close the file, rename it, and reopen it by new name, then open new file in current
    // store.  This leaves the store system in a bad state!  If the file rename fails, try
    // to rename it back and restore mStoreMC
    // If anything else goes wrong, we simply have to close the current file and bail, but
    // it is going to crash unless there is another file open because a lot of things assume
    // mStoreMRC is nonnull
    if (!adocName.IsEmpty() && UtilRenameFile(adocName, mBfcAdocFirstHalf[ifil]))
      return 11;

    // NULL out pointers: DoClose is OK with this and handles everything else
    delete storeMRC;
    mWinApp->mDocWnd->NewPointerForCurrentStore(NULL, storeInd);
    if (!ifil)
      mWinApp->mStoreMRC = NULL;
    mWinApp->mTSController->SetClosedDoseSymFile(true);
    if (UtilRenameFile(filename, mBfcNameFirstHalf[ifil])) {
      if (!adocName.IsEmpty())
        UtilRenameFile(mBfcAdocFirstHalf[ifil], adocName);
      storeMRC = mBfcStoreFirstHalf[ifil] = UtilOpenOldMRCFile(filename);
      if (!ifil)
        mWinApp->mStoreMRC = storeMRC;
      if (!storeMRC) {
        if (mBfcNumFilesToDo == 1)
          mWinApp->mDocWnd->DoCloseFile();
        return 4;
      } else {
        mWinApp->mDocWnd->NewPointerForCurrentStore(storeMRC, storeInd);
      }
      return 12;
    }
    mBfcStoreFirstHalf[ifil] = UtilOpenOldMRCFile(mBfcNameFirstHalf[ifil]);
    if (!mBfcStoreFirstHalf[ifil]) {
      if (mBfcNumFilesToDo == 1)
        mWinApp->mDocWnd->DoCloseFile();
      return 5;
    }
    mBfcStoreFirstHalf[ifil]->MarkAsOpenWithFile(OPEN_TS_EXT);
    if (mBfcReorderWholeFile) {
      mBfcSortedStore[ifil] = mWinApp->mDocWnd->OpenNewFileByName(filename, fileOptp);
      if (!mBfcSortedStore[ifil]) {
        B3DDELETE(mBfcStoreFirstHalf[ifil]);
        return 6;
      }

    } else {
      if (mWinApp->mDocWnd->OpenNewReplaceCurrent(filename, !adocName.IsEmpty(), fileType,
        storeInd)) {
        B3DDELETE(mBfcStoreFirstHalf[ifil]);
        return 6;
      }
      mBfcSortedStore[ifil] = mWinApp->mDocWnd->GetStoreMRC(storeInd);
    }
    mBfcNumToCopy = zmax;
    mBfcCopyIndex = 0;
    mBfcSortedStore[ifil]->MarkAsOpenWithFile(OPEN_TS_EXT);

    // This is signalling that DoClose hasn't been called, even though file IS closed
    // Error returns from multi file operation WILL DoClose on all files
    if (mBfcNumFilesToDo == 1)
      mWinApp->mTSController->SetClosedDoseSymFile(false);

    // Now we need to read first image into the read buffer and save it out
    err = mBufferManager->ReadFromFile(mBfcStoreFirstHalf[ifil], mBfcSectOrder[0]);
    if (!err) {
      mBufferManager->SetBufToSave(mBufferManager->GetBufToReadInto());
      err = mBufferManager->SaveImageBuffer(mBfcSortedStore[ifil], true);
      mBufferManager->SetBufToSave(savedBufToSave);
    }
    if (err) {
      mBfcCopyIndex = -1;
      B3DDELETE(mBfcStoreFirstHalf[ifil]);
      if (mBfcReorderWholeFile)
        B3DDELETE(mBfcSortedStore[ifil]);
      return 7;
    }
    mBufferManager->CheckAsyncSaving();
  }
  mBfcCopyIndex++;
  mBfcFileIndex = 0;

  return 0;
}

// Start the next copy, return > 0 for error, -1 for synchronous copy
int CMultiTSTasks::StartBidirFileCopy(bool synchronous)
{
  bool doSynchro = synchronous || !mBufferManager->GetSaveAsynchronously();
  int err, wasDoing = mBfcDoingCopy;
  CString mess;
  mBfcDoingCopy = 0;

  // Return if no longer doing any copy, give error and clean up if file closed
  if (mBfcCopyIndex < 0)
    return 0;
  if (!mBfcReorderWholeFile && !mWinApp->mStoreMRC) {
    ResetFromBidirFileCopy();
    return 1;
  }

  // If there is more to copy
  if (mBfcCopyIndex < mBfcNumToCopy && mBfcFileIndex < mBfcNumFilesToDo) {

    // First obey the stop flag
    if (mBfcStopFlag) {
      BidirFileCopyClearFlags();
      return 0;
    }

    // Set up for synchronous copy BEFORE it starts
    if (doSynchro) {
      if (mBfcNumFilesToDo > 1)
        mess.Format("COPYING #%d SEC %d OF %d", mBfcFileIndex + 1, mBfcCopyIndex + 1,
          mBfcNumToCopy);
      else
        mess.Format("COPYING SEC %d OF %d", mBfcCopyIndex + 1, mBfcNumToCopy);
      mWinApp->SetStatusText(MEDIUM_PANE, mess);
      mBfcDoingCopy = 1;
      if (!wasDoing)
        mWinApp->UpdateBufferWindows();
    }

    // Launch or do the copy
    err = mBufferManager->StartAsyncCopy(mBfcStoreFirstHalf[mBfcFileIndex], 
      mBfcSortedStore[mBfcFileIndex], mBfcSectOrder[mBfcCopyIndex], mBfcCopyIndex,
      doSynchro);
    if (err) {
      BidirFileCopyClearFlags();
      return err > 0 ? err : -err;
    }

    // Set flag for synchronous or not
    mBfcDoingCopy = doSynchro ? 1 : -1;
    if (!doSynchro)
      return 0;

    // If the operation is synchronous, it was successful, so inc the index, set an
    // idle task to give a chance to interrupt it, and return -1 so caller can set an
    // idle task for the whole transfer to be done
    IncCopyIndexAndManageFile();
    mWinApp->AddIdleTask(TASK_BIDIR_COPY, 0, 0);
    return -1;
  }

  // The copy is done, finish up
  ResetFromBidirFileCopy();
   return 0;
}

// Set a stop flag to stop after the current copy
void CMultiTSTasks::StopBidirFileCopy(void)
{
  if (mBfcDoingCopy) {
    if (!mBfcIgnoreNextStop)
      mBfcStopFlag = true;
    mBfcIgnoreNextStop = false;
  }
}

// When an asynchronous copy succeeds, go ahead and restart if indicated, or clear flags
void CMultiTSTasks::AsyncCopySucceeded(bool restart)
{
  IncCopyIndexAndManageFile();
  if (restart) {
    StartBidirFileCopy(false);
    return;
  } else
    SEMTrace('y', "Async save done, not restarting another (yet)");
  mBfcDoingCopy = 0;
  mBfcStopFlag = false;
}

// Increments the copy section index and, if at end of a file or the only file, it 
// deletes the source stores and removed the files.  Then it increments the file index
void CMultiTSTasks::IncCopyIndexAndManageFile()
{
  mBfcCopyIndex++;
  if (mBfcCopyIndex == mBfcNumToCopy) {
    B3DDELETE(mBfcStoreFirstHalf[mBfcFileIndex]);
    if (mBfcReorderWholeFile)
      B3DDELETE(mBfcSortedStore[mBfcFileIndex]);
    UtilRemoveFile(mBfcNameFirstHalf[mBfcFileIndex]);
    if (!mBfcAdocFirstHalf[mBfcFileIndex].IsEmpty())
      UtilRemoveFile(mBfcAdocFirstHalf[mBfcFileIndex]);
    mBfcFileIndex++;
    mBfcCopyIndex = 1;
  }
}

// External call to abandon any current copying attempt and cleanup the mess
void CMultiTSTasks::CleanupBidirFileCopy(void)
{
  if (mBfcCopyIndex < 0)
    return;
  if (mBfcDoingCopy)
    mBfcStopFlag = true;
  mBufferManager->CheckAsyncSaving();
  ResetFromBidirFileCopy();
}

// Clear flags related to actively copying
void CMultiTSTasks::BidirFileCopyClearFlags(void)
{
  mBfcDoingCopy = 0;
  mBfcStopFlag = false;
  mWinApp->mTSController->SetDoingDosymFileReorder(0);
  mWinApp->UpdateBufferWindows();
  mWinApp->SetStatusText(MEDIUM_PANE, "");
}

// Set everything back to where it belongs; an internal call that assumes it was active
void CMultiTSTasks::ResetFromBidirFileCopy(void)
{
  mBfcCopyIndex = -1;
  for (int ind = 0; ind < mBfcNumFilesToDo; ind++) {
    if (mBfcStoreFirstHalf)
      B3DDELETE(mBfcStoreFirstHalf[ind]);
    if (mBfcReorderWholeFile && mBfcSortedStore)
      B3DDELETE(mBfcSortedStore[ind]);
  }
  DELETE_ARR(mBfcStoreFirstHalf);
  DELETE_ARR(mBfcSortedStore);
  DELETE_ARR(mBfcNameFirstHalf);
  DELETE_ARR(mBfcAdocFirstHalf);
  BidirFileCopyClearFlags();
}

// Partially related routine: do a free-standing reordering of piece list in montage
int CMultiTSTasks::ReorderMontageByTilt(CString &errStr)
{
  IntVec ixPiece, iyPiece, izPiece;
  FloatVec tiltAngles;
  int adocInd, err, ifMont, numSect, sectType, numFound, maxZ, numVals;
  float dummy;
  if (!mWinApp->mStoreMRC) {
    errStr = "There is no current file open";
    return 1;
  }
  if (!mWinApp->Montaging()) {
    errStr = "The current file is not a montage";
    return 1;
  }
  adocInd = mWinApp->mStoreMRC->GetAdocIndex();
  if (adocInd < 0) {
    errStr = "To reorder a montage, it must be an MRC file with an mdoc "
      "or an HDF file";
    return 1;
  }
  err = AdocGetMutexSetCurrent(adocInd);
  if (err) {
    errStr = err < -1 ? "Failed to acquire access to autodoc structure" :
      "Could not set the autodoc structure as the current one";
    return 1;
  }
  err = AdocGetImageMetaInfo(&ifMont, &numSect, &sectType);
  if (err || !ifMont) {
    errStr = "There are inconsistencies in the autodoc";
    err = 1;
  }
  if (!err) {

    // Get the piece list
    ixPiece.resize(numSect);
    iyPiece.resize(numSect);
    izPiece.resize(numSect);
    if (getMetadataPieces(adocInd, sectType, numSect, &ixPiece[0], &iyPiece[0],
      &izPiece[0], numSect, &numFound)) {
      errStr = b3dGetError();
      err = 1;
    }
  }
  if (!err) {

    // get the maximum Z and the tilt angles using the Z values
    maxZ = *std::max_element(izPiece.begin(), izPiece.end()) + 1;
    tiltAngles.resize(maxZ);
    if (getMetadataItems(adocInd, sectType, numSect, 1, &tiltAngles[0], &dummy, &numVals,
      &numFound, maxZ, &izPiece[0])) {
      errStr = b3dGetError();
      err = 1;
    } else {

      // Reorder
      err = InvertFileInZ(maxZ, &tiltAngles[0], true, &errStr);
    }
  }

  // The mdoc inversion routine writes a real mdoc but not the hdf header: do it here
  if (!err && mWinApp->mStoreMRC->getStoreType() == STORE_TYPE_HDF) {
    ((KStoreIMOD *)(mWinApp->mStoreMRC))->UpdateHdfMrcHeader();
  }

  AdocReleaseMutex();
  return err;
}

//////////////////////////////////////////////////////////
//  BIDIRECTIONAL ANCHOR ROUTINES
//////////////////////////////////////////////////////////

// Start getting an anchor image or an image to align to the anchor
int CMultiTSTasks::BidirAnchorImage(int magInd, BOOL useView, bool alignNotSave,
                                     bool setImageShifts)
{
  LowDoseParams *ldParm = mWinApp->GetLowDoseParams() + VIEW_CONSET;
  ControlSet  *conSet = mWinApp->GetConSets() + TRACK_CONSET;
  CString mess;
  int err, setNum = TRACK_CONSET;
  int camera = mWinApp->GetCurrentCamera();
  double outFactor, inFactor;
  if (alignNotSave && UtilOpenFileReadImage(mWinApp->mTSController->GetBidirAnchorName(),
    "bidirectional anchor")) {
      mSkipNextBeamShift = false;
      return 1;
  }

  // Restart the background copy if it is pending after reading that image
  if (BidirCopyPending() && (err = StartBidirFileCopy(false)) > 0) {
    mess.Format("An error (code %d) occurred trying to resume copying\n"
        "the file to a new one with inverted Z values.\n\n", err);
    SEMMessageBox(mess);
    mSkipNextBeamShift = false;
    return 1;
  }

  mBaiSavedViewMag = -1;
  if (mWinApp->LowDoseMode()) {

    // In low dose, if not using View per se and the indicated mag is lower than the
    // view mag, save the mag and intensity and change the intensity for the new mag
    setNum = VIEW_CONSET;
    if (!useView && magInd < ldParm->magIndex) {
      mBaiSavedViewMag = ldParm->magIndex;
      ldParm->magIndex = magInd;
      mBaiSavedIntensity = ldParm->intensity;
      inFactor = mShiftManager->GetPixelSize(camera, mBaiSavedViewMag) /
        mShiftManager->GetPixelSize(camera, magInd);
      mWinApp->mBeamAssessor->AssessBeamChange(inFactor * inFactor, ldParm->intensity,
        outFactor, VIEW_CONSET);
    }
    mScope->GotoLowDoseArea(VIEW_CONSET);
  } else {
    mComplexTasks->MakeTrackingConSet(conSet,
      B3DMAX(1024, mCamera->TargetSizeForTasks()));
    mComplexTasks->LowerMagIfNeeded(magInd, 0.75f, 0.5f, TRACK_CONSET);
  }

  // Now that mag is changed, zero out the image shift if directed for align shot
  if (alignNotSave && setImageShifts) {
    if (mSkipNextBeamShift)
      mScope->SetSkipNextBeamShift(true);
    mScope->SetImageShift(mBaiISX, mBaiISY);
    mScope->SetSkipNextBeamShift(false);
  }
  mComplexTasks->StartCaptureAddDose(setNum);
  mWinApp->AddIdleTask(SEMStageCameraBusy, TASK_BIDIR_ANCHOR, alignNotSave ? 1 : 0, 0);
  return 0;
}

// Anchor image is done, either save it or align it to stored image
void CMultiTSTasks::BidirAnchorNextTask(int param)
{
  double stageZ;
  float backX, backY;
  TiltSeriesParam *tsParam = mWinApp->mTSController->GetTiltSeriesParam();
  mImBufs->mCaptured = BUFFER_TRACKING;
  int err;
  KImageStore *storeMRC;
  if (param) {

    // Align to saved anchor
    if (mSkipNextBeamShift)
      mScope->SetSkipNextBeamShift(true);
    err = mShiftManager->AutoAlign(1, 0);
    mScope->SetSkipNextBeamShift(false);
    if (tsParam->retainBidirAnchor) {
      err = mBufferManager->CheckAsyncSaving();
      if (!err) {
        storeMRC = UtilOpenOldMRCFile(mWinApp->mTSController->GetBidirAnchorName());
        if (!storeMRC) {
          err = 1;
          SEMMessageBox("Cannot open anchor image file for saving second image");
        } else {
          err = storeMRC->AppendImage(mImBufs->mImage);
          if (err)
            SEMMessageBox("Error appending anchor realign image to anchor image file");
          delete storeMRC;
        }
      }
    }
  } else {

    // Save the anchor
    err = UtilSaveSingleImage(mWinApp->mTSController->GetBidirAnchorName(),
      "bidirectional anchor", false);

    // Get the stage position and image shift so it can be restored
    mScope->GetStagePosition(mBaiMoveInfo.x, mBaiMoveInfo.y, stageZ);
    mScope->GetImageShift(mBaiISX, mBaiISY);
    mBaiMoveInfo.doBacklash = mScope->GetValidXYbacklash(mBaiMoveInfo.x, mBaiMoveInfo.y,
      backX, backY);
    mBaiMoveInfo.doRelax = false;
    mBaiMoveInfo.backX = backX;
    mBaiMoveInfo.backY = backY;
  }
  if (err)
    BidirAnchorCleanup(1);
  else
    StopAnchorImage();
}

// Pass back the parameters for restoring the stage, including backlash
void CMultiTSTasks::SetAnchorStageXYMove(StageMoveInfo &smi)
{
  smi = mBaiMoveInfo;
  smi.axisBits = axisXY;
}

void CMultiTSTasks::StopAnchorImage()
{
  LowDoseParams *ldParm = mWinApp->GetLowDoseParams() + VIEW_CONSET;
  mSkipNextBeamShift = false;
  if (mBaiSavedViewMag < -1)
    return;
  if (mBaiSavedViewMag >= 0) {
    mScope->GotoLowDoseArea(TRIAL_CONSET);
    ldParm->magIndex = mBaiSavedViewMag;
    ldParm->intensity = mBaiSavedIntensity;
  } else if (!mWinApp->LowDoseMode()) {
    mComplexTasks->RestoreMagIfNeeded();
  }
  mBaiSavedViewMag = -9;
}

void CMultiTSTasks::BidirAnchorCleanup(int error)
{
  if (error == IDLE_TIMEOUT_ERROR)
    SEMMessageBox(_T("Time out getting an anchor image for bidirectional series"));
  StopAnchorImage();
  mWinApp->ErrorOccurred(error);
}


//////////////////////////////////////////////////////////
// VOLTA PHASE PLATE CONDITIONING

// Open the non-model dialog
void CMultiTSTasks::SetupVPPConditioning()
{
  if (mWinApp->mVPPConditionSetup)
    return;
  CVPPConditionSetup *dlg = new CVPPConditionSetup;
  mWinApp->mVPPConditionSetup = dlg;
  dlg->mParams = mVppParams;
  dlg->Create(IDD_VPP_EXPOSE_SETUP);
  mWinApp->SetPlacementFixSize(dlg, &mVPPConditionPlace);
  mWinApp->RestoreViewFocus();
}

// The dialog is closing: restore scope state if it is set and copy parameters
// TODO: Go do it
void CMultiTSTasks::VPPConditionClosing(int OKorGo)
{
  if (!mWinApp->mVPPConditionSetup)
    return;
  if (OKorGo)
    mVppParams = mWinApp->mVPPConditionSetup->mParams;
  mWinApp->mVPPConditionSetup->SetScopeState(true);
  GetConditionPlacement();
  mWinApp->mVPPConditionSetup->DestroyWindow();
  mWinApp->mVPPConditionSetup = NULL;
  if (OKorGo < 0)
    ConditionPhasePlate(OKorGo < -1);
}

// Get the window placement
WINDOWPLACEMENT *CMultiTSTasks::GetConditionPlacement(void)
{
  if (mWinApp->mVPPConditionSetup) {
    mWinApp->mVPPConditionSetup->GetWindowPlacement(&mVPPConditionPlace);
  }
  return &mVPPConditionPlace;
}

// Save the current scope state in a parameter structure, or just save the LD area unles
// saveEvenLD is true
void CMultiTSTasks::SaveScopeStateInVppParams(VppConditionParams *params, bool saveEvenLD)
{

  // In low dose, simply save the area; otherwise get the state
  if (mWinApp->LowDoseMode()) {
    params->lowDoseArea = mScope->GetLowDoseArea();
    if (params->lowDoseArea >= 0 && !saveEvenLD)
      return;
  }
  params->magIndex = mScope->GetMagIndex();
  if (!params->magIndex)
    params->camLenIndex = mScope->GetCamLenIndex();
  params->spotSize = mScope->GetSpotSize();
  params->intensity = mScope->GetIntensity();
  GetProbeOrAlpha(params->probeMode, params->alpha);
}

// Set the scope state to values in the given parameter structure, or just set the low
// dose area unless ignoreLD is true
void CMultiTSTasks::SetScopeStateFromVppParams(VppConditionParams *params, bool ignoreLD)
{

  // Restore a low dose area, or set the state in hopefully the right order
  if (params->lowDoseArea >= 0 && !ignoreLD) {
    mScope->GotoLowDoseArea(params->lowDoseArea);
    return;
  }
  if (params->magIndex)
    mScope->SetMagIndex(params->magIndex);
  else
    mScope->SetCamLenIndex(params->camLenIndex);
  SetProbeOrAlpha(params->probeMode, params->alpha);
  mScope->SetSpotSize(params->spotSize);
  mScope->SetIntensity(params->intensity, params->spotSize);
}

// Start the conditioning process
int CMultiTSTasks::ConditionPhasePlate(bool movePlate)
{
  double dist, minDist = 1.e30;
  int ind, nextTask;
  MapItemArray *itemArray;
  CMapDrawItem *item;
  CString *strPtr;
  ControlSet  *conSet = mWinApp->GetConSets() + TRACK_CONSET;
  int targetSize = B3DMAX(512, mCamera->TargetSizeForTasks());

  // Copy params if it is open then initialize variables for keeping track of state
  if (mWinApp->mVPPConditionSetup) {
    mWinApp->mVPPConditionSetup->StoreParameters();
    mVppParams = mWinApp->mVPPConditionSetup->mParams;
  }

  mVppNearPosIndex = -1;
  mVppAcquireIndex = -1;
  mVppNeedRealign = false;
  mVppGotoNextPos = movePlate;
  mVppLoweredMag = false;
  mVppSavedState.magIndex = -1;
  mVppSavedState.lowDoseArea = -1;
  mVppFinishing = 0;
  mVppUnblankedForExp = false;
  mVppSettling = mVppExposing = false;

  // Set up which settings to use
  mVppWhichSettings = mVppParams.whichSettings;
  mLowDose = mWinApp->LowDoseMode() ? 1 : 0;
  if (!mLowDose)
    mVppWhichSettings = VPPCOND_SETTINGS;
  if (!mLowDose && mWinApp->DoingTiltSeries()) {
    SEMMessageBox("You cannot condition a phase plate outside\n"
      "of Low Dose mode during a tilt series");
    return 1;
  }
  if (mWinApp->DoingTiltSeries())
    mVppWhichSettings = VPPCOND_TRIAL;
  if (mVppWhichSettings == VPPCOND_SETTINGS && mVppParams.magIndex <= 0) {
    SEMMessageBox("You cannot condition a phase plate without defining settings to use");
    return 1;
  }

  // Find nearest navigator point if option set and appropriate
  if (mVppParams.useNearestNav && !mWinApp->StartedTiltSeries() && mWinApp->mNavigator &&
    !mVppParams.navText.IsEmpty()) {
    itemArray = mWinApp->mNavigator->GetItemArray();
    mScope->GetStagePosition(mVppStageX, mVppStageY, dist);
    for (ind = 0; ind < itemArray->GetSize(); ind++) {
      item = itemArray->GetAt(ind);
      strPtr = mVppParams.useNavNote ? &item->mNote : &item->mLabel;
      if (strPtr->Find(mVppParams.navText) == 0) {
        dist = sqrt(pow(mVppStageX - item->mStageX, 2.) +
          pow(mVppStageY - item->mStageY, 2.));
        if (dist < minDist) {
          mVppNearPosIndex = ind;
          minDist = dist;
        }
      }
    }

    // Get current acquire item if possible, and retain position if running nav acquire
    // and it has done a realign
    if (mVppNearPosIndex >= 0) {
      mVppAcquireIndex = mWinApp->mNavigator->GetAcquireIndex();
      mVppNeedRealign = mVppAcquireIndex >= 0 &&
        mWinApp->mNavigator->GetRealignedInAcquire();
    }
  }

  // Save state blanking and make sure it is set to blank when down to start with
  // Save screen state
  mVppSavedBlanking = mScope->GetBeamBlanked();
  if (mLowDose) {
    mVppSavedLDSkipBlanking = mScope->GetSkipBlankingInLowDose();
    mScope->SetSkipBlankingInLowDose(false);
    mScope->SetBlankWhenDown(true);
  }
  mVppOrigScreenPos = mVppCurScreenPos = mScope->GetScreenPos();

  // Set the task to do after possible reference image depending on what is being done
  nextTask = CPP_START_EXPOSURE;
  if (mVppCurScreenPos == spUp || mVppNeedRealign)
    nextTask = CPP_DROP_SCREEN;
  if (mVppGotoNextPos)
    nextTask = CPP_GOTO_NEXT_POS;
  if (mVppNearPosIndex >= 0)
    nextTask = CPP_VISIT_NAV_POS;
  if (mVppCurScreenPos == spDown && !mScope->GetBeamBlanked())
    mScope->BlankBeam(true, "ConditionPhasePlate");
  mConditioningVPP = true;
  mWinApp->UpdateBufferWindows();
  mWinApp->SetStatusText(MEDIUM_PANE, "CONDITIONING PHASE PLATE");

  // If need a reference shot, start it now
  if (mVppNeedRealign) {
    mComplexTasks->MakeTrackingConSet(conSet, targetSize);
    mComplexTasks->LowerMagIfNeeded(mComplexTasks->FindMaxMagInd(mMinNavVisitField, -2),
      0.7f, 0.3f, TRACK_CONSET);
    mVppLoweredMag = true;
    mCamera->SetObeyTiltDelay(false);
    mCamera->SetRequiredRoll(1);
    mComplexTasks->StartCaptureAddDose(mComplexTasks->GetLowMagConSet());
    mWinApp->AddIdleTask(SEMStageCameraBusy, TASK_CONDITION_VPP, nextTask, 0);
  } else {
    VppConditionNextTask(nextTask);
  }

  return 0;
}

// Do the next task in conditioning
void CMultiTSTasks::VppConditionNextTask(int param)
{
  const int numCurrents = 5;
  float currents[numCurrents], median;
  int currentInterval = 400, initCurrentWait = 1000;
  int ind, nextTask = CPP_START_EXPOSURE;
  CString str;
  StageMoveInfo smi;

  // If a shot was taken, signified by the lowered mag flag, restore mag, set screen pos
  // to up now, and do the autoalign if it is shot at the end
  if (mVppLoweredMag) {
    mVppCurScreenPos = spUp;
    mComplexTasks->RestoreMagIfNeeded();
    mVppLoweredMag = false;
    mImBufs->mCaptured = BUFFER_TRACKING;
    if (param == CPP_RESTORE_SCREEN)
      mShiftManager->AutoAlign(1, 0);
  }

  // If it was unblanked for exposure, get it blanked
  if (mVppUnblankedForExp) {
    mVppUnblankedForExp = false;
    if (mLowDose)
      mScope->SetBlankWhenDown(true);
    mScope->BlankBeam(true, "VppNextTask done");
  }

  // If we are in finishing phase after interrupting an early step, set the next step
  // as needed depending on what was actually done
  if (mVppFinishing) {
    if (param == CPP_VISIT_NAV_POS)
      param = CPP_RESTORE_SCREEN;
    else if (param < CPP_RETURN_TO_POS) {
      param = CPP_RESTORE_SCREEN;
      if (mVppNeedRealign)
        param = CPP_TRACK_SHOT;
      if (mVppNearPosIndex >= 0)
        param = CPP_RETURN_TO_POS;
    }
  }

  // The switch on actions
  switch (param) {

    // Go to another Nav position
  case CPP_VISIT_NAV_POS:
    if (mWinApp->mNavigator->MoveToItem(mVppNearPosIndex, true)) {
      StopVppCondition();
      return;
    }

    // Set next task
    if (mVppCurScreenPos == spUp)
      nextTask = CPP_DROP_SCREEN;
    if (mVppGotoNextPos)
      nextTask = CPP_GOTO_NEXT_POS;
    mWinApp->AddIdleTask(SEMStageCameraBusy, TASK_CONDITION_VPP, nextTask, 20000);
    return;

    // Go to next phase plate position
  case CPP_GOTO_NEXT_POS:
    if (!mScope->MovePhasePlateToNextPos()) {
      SEMMessageBox("Phase plate movement is not supported");
      StopVppCondition();
      return;
    }
    mWinApp->SetStatusText(SIMPLE_PANE, "ADVANCING PP POS");
    mWinApp->AddIdleTask(CEMscope::TaskApertureBusy, TASK_CONDITION_VPP,
      CPP_NEXT_POS_WAIT, 20000);
    return;

    // Settle after going to new position
  case CPP_NEXT_POS_WAIT:
    if (mVppCurScreenPos == spUp)
      nextTask = CPP_DROP_SCREEN;
    mVppSettleStart = GetTickCount();
    mVppSettling = true;
    mVppLastRemaining = 10000;
    mWinApp->AddIdleTask(TASK_CONDITION_VPP, nextTask, 0);
    return;

    // Drop the screen
  case CPP_DROP_SCREEN:
    mScope->BlankBeam(true, "VppNextTask DROP_SCREEN");
    mScope->SetScreenPos(spDown);
    mVppCurScreenPos = spDown;
    mWinApp->SetStatusText(SIMPLE_PANE, "LOWERING SCREEN");
    mWinApp->AddIdleTask(CEMscope::TaskScreenBusy, TASK_CONDITION_VPP, CPP_START_EXPOSURE,
      20000);
    return;

    // Start the exposure
  case CPP_START_EXPOSURE:

    // Save and set the scope state; saved state includes a low dose area
    SaveScopeStateInVppParams(&mVppSavedState, false);
    if (mVppWhichSettings == VPPCOND_SETTINGS)
      SetScopeStateFromVppParams(&mVppParams, false);
    else
      mScope->GotoLowDoseArea(mVppWhichSettings == VPPCOND_TRIAL ?
        TRIAL_CONSET : RECORD_CONSET);

    // Unblank and get start time; set  up what to do when it is over
    if (mLowDose)
      mScope->SetBlankWhenDown(false);
    mScope->BlankBeam(false, "VppNextTask START_EXPOSURE");
    mVppUnblankedForExp = true;
    mVppExposeStart = GetTickCount();
    mVppExposing = true;
    mVppLastRemaining = 10000;
    nextTask = CPP_RESTORE_SCREEN;
    if (mVppNeedRealign)
      nextTask = CPP_TRACK_SHOT;
    if (mVppNearPosIndex >= 0)
      nextTask = CPP_RETURN_TO_POS;

    // set up time or measure current to estimate time
    if (mVppParams.timeInstead) {
      mVppTimeToExpose = (float)mVppParams.seconds;
    } else {
      Sleep(initCurrentWait);
      for (ind = 0; ind < numCurrents; ind++) {
        currents[ind] = (float)mScope->GetScreenCurrent();
        Sleep(currentInterval);
      }
      rsFastMedianInPlace(&currents[0], numCurrents, &median);
      if (1000. * median < mVppParams.nanoCoulombs) {
        str.Format("Screen current is too low to condition phase plate:\r\n"
          "%.3f na (median of %.3f, %.3f, %.3f, %.3f, %.3f)", median, currents[0],
          currents[1], currents[2], currents[3], currents[4]);
        SEMMessageBox(str);
        mWinApp->AppendToLog(str);
        mVppFinishing = 1;
      }
      mVppTimeToExpose = (float)(mVppParams.nanoCoulombs / median);
      PrintfToLog("Median current = %.3f na, conditioning plate for %d sec", median,
        B3DNINT(mVppTimeToExpose));
    }

    mWinApp->AddIdleTask(TASK_CONDITION_VPP, nextTask, 0);
    return;

    // Return to the acquire item if neccessary
  case CPP_RETURN_TO_POS:
    if (mVppAcquireIndex < 0 ||
      mWinApp->mNavigator->MoveToItem(mVppAcquireIndex, true)) {
      smi.x = mVppStageX;
      smi.y = mVppStageY;
      smi.axisBits = axisXY;
      mScope->MoveStage(smi);
    }
    nextTask = CPP_RESTORE_SCREEN;
    if (mVppNeedRealign)
      nextTask = CPP_TRACK_SHOT;
    mWinApp->AddIdleTask(SEMStageCameraBusy, TASK_CONDITION_VPP, nextTask, 20000);
    return;

    // Take a tracking shot if necessary
  case CPP_TRACK_SHOT:
    mComplexTasks->LowerMagIfNeeded(mComplexTasks->FindMaxMagInd(mMinNavVisitField, -2),
      0.7f, 0.3f, TRACK_CONSET);
    mVppLoweredMag = true;
    mComplexTasks->StartCaptureAddDose(mComplexTasks->GetLowMagConSet());
    mWinApp->AddIdleTask(SEMStageCameraBusy, TASK_CONDITION_VPP, CPP_RESTORE_SCREEN, 0);
    return;

    // Restore the screen state
  case CPP_RESTORE_SCREEN:
    if (mScope->GetScreenPos() != mVppOrigScreenPos) {
      mScope->SetScreenPos(mVppOrigScreenPos);
      mWinApp->SetStatusText(SIMPLE_PANE, "RAISING SCREEN");
      mWinApp->AddIdleTask(CEMscope::TaskScreenBusy, TASK_CONDITION_VPP, CPP_FINISHED,
        20000);
      return;
    }
    // If screen OK, fall through to finish

    // Set finishing to 1 for a normal end if actually get to end to make sure it stops
  case CPP_FINISHED:
    mVppFinishing = 1;
    StopVppCondition();
    break;
  }

}

// The busy function is used only for the settling/exposing steps, it tests remaining time
// and updates the status bar every 2 seconds
int CMultiTSTasks::VppConditionBusy()
{
  CString str;
  double remaining;
  if (mVppFinishing || !mConditioningVPP)
    return 0;
  if (mVppSettling)
    remaining = mVppParams.postMoveDelay - SEMTickInterval(mVppSettleStart) / 1000.;
  else
    remaining = mVppTimeToExpose - SEMTickInterval(mVppExposeStart) / 1000.;
  if (remaining > 0) {
    if (B3DNINT(remaining) < mVppLastRemaining - 1) {
      mVppLastRemaining = B3DNINT(remaining);
      str.Format("%s: %d", mVppSettling ? "SETTLING" : "EXPOSING", mVppLastRemaining);
      mWinApp->SetStatusText(SIMPLE_PANE, str);
    }
    return 1;
  }

  // If done, set finishing to 1
  if (mVppExposing)
    mVppFinishing = 1;
  mVppSettling = false;
  mVppExposing = false;
  mWinApp->SetStatusText(SIMPLE_PANE, "");
  return 0;
}

// This will get called if some operation throws an error or times out, it will make
// the finishing sequence happen
void CMultiTSTasks::VppConditionCleanup(int error)
{
  if (error == IDLE_TIMEOUT_ERROR)
    SEMMessageBox(_T("Time out doing an operation for conditioning phase plate"));
  StopVppCondition();
  mWinApp->ErrorOccurred(error);
}

// Normal, error, or user stop:
void CMultiTSTasks::StopVppCondition(void)
{
  if (!mConditioningVPP)
    return;

  // Reserve the value of 1 for a true end: if error or stop comes in, set it to 2 and
  // try to go on with finishing, unless STOP pressed 2 more times (unique, give it a try)
  if (mVppFinishing != 1) {
    mVppFinishing = B3DMAX(2, mVppFinishing + 1);
    if (mVppFinishing < 4) {
      mWinApp->SetStatusText(SIMPLE_PANE, "FINISHING");
      return;
    } else
      mWinApp->SetStatusText(SIMPLE_PANE, "ABORTING");
  }

  // Restore scope state, blanking property and beam blank
  if (mVppLoweredMag)
    mComplexTasks->RestoreMagIfNeeded();
  if (mVppSavedState.magIndex >= 0 || mVppSavedState.lowDoseArea >= 0)
    SetScopeStateFromVppParams(&mVppSavedState, false);
  if (mLowDose) {
    mScope->SetSkipBlankingInLowDose(mVppSavedLDSkipBlanking);
    mScope->SetBlankWhenDown(mWinApp->mLowDoseDlg.m_bBlankWhenDown);
  }
  mScope->BlankBeam(mVppSavedBlanking, "StopVppCondition");
  mConditioningVPP = false;
  mCamera->SetRequiredRoll(0);
  mCamera->SetObeyTiltDelay(false);
  mWinApp->UpdateBufferWindows();
  mWinApp->SetStatusText(SIMPLE_PANE, "");
  mWinApp->SetStatusText(MEDIUM_PANE, "");
}

