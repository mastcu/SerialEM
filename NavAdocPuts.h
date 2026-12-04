{
#ifndef PARALLEL_TS_PARAMS
#define PUT_MATRIX(mbr, nam)  \
  fvals[0] = item->mbr.xpx;   \
  fvals[1] = item->mbr.xpy;   \
  fvals[2] = item->mbr.ypx;   \
  fvals[3] = item->mbr.ypy;   \
  ADOC_PUT(FloatArray(ADOC_ARG, nam, &fvals[0], 4));

CString adocStr, valStr, keyStr;
  float fvals[4];
  int jnd;
  ADOC_PUT(Integer(ADOC_ARG, "Color", item->mColor));
  ADOC_PUT(ThreeFloats(ADOC_ARG, "StageXYZ", item->mStageX,
                       item->mStageY, item->mStageZ));
  ADOC_PUT(Integer(ADOC_ARG, "NumPts", item->mNumPoints));
  if (item->mCorner)
    ADOC_PUT(Integer(ADOC_ARG, "Corner", 1));

  // Yes the default for draw is on save only if off
  if (!item->mDraw)
    ADOC_PUT(Integer(ADOC_ARG, "Draw", 0));
  if (item->mRegPoint)
    ADOC_PUT(Integer(ADOC_ARG, "RegPt", item->mRegPoint));
  ADOC_PUT(Integer(ADOC_ARG, "Regis", item->mRegistration));
  ADOC_PUT(Integer(ADOC_ARG, "Type", item->mType));
  if (!item->mNote.IsEmpty()) 
    ADOC_PUT(KeyValue(ADOC_ARG, "Note", (LPCTSTR)item->mNote));
  if (item->mGroupID)
    ADOC_PUT(Integer(ADOC_ARG, "GroupID", item->mGroupID));
  if (item->mPolygonID)
    ADOC_PUT(Integer(ADOC_ARG, "PolyID", item->mPolygonID));
  if (item->mImported)
    ADOC_PUT(Integer(ADOC_ARG, "Imported", item->mImported));
  if (item->mSuperMontX >= 0 || item->mSuperMontY >= 0)
    ADOC_PUT(TwoIntegers(ADOC_ARG, "SuperMontXY",
                          item->mSuperMontX, item->mSuperMontY));

  // Put out original registration only if it differs
  if (item->mOriginalReg != item->mRegistration)
    ADOC_PUT(Integer(ADOC_ARG, "OrigReg", item->mOriginalReg));
  if (item->mFlags)
    ADOC_PUT(Integer(ADOC_ARG, "Flags", item->mFlags));
  if (item->mDrawnOnMapID)
    ADOC_PUT(Integer(ADOC_ARG, "DrawnID", item->mDrawnOnMapID));
  if (item->mBacklashX || item->mBacklashY)
    ADOC_PUT(TwoFloats(ADOC_ARG, "BklshXY",
                        item->mBacklashX, item->mBacklashY));
  if (item->mAtSamePosID)
    ADOC_PUT(Integer(ADOC_ARG, "SamePosId", item->mAtSamePosID));
  if (item->mAcquiredAtID)
    ADOC_PUT(Integer(ADOC_ARG, "AcquiredAtID", item->mAcquiredAtID));
  if (item->mRawStageX != NO_RAW_STAGE || item->mRawStageY != NO_RAW_STAGE)
    ADOC_PUT(TwoFloats(ADOC_ARG, "RawStageXY", item->mRawStageX,
                       item->mRawStageY));
  if (item->mAcquire)
    ADOC_PUT(Integer(ADOC_ARG, "Acquire", 1));

  // No need to subtract 1, it should be saved as is
  if (item->mPieceDrawnOn >= 0)
    ADOC_PUT(Integer(ADOC_ARG, "PieceOn", item->mPieceDrawnOn));
  if (item->mXinPiece >= 0. && item->mYinPiece >= 0.)
    ADOC_PUT(TwoFloats(ADOC_ARG, "XYinPc", item->mXinPiece, item->mYinPiece));
  if (item->mMapMagInd > 0)
    ADOC_PUT(Integer(ADOC_ARG, "MapMagInd", item->mMapMagInd));
  if (item->IsMap()) {
    ADOC_PUT(KeyValue(ADOC_ARG, "MapFile",  (LPCTSTR)item->mMapFile));
    ADOC_PUT(Integer(ADOC_ARG, "MapID", item->mMapID));
    ADOC_PUT(Integer(ADOC_ARG, "FitToPolygonID", item->mFitToPolygonID));
    ADOC_PUT(Integer(ADOC_ARG, "MapMontage", item->mMapMontage));
    ADOC_PUT(Integer(ADOC_ARG, "MapSection",item->mMapSection));
    ADOC_PUT(Integer(ADOC_ARG, "MapBinning",item->mMapBinning));
    ADOC_PUT(Integer(ADOC_ARG, "MapCamera", item->mMapCamera));
    PUT_MATRIX(mMapScaleMat, "MapScaleMat");
    if (item->mGridMapXform) {
      ADOC_PUT(FloatArray(ADOC_ARG, "GridMapXform", &item->mGridMapXform[0], 6));
    }
    if (item->mImported) {
      PUT_MATRIX(mAppliedImportXform, "ImportXform");
    }
    if (item->mImageStretchXform.xpx != 1. || item->mImageStretchXform.ypy != 1. ||
      item->mImageStretchXform.xpy != 0. || item->mImageStretchXform.ypx != 0.) {
      PUT_MATRIX(mImageStretchXform, "StretchXform");
    }
    ADOC_PUT(TwoIntegers(ADOC_ARG, "MapWidthHeight", item->mMapWidth,
                         item->mMapHeight));

    ADOC_PUT(TwoFloats(ADOC_ARG, "MapMinMaxScale", item->mMapMinScale,
                       item->mMapMaxScale));
    ADOC_PUT(TwoIntegers(ADOC_ARG, "MapFramesXY", item->mMapFramesX,
                         item->mMapFramesY));
    ADOC_PUT(Integer(ADOC_ARG, "MontBinning", item->mMontBinning));
    ADOC_PUT(Float(ADOC_ARG, "MapExposure",item->mMapExposure));
    ADOC_PUT(Float(ADOC_ARG, "MapSettling",item->mMapSettling));
    ADOC_PUT(Integer(ADOC_ARG, "ShutterMode", item->mShutterMode));
    ADOC_PUT(Integer(ADOC_ARG, "MapSpotSize", item->mMapSpotSize));

    ADOC_PUT(Double(ADOC_ARG, "MapIntensity", item->mMapIntensity));
    ADOC_PUT(Integer(ADOC_ARG, "MapSlitIn", item->mMapSlitIn ? 1 : 0));
    ADOC_PUT(Float(ADOC_ARG, "MapSlitWidth", item->mMapSlitWidth));
    ADOC_PUT(Float(ADOC_ARG, "MapEnergyLoss", item->mMapEnergyLoss));
    if (item->mRotOnLoad)
      ADOC_PUT(Integer(ADOC_ARG, "RotOnLoad", 1));
    if (item->mRealignedID)
      ADOC_PUT(Integer(ADOC_ARG, "RealignedID", item->mRealignedID));
    if (item->mRegisteredToID)
      ADOC_PUT(Integer(ADOC_ARG, "RegisteredToID", item->mRegisteredToID));
    if (item->mRealignErrX || item->mRealignErrX)
      ADOC_PUT(TwoFloats(ADOC_ARG, "RealignErrXY", item->mRealignErrX,
                         item->mRealignErrX));
    if (item->mLocalRealiErrX || item->mLocalRealiErrX)
      ADOC_PUT(TwoFloats(ADOC_ARG, "LocalErrXY", item->mLocalRealiErrX,
                         item->mLocalRealiErrX));
    if (item->mRealignReg)
      ADOC_PUT(Integer(ADOC_ARG, "RealignReg",item->mRealignReg));
    ADOC_PUT(Integer(ADOC_ARG, "ImageType", item->mImageType));
    ADOC_PUT(Integer(ADOC_ARG, "MontUseStage", 
                     item->mMontUseStage));
    if (item->mDefocusOffset)
      ADOC_PUT(Float(ADOC_ARG, "DefocusOffset", item->mDefocusOffset));
    if (item->mHighFocusScale > 0)
      ADOC_PUT(TwoFloats(ADOC_ARG, "HighFocScaleRot", item->mHighFocusScale,
        item->mHighFocusRotation));
    if (item->mK2ReadMode)
      ADOC_PUT(Integer(ADOC_ARG, "K2ReadMode", item->mK2ReadMode));
    if (item->mNetViewShiftX || item->mNetViewShiftY)
      ADOC_PUT(TwoFloats(ADOC_ARG, "NetViewShiftXY", item->mNetViewShiftX,
                         item->mNetViewShiftY));
    if (item->mMapAlpha != -999)
      ADOC_PUT(Integer(ADOC_ARG, "MapAlpha", item->mMapAlpha));
    if (item->mViewBeamShiftX || item->mViewBeamShiftY)
      ADOC_PUT(TwoFloats(ADOC_ARG, "ViewBeamShiftXY", item->mViewBeamShiftX,
                         item->mViewBeamShiftY));
    if (item->mViewBeamTiltX || item->mViewBeamTiltY)
      ADOC_PUT(TwoFloats(ADOC_ARG, "ViewBeamTiltXY", item->mViewBeamTiltX,
                         item->mViewBeamTiltY));
    ADOC_PUT(Integer(ADOC_ARG, "MapProbeMode", item->mMapProbeMode));
    ADOC_PUT(Integer(ADOC_ARG, "MapLDConSet", item->mMapLowDoseConSet));
    if (item->mMapTiltAngle > RAW_STAGE_TEST)
      ADOC_PUT(Float(ADOC_ARG, "MapTiltAngle", item->mMapTiltAngle));
  } else {
    if (item->mMapID)
      ADOC_PUT(Integer(ADOC_ARG, "MapID", item->mMapID));
  }
  if (item->mFocusAxisPos > EXTRA_VALUE_TEST) {
    ADOC_PUT(Float(ADOC_ARG, "FocusAxisPos", (float)item->mFocusAxisPos));
    ADOC_PUT(TwoIntegers(ADOC_ARG, "LDAxisAngle", item->mRotateFocusAxis,
      item->mFocusAxisAngle));
    ADOC_PUT(TwoIntegers(ADOC_ARG, "FocusOffsets", item->mFocusXoffset, 
      item->mFocusYoffset));
  }
  if (item->mTSstartAngle > EXTRA_VALUE_TEST) {
    ADOC_PUT(TwoFloats(ADOC_ARG, "TSstartEndAngles", item->mTSstartAngle,
      item->mTSendAngle));
    if (item->mTSbidirAngle > EXTRA_VALUE_TEST)
      ADOC_PUT(Float(ADOC_ARG, "TSbidirAngle", item->mTSbidirAngle));
  }
  if (item->mTargetDefocus > EXTRA_VALUE_TEST)
    ADOC_PUT(Float(ADOC_ARG, "TargetDefocus", item->mTargetDefocus));
  if (item->mNumXholes && item->mNumYholes) {
    ADOC_PUT(TwoIntegers(ADOC_ARG, "HoleArray", item->mNumXholes, item->mNumYholes));
    if (item->mNumSkipHoles) {
      skipIndex.resize(2 * item->mNumSkipHoles);
      for (jnd = 0; jnd < 2 * item->mNumSkipHoles; jnd++)
        skipIndex[jnd] = item->mSkipHolePos[jnd];
      ADOC_PUT(IntegerArray(ADOC_ARG, "SkipHoles", &skipIndex[0], 
        2 * item->mNumSkipHoles));
    }
  }
  if (item->mXHoleISSpacing[0] != 0. || item->mYHoleISSpacing[0] != 0.) {
    ADOC_PUT(ThreeFloats(ADOC_ARG, "HoleISXspacing", item->mXHoleISSpacing[0],
      item->mXHoleISSpacing[1], item->mXHoleISSpacing[2]));
    ADOC_PUT(ThreeFloats(ADOC_ARG, "HoleISYspacing", item->mYHoleISSpacing[0],
      item->mYHoleISSpacing[1], item->mYHoleISSpacing[2]));
  }
  if (item->mFoundHoleSize != 0. && item->mFoundHoleSpacing != 0.) {
    ADOC_PUT(TwoFloats(ADOC_ARG, "HoleSizeSpacing", item->mFoundHoleSize, 
      item->mFoundHoleSpacing));
  }
  if (item->mMarkerShiftX > EXTRA_VALUE_TEST) {
    ADOC_PUT(TwoFloats(ADOC_ARG, "MarkerShift", item->mMarkerShiftX, 
      item->mMarkerShiftY));
    ADOC_PUT(Integer(ADOC_ARG, "ShiftCohortID", item->mShiftCohortID));
  }
  if (item->mShiftInImageX > EXTRA_VALUE_TEST)
    ADOC_PUT(TwoFloats(ADOC_ARG, "ShiftInImage", item->mShiftInImageX,
      item->mShiftInImageY));
  for (jnd = 1; jnd <= MAX_NAV_USER_VALUES; jnd++) {
    if (!mHelper->GetUserValue(item, jnd, valStr)) {
      keyStr.Format("UserValue%d", jnd);
      ADOC_PUT(KeyValue(ADOC_ARG, (LPCTSTR)keyStr, (LPCTSTR)valStr));
    }
  }
  if (item->mTSparamIndex >= 0)
    ADOC_PUT(Integer(ADOC_ARG, "TSparamIndex", item->mTSparamIndex));
  if (item->mParallelTSIndex >= 0)
    ADOC_PUT(Integer(ADOC_ARG, "ParallelTSIndex", item->mParallelTSIndex));
  if (item->mMontParamIndex >= 0)
    ADOC_PUT(Integer(ADOC_ARG, "MontParamIndex", item->mMontParamIndex));
  if (item->mFilePropIndex >= 0)
    ADOC_PUT(Integer(ADOC_ARG, "FilePropIndex", item->mFilePropIndex));
  if (!item->mFileToOpen.IsEmpty())
    ADOC_PUT(KeyValue(ADOC_ARG, "FileToOpen", (LPCTSTR)item->mFileToOpen));
  if (item->mStateIndex >= 0)
    ADOC_PUT(Integer(ADOC_ARG, "StateIndex", item->mStateIndex));

  ADOC_PUT(FloatArray(ADOC_ARG, "PtsX", &item->mPtX[0], item->mNumPoints));
  ADOC_PUT(FloatArray(ADOC_ARG, "PtsY", &item->mPtY[0], item->mNumPoints));
  if (item->mNumIStargets)
    ADOC_PUT(FloatArray(ADOC_ARG, "IStargets", &item->mIStargetsXY[0], 
      2 * item->mNumIStargets));
  if (item->mMagOfIStargets > 0)
    ADOC_PUT(Integer(ADOC_ARG, "TargetMag", item->mMagOfIStargets));

  if (item->mEDMPercent >= 0)
    ADOC_PUT(Float(ADOC_ARG, "EDMPercent", item->mEDMPercent));
  if (item->mObjectiveAp >= 0)
    ADOC_PUT(Integer(ADOC_ARG, "ObjectiveAperture", item->mObjectiveAp));
  if (item->mCondenserAp >= 0)
    ADOC_PUT(Integer(ADOC_ARG, "CondenserAperture", item->mCondenserAp));
  if (item->mJeolC1Ap >= 0)
    ADOC_PUT(Integer(ADOC_ARG, "JeolC1Aperture", item->mJeolC1Ap));
#undef PUT_MATRIX
#else
  if (parTS->firstPrevMapID != 0)
    ADOC_PUT(Integer(ADOC_ARG, "FirstPrevMapID", parTS->firstPrevMapID));
  if (parTS->prevSectNums.size() > 0)
    ADOC_PUT(IntegerArray(ADOC_ARG, "PrevSectNums", &parTS->prevSectNums[0],
    (int)parTS->prevSectNums.size()));
  if (parTS->xShiftInImage.size() > 0) {
    ADOC_PUT(FloatArray(ADOC_ARG, "XShiftInImage", &parTS->xShiftInImage[0],
      (int)parTS->xShiftInImage.size()));
    ADOC_PUT(FloatArray(ADOC_ARG, "YShiftInImage", &parTS->yShiftInImage[0],
      (int)parTS->yShiftInImage.size()));
  }
  if (parTS->xCoordInArea.size() > 0) {
    ADOC_PUT(FloatArray(ADOC_ARG, "XinAreaMap", &parTS->xCoordInArea[0],
      (int)parTS->xCoordInArea.size()));
    ADOC_PUT(FloatArray(ADOC_ARG, "YinAreaMap", &parTS->yCoordInArea[0],
      (int)parTS->yCoordInArea.size()));
  }
  ADOC_PUT(Float(ADOC_ARG, "PreTilt", parTS->preTilt));
  ADOC_PUT(Float(ADOC_ARG, "XPitchAngle", parTS->xPitchAngle));
  ADOC_PUT(Float(ADOC_ARG, "MappingTilt", parTS->mappingTilt));
  ADOC_PUT(Float(ADOC_ARG, "MaxTilt", parTS->maxTiltFromStart));
  ADOC_PUT(Integer(ADOC_ARG, "NavID", parTS->navID));
  ADOC_PUT(Integer(ADOC_ARG, "SkipCenter", parTS->skipCenter))
#endif
}
