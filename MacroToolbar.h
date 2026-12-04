#pragma once
#include "afxwin.h"
#include "BaseDlg.h"
#include "MyButton.h"

class CMacroProcessor;
// CMacroToolbar dialog

class CMacroToolbar : public CBaseDlg
{
public:
	CMacroToolbar(CWnd* pParent = NULL);   // standard constructor
	virtual ~CMacroToolbar();
  BOOL OnToolTipNotify( UINT id, NMHDR * pNMHDR, LRESULT * pResult );

// Dialog Data
	enum { IDD = IDD_MACROTOOLBAR };

protected:
	virtual void DoDataExchange(CDataExchange* pDX);    // DDX/DDV support
  virtual void PostNcDestroy();
  afx_msg void OnCancel();
  afx_msg void OnRunButDraw(UINT nID, NMHDR *pNotifyStruct, LRESULT *result);
  virtual BOOL OnInitDialog();
  afx_msg void OnMacroRun(UINT nID);
  afx_msg void OnPaint();

	DECLARE_MESSAGE_MAP()

private:
  int mWinWidthOrig, mButWidthOrig;
  int mButHeightOrig;
  int mGutterHeight;
  int mLeftPos, mTopPos;
  int mBaseWinHeight;
  int mPanelStart[2];
  int mNumInPanel[2];
  CMacCmd *mMacroProcessor;

public:
  void UpdateSettings(void);
  void Update(void);
  void SetOneMacroLabel(int num);
  void SetLayout(int num, int butHeight, int butWidth, CString toolName = "", 
    IntVec *inds = NULL);
  CMyButton mRunButtons[MAX_MACROS];
};
