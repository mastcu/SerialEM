#pragma once
#include "afxcmn.h"


// CLPPTuningDlg dialog

class CLPPTuningDlg : public CBaseDlg
{

public:
	CLPPTuningDlg(CWnd* pParent = NULL);   // standard constructor
	virtual ~CLPPTuningDlg();

// Dialog Data
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_LPP_TUNING_DLG };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
  virtual BOOL OnInitDialog();
  virtual void OnOK();

	DECLARE_MESSAGE_MAP()
public:
  float m_fTrialExp;
  int m_iTargetSize;
  CSpinButtonCtrl m_sbcMaxIterations;
  CString m_strMaxIterations;
  float m_fMinFreqErr;
  float m_fC3Thresh;
  BOOL m_bAllMultiRec;
  BOOL m_bAllPtsTargets;
  int mMaxIterations;
  afx_msg void OnDeltaposSpinMaxIterations(NMHDR *pNMHDR, LRESULT *pResult);
  int m_iEveryMSimage;
};
