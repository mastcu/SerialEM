// LPPTuningDlg.cpp : implementation file
//

#include "stdafx.h"
#include "SerialEM.h"
#include "LPPTuningDlg.h"
#include "AutoTuning.h"
#include "afxdialogex.h"

#define MAX_ITERATIONS 6

// CLPPTuningDlg dialog

CLPPTuningDlg::CLPPTuningDlg(CWnd* pParent /*=NULL*/)
	: CBaseDlg(IDD_LPP_TUNING_DLG, pParent)
  , m_fTrialExp(0)
  , m_iTargetSize(128)
  , m_strMaxIterations(_T(""))
  , m_fMinFreqErr(0)
  , m_fC3Thresh(0)
  , m_bAllMultiRec(FALSE)
  , m_bAllPtsTargets(FALSE)
  , m_iEveryMSimage(0)
{

}

CLPPTuningDlg::~CLPPTuningDlg()
{
}

void CLPPTuningDlg::DoDataExchange(CDataExchange* pDX)
{
  CBaseDlg::DoDataExchange(pDX);
  DDX_Text(pDX, IDC_EDIT_TRIAL_EXP, m_fTrialExp);
  DDV_MinMaxFloat(pDX, m_fTrialExp, 0.0, 10.f);
  DDX_Text(pDX, IDC_EDIT_TOT_REDUCTION, m_iTargetSize);
  DDV_MinMaxInt(pDX, m_iTargetSize, 128, 512);
  DDX_Control(pDX, IDC_SPIN_MAX_ITERATIONS, m_sbcMaxIterations);
  DDX_Text(pDX, IDC_STAT_MAX_ITERATIONS, m_strMaxIterations);
  DDX_Text(pDX, IDC_EDIT_MIN_FREQ_ERR, m_fMinFreqErr);
  DDV_MinMaxFloat(pDX, m_fTrialExp, 0.0, 10.f);
  DDX_Text(pDX, IDC_EDIT_C3_THRESH, m_fC3Thresh);
  DDV_MinMaxFloat(pDX, m_fC3Thresh, 0.0, 10.f);
  DDX_Check(pDX, IDC_CHECK_ALL_MULTI_REC, m_bAllMultiRec);
  DDX_Check(pDX, IDC_CHECK_ALL_PTS_TARGET, m_bAllPtsTargets);
  DDX_Radio(pDX, IDC_REVERY_HOLE, m_iEveryMSimage);
}


BEGIN_MESSAGE_MAP(CLPPTuningDlg, CBaseDlg)
  ON_NOTIFY(UDN_DELTAPOS, IDC_SPIN_MAX_ITERATIONS, &CLPPTuningDlg::OnDeltaposSpinMaxIterations)
END_MESSAGE_MAP()


// CLPPTuningDlg message handlers
BOOL CLPPTuningDlg::OnInitDialog()
{
  LPPTuningParams *param = mWinApp->mAutoTuning->GetLPPTuningParams();
  CBaseDlg::OnInitDialog();

  m_fTrialExp = param->trialExposure;
  m_iTargetSize = param->targetSize;
  mMaxIterations = param->maxIterations;
  m_fC3Thresh = param->C3ChangeThresh;
  m_fMinFreqErr = param->freqErrIterCrit;
  m_bAllMultiRec = (param->flags & LPP_EVERY_MULTI_HOLE) != 0;
  m_iEveryMSimage = (param->flags & LPP_EVERY_MULTI_REC) != 0;
  m_bAllPtsTargets = (param->flags & LPP_EVERY_PARTS_TARGET) != 0;
  m_strMaxIterations.Format("Maximum iterations: %d", mMaxIterations);
  m_sbcMaxIterations.SetRange(1, MAX_ITERATIONS);
  m_sbcMaxIterations.SetPos(mMaxIterations);
  UpdateData(false);

  return TRUE;
}

void CLPPTuningDlg::OnOK()
{
  LPPTuningParams *param = mWinApp->mAutoTuning->GetLPPTuningParams();
  UPDATE_DATA_TRUE;
  param->trialExposure = m_fTrialExp;
  param->targetSize = m_iTargetSize;
  param->maxIterations = mMaxIterations;
  param->C3ChangeThresh = m_fC3Thresh;
  param->freqErrIterCrit = m_fMinFreqErr;
  param->flags = (m_bAllMultiRec ? LPP_EVERY_MULTI_HOLE : 0) + 
    (m_iEveryMSimage ? LPP_EVERY_MULTI_REC : 0) +
    (m_bAllPtsTargets ? LPP_EVERY_PARTS_TARGET : 0);
  CBaseDlg::OnOK();
}

void CLPPTuningDlg::OnDeltaposSpinMaxIterations(NMHDR *pNMHDR, LRESULT *pResult)
{
  if (NewSpinnerValue(pNMHDR, pResult, 1, MAX_ITERATIONS, mMaxIterations))
    return;
  m_strMaxIterations.Format("Maximum iterations: %d", mMaxIterations);
  SetDlgItemText(IDC_STAT_MAX_ITERATIONS, m_strMaxIterations);
}
