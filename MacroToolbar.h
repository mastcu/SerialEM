#pragma once
#include "afxwin.h"
#include "BaseDlg.h"
#include "MyButton.h"

class CMacroProcessor;
// CMacroToolbar dialog

class CMacroToolbar : public CBaseDlg
{
public:
	CMacroToolbar(CWnd* pParent = NULL, int toolID = 0);   // standard constructor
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
  afx_msg void OnNcLButtonDown(UINT nHitTest, CPoint point);

	DECLARE_MESSAGE_MAP()

private:
  int mWinWidthOrig, mButWidthOrig;
  int mButHeightOrig;
  int mMinButWidth;
  int mGutterHeight;
  int mLeftPos, mTopPos;
  int mBaseWinHeight;
  CMacCmd *mMacroProcessor;
  int mToolbarID;

public:
  GetSetMember(int, ToolbarID);
  int GetMinButHeight(void) { return B3DNINT(0.8 * mButHeightOrig); };
  GetMember(int, MinButWidth);
  void UpdateSettings(void);
  void Update(void);
  CString GetScriptDisplayName(int index);
  void SetOneMacroLabel(int num);
  void ApplyLayout(int num = -1, int butHeight = -1, int butWidth = -1, 
    CString toolName = "", IntVec *inds = NULL);
  CMyButton mRunButtons[MAX_MACROS];
};
