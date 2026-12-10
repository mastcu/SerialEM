// CScriptToolSettingsDlg.cpp : implementation file
//

#include "StdAfx.h"
#include "ScriptToolSettingsDlg.h"
#include "ParameterIO.h"
#include "MacroProcessor.h"
#include "MacroToolbar.h"
#include "Shared\cfsemshare.h"

#if defined(_DEBUG) && defined(_CRTDBG_MAP_ALLOC)
#define new DEBUG_NEW
#endif


// CScriptToolSettingsDlg dialog

IMPLEMENT_DYNAMIC(CScriptToolSettingsDlg, CBaseDlg)

CScriptToolSettingsDlg::CScriptToolSettingsDlg(CWnd* pParent /*=nullptr*/, int toolID)
	: CBaseDlg(IDD_SCRIPTTOOLSETTINGS, pParent)
  , m_strName(_T(""))
  , m_iButHeight(0)
  , m_strListScripts(_T(""))
  , m_iButWidth(0)
{
  mMacroProcessor = mWinApp->mMacroProcessor;
  mToolbarID = toolID;
}

CScriptToolSettingsDlg::~CScriptToolSettingsDlg()
{
}

void CScriptToolSettingsDlg::DoDataExchange(CDataExchange* pDX)
{
  CBaseDlg::DoDataExchange(pDX);
  DDX_Text(pDX, IDC_EDIT_SETSCRIPTTOOL_NAME, m_strName);
  DDX_Text(pDX, IDC_EDIT_SETSCRIPTTOOL_BUTHEIGHT, m_iButHeight);
  DDX_MM_INT(pDX, IDC_EDIT_SETSCRIPTTOOL_BUTHEIGHT, m_iButHeight, 0, 1000,
    "Height of script toolbar buttons");
  DDX_Control(pDX, IDC_EDIT_SETSCRIPTTOOL_LIST, m_butListScripts);
  DDX_Text(pDX, IDC_EDIT_SETSCRIPTTOOL_LIST, m_strListScripts);
  DDX_Text(pDX, IDC_EDIT_SETSCRIPTTOOL_BUTWIDTH, m_iButWidth);
  DDX_MM_INT(pDX, IDC_EDIT_SETSCRIPTTOOL_BUTWIDTH, m_iButWidth, 0, 1000,
    "Width of script toolbar buttons");
}


BEGIN_MESSAGE_MAP(CScriptToolSettingsDlg, CBaseDlg)
  ON_EN_KILLFOCUS(IDC_EDIT_SETSCRIPTTOOL_NAME, OnEnKillfocusToolName)
  ON_EN_KILLFOCUS(IDC_EDIT_SETSCRIPTTOOL_BUTHEIGHT, OnEnKillfocusButHeight)
  ON_EN_KILLFOCUS(IDC_EDIT_SETSCRIPTTOOL_LIST, OnEnKillfocusScriptList)
  ON_EN_KILLFOCUS(IDC_EDIT_SETSCRIPTTOOL_BUTWIDTH, OnEnKillfocusButWidth)
  ON_BN_CLICKED(IDC_BUT_SETSCRIPTTOOL_APPLY, OnButApply)
END_MESSAGE_MAP()

BOOL CScriptToolSettingsDlg::OnInitDialog()
{
  CBaseDlg::OnInitDialog();

  CString name;
  CWnd *wnd = GetDlgItem(IDC_BUT_SETSCRIPTTOOL_APPLY);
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
    m_iButHeight = mMacroProcessor->GetToolButHeight(mToolbarID);
    m_iButWidth = mMacroProcessor->GetToolButWidth(mToolbarID);
    m_strName = mMacroProcessor->GetToolName(mToolbarID);
    mMacroProcessor->ToolButtonListToString(mToolbarID, m_strListScripts);
  }
  UpdateData(false);
  SetDefID(45678);    // Disable OK from being default button for non-modal
  return TRUE;
}

void CScriptToolSettingsDlg::OnOK()
{
  UpdateData(true);
  if (UpdateSettings())
    return;
  CBaseDlg::OnOK();
}

// Inform managing module of closing, or store placement and NULL out pointer
// right here
void CScriptToolSettingsDlg::OnCancel()
{
  //LEOTODO make placement?
  CBaseDlg::OnCancel();
}

BOOL CScriptToolSettingsDlg::PreTranslateMessage(MSG *pMsg)
{
  if (pMsg->message == WM_KEYDOWN && pMsg->wParam == VK_RETURN)
    SetFocus();
  return CDialog::PreTranslateMessage(pMsg);
}

//Apply dialog entries to toolbar, check that the list entered into edit box can be parsed
int CScriptToolSettingsDlg::UpdateSettings()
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
  mMacroProcessor->UpdateToolbarLayout(mToolbarID, m_iButHeight, m_iButWidth, m_strName, 
    scriptInds);

  //If modifying an existing toolbar, apply the layout
  if (mToolbarID < (int)mWinApp->mMacroToolbar.size() && 
    mWinApp->mMacroToolbar[mToolbarID]) {
    mWinApp->mMacroToolbar[mToolbarID]->ApplyLayout();

    // Update height and width in case a value below the minimum was entered and changed
    m_iButHeight = mMacroProcessor->GetToolButHeight(mToolbarID);
    m_iButWidth = mMacroProcessor->GetToolButWidth(mToolbarID);
    UpdateData(false);
  }

  if (err) {
    AfxMessageBox(str, MB_EXCLAME);
  }
  return err;
}

// CScriptToolSettingsDlg message handlers

void CScriptToolSettingsDlg::OnEnKillfocusToolName()
{
  UpdateData(true);
  mWinApp->RestoreViewFocus();
}

void CScriptToolSettingsDlg::OnEnKillfocusButHeight()
{
  UpdateData(true);
  mWinApp->RestoreViewFocus();
}


void CScriptToolSettingsDlg::OnEnKillfocusScriptList()
{
  UpdateData(true);
  mWinApp->RestoreViewFocus();
}


void CScriptToolSettingsDlg::OnEnKillfocusButWidth()
{
  UpdateData(true);
  mWinApp->RestoreViewFocus();
}

void CScriptToolSettingsDlg::OnButApply()
{
  UpdateData(true);
  UpdateSettings();
  mWinApp->RestoreViewFocus();
}
