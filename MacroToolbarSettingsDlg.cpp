// CMacroToolbarSettingsDlg.cpp : implementation file
//

#include "StdAfx.h"
#include "MacroToolbarSettingsDlg.h"
#include "ParameterIO.h"
#include "MacroProcessor.h"
#include "MacroToolbar.h"
#include "Shared\cfsemshare.h"

#if defined(_DEBUG) && defined(_CRTDBG_MAP_ALLOC)
#define new DEBUG_NEW
#endif


// CMacroToolbarSettingsDlg dialog

IMPLEMENT_DYNAMIC(CMacroToolbarSettingsDlg, CBaseDlg)

CMacroToolbarSettingsDlg::CMacroToolbarSettingsDlg(CWnd* pParent /*=nullptr*/, int toolID)
	: CBaseDlg(IDD_MACROTOOLSETTINGS, pParent)
  , m_strName(_T(""))
  , m_iButHeight(0)
  , m_strListScripts(_T(""))
  , m_iButWidth(0)
  , m_bShowToolbarIndexes(FALSE)
{
  mMacroProcessor = mWinApp->mMacroProcessor;
  mToolbarID = toolID;
}

CMacroToolbarSettingsDlg::~CMacroToolbarSettingsDlg()
{
}

void CMacroToolbarSettingsDlg::DoDataExchange(CDataExchange* pDX)
{
  CBaseDlg::DoDataExchange(pDX);
  DDX_Text(pDX, IDC_EDIT_SETMACROTOOL_NAME, m_strName);
  DDX_Text(pDX, IDC_EDIT_SETMACROTOOL_BUTHEIGHT, m_iButHeight);
  DDX_MM_INT(pDX, IDC_EDIT_SETMACROTOOL_BUTHEIGHT, m_iButHeight, 0, 1000,
    "Height of script toolbar buttons");
  DDX_Control(pDX, IDC_EDIT_SETMACROTOOL_LIST, m_butListScripts);
  DDX_Text(pDX, IDC_EDIT_SETMACROTOOL_LIST, m_strListScripts);
  DDX_Text(pDX, IDC_EDIT_SETMACROTOOL_BUTWIDTH, m_iButWidth);
  DDX_MM_INT(pDX, IDC_EDIT_SETMACROTOOL_BUTWIDTH, m_iButWidth, 0, 1000,
    "Width of script toolbar buttons");
  DDX_Check(pDX, IDC_CHECK_SHOWTOOLBARINDEXES, m_bShowToolbarIndexes);
}


BEGIN_MESSAGE_MAP(CMacroToolbarSettingsDlg, CBaseDlg)
  ON_EN_KILLFOCUS(IDC_EDIT_SETMACROTOOL_NAME, OnEnKillfocusToolName)
  ON_EN_KILLFOCUS(IDC_EDIT_SETMACROTOOL_BUTHEIGHT, OnEnKillfocusButHeight)
  ON_EN_KILLFOCUS(IDC_EDIT_SETMACROTOOL_LIST, OnEnKillfocusScriptList)
  ON_EN_KILLFOCUS(IDC_EDIT_SETMACROTOOL_BUTWIDTH, OnEnKillfocusButWidth)
  ON_BN_CLICKED(IDC_BUT_SETMACROTOOL_APPLY, OnButApply)
  ON_BN_CLICKED(IDC_CHECK_SHOWTOOLBARINDEXES, OnCheckShowToolbarIndexes)
END_MESSAGE_MAP()

BOOL CMacroToolbarSettingsDlg::OnInitDialog()
{
  CBaseDlg::OnInitDialog();
  CString name;
  CWnd *wnd = GetDlgItem(IDC_BUT_SETMACROTOOL_APPLY);

  m_bShowToolbarIndexes = mMacroProcessor->GetShowIndexesInToolbar();
  if (mToolbarID >= mMacroProcessor->GetNumToolbars()) {
    if (wnd)
      wnd->EnableWindow(false);
    mToolbarID = mMacroProcessor->GetNumToolbars();
    m_iButHeight = 0;
    m_iButWidth = 0;
    m_strName.Format("Scripts %d", mToolbarID + 1);
    name = m_strName;
    mMacroProcessor->ToolbarNameTaken(name, mToolbarID, m_strName);
    m_strListScripts = "1-10";
  } else {
    if (wnd) {
      wnd->EnableWindow(mToolbarID < (int)mWinApp->mMacroToolbar.size() &&
        mWinApp->mMacroToolbar[mToolbarID] != NULL);
    }
    UpdateMinButSizeText();
    m_iButHeight = mMacroProcessor->GetToolButHeight(mToolbarID);
    m_iButWidth = mMacroProcessor->GetToolButWidth(mToolbarID);
    m_strName = mMacroProcessor->GetToolName(mToolbarID);
    mMacroProcessor->ToolButtonListToString(mToolbarID, m_strListScripts);
  }
  UpdateData(false);
  SetDefID(45678);    // Disable OK from being default button for non-modal
  return TRUE;
}

