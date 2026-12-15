#pragma once

#include "StdAfx.h"
#include "SerialEM.h"

// CMacroToolbarSettingsDlg dialog

class CMacroToolbarSettingsDlg : public CBaseDlg
{
	DECLARE_DYNAMIC(CMacroToolbarSettingsDlg)

public:
	CMacroToolbarSettingsDlg(CWnd* pParent = nullptr, int toolID = 0);  //modified constructor
	virtual ~CMacroToolbarSettingsDlg();

// Dialog Data
#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_MACROTOOLSETTINGS };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
	virtual BOOL OnInitDialog();
	virtual void OnOK();
	virtual void OnCancel();
	BOOL PreTranslateMessage(MSG *pMsg);

	DECLARE_MESSAGE_MAP()

private:
	int UpdateSettings();
  CMacCmd *mMacroProcessor;
	int mToolbarID;
	void UpdateMinButSizeText();

public:
	CString m_strName;												// The name of the toolbar
	afx_msg void OnEnKillfocusToolName();
	int m_iButHeight;													// button height
	afx_msg void OnEnKillfocusButHeight();
	CEdit m_butListScripts;
	CString m_strListScripts;
  afx_msg void OnEnKillfocusScriptList();
  int m_iButWidth;
	afx_msg void OnEnKillfocusButWidth();
	afx_msg void OnButApply();
	BOOL m_bShowToolbarIndexes;
	afx_msg void OnCheckShowToolbarIndexes();
};