void CMacroToolbarSettingsDlg::OnOK()
{
  UpdateData(true);
  if (UpdateSettings())
    return;
  CBaseDlg::OnOK();
}

// Inform managing module of closing, or store placement and NULL out pointer
// right here
void CMacroToolbarSettingsDlg::OnCancel()
{
  CBaseDlg::OnCancel();
}

BOOL CMacroToolbarSettingsDlg::PreTranslateMessage(MSG *pMsg)
{
  if (pMsg->message == WM_KEYDOWN && pMsg->wParam == VK_RETURN)
    SetFocus();
  return CDialog::PreTranslateMessage(pMsg);
}

// Update the text displaying the minimum button height and width
void CMacroToolbarSettingsDlg::UpdateMinButSizeText()
{
  CString str;
  CWnd *wnd;
  if (mToolbarID < (int)mWinApp->mMacroToolbar.size() &&
    mWinApp->mMacroToolbar[mToolbarID]) {
    str.Format("Minimum button height = %d, width = %d",
      mWinApp->mMacroToolbar[mToolbarID]->GetMinButHeight(),
      mWinApp->mMacroToolbar[mToolbarID]->GetMinButWidth());
    SetDlgItemText(IDC_STATIC_SETMACROTOOL_MINBUT, str);
  } else {
    wnd = GetDlgItem(IDC_STATIC_SETMACROTOOL_MINBUT);
    if (wnd)
      wnd->ShowWindow(SW_HIDE);
  }
}

//Apply dialog entries to toolbar, check that the list entered into edit box can be parsed
int CMacroToolbarSettingsDlg::UpdateSettings()
{
  CString str;
  int err = 0;
  IntVec scriptInds;

  if (mMacroProcessor->ToolbarNameTaken(m_strName, mToolbarID, str)) {
    str.Format("The toolbar name \"%s\" is already in use.", m_strName);
    AfxMessageBox(str, MB_EXCLAME);
    return -1;
  }

  err = mMacroProcessor->ParseScriptList(m_strListScripts, scriptInds, str);
  if (err) {
    AfxMessageBox(str, MB_EXCLAME);
    return err;
  }

  mMacroProcessor->UpdateToolbarLayout(mToolbarID, m_iButHeight, m_iButWidth, m_strName, 
    scriptInds);

  //If modifying an existing toolbar, apply the layout
  if (mToolbarID < (int)mWinApp->mMacroToolbar.size() && 
    mWinApp->mMacroToolbar[mToolbarID]) {
    mWinApp->mMacroToolbar[mToolbarID]->ApplyLayout();
    UpdateMinButSizeText();
  }

  return err;
}

// CMacroToolbarSettingsDlg message handlers

void CMacroToolbarSettingsDlg::OnEnKillfocusToolName()
{
  UpdateData(true);
  mWinApp->RestoreViewFocus();
}

void CMacroToolbarSettingsDlg::OnEnKillfocusButHeight()
{
  UpdateData(true);
  mWinApp->RestoreViewFocus();
}


void CMacroToolbarSettingsDlg::OnEnKillfocusScriptList()
{
  UpdateData(true);
  mWinApp->RestoreViewFocus();
}


void CMacroToolbarSettingsDlg::OnEnKillfocusButWidth()
{
  UpdateData(true);
  mWinApp->RestoreViewFocus();
}

void CMacroToolbarSettingsDlg::OnButApply()
{
  UpdateData(true);
  UpdateSettings();
  mWinApp->RestoreViewFocus();
}

void CMacroToolbarSettingsDlg::OnCheckShowToolbarIndexes()
{
  UpdateData(true);
  mMacroProcessor->SetShowIndexesInToolbar(m_bShowToolbarIndexes);
  mMacroProcessor->UpdateAllForNewScripts(false);
  UpdateMinButSizeText();
  mWinApp->RestoreViewFocus();
}
