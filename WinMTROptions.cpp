//*****************************************************************************
// FILE:            WinMTROptions.cpp
//
//
//*****************************************************************************

#include "WinMTRGlobal.h"
#include "WinMTRTheme.h"
#include "WinMTROptions.h"
#include "WinMTRLicense.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static char THIS_FILE[] = __FILE__;
#endif


//*****************************************************************************
// BEGIN_MESSAGE_MAP
//
// 
//*****************************************************************************
BEGIN_MESSAGE_MAP(WinMTROptions, CDialog)
	ON_WM_CTLCOLOR()
	ON_BN_CLICKED(ID_LICENSE, OnLicense)
END_MESSAGE_MAP()


//*****************************************************************************
// WinMTROptions::WinMTROptions
//
// 
//*****************************************************************************
WinMTROptions::WinMTROptions(CWnd* pParent) : CDialog(WinMTROptions::IDD, pParent)
{
}


//*****************************************************************************
// WinMTROptions::DoDataExchange
//
// 
//*****************************************************************************
void WinMTROptions::DoDataExchange(CDataExchange* pDX)
{
	CDialog::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_EDIT_SIZE, m_editSize);
	DDX_Control(pDX, IDC_EDIT_INTERVAL, m_editInterval);
	DDX_Control(pDX, IDC_EDIT_MAX_LRU, m_editMaxLRU);
	DDX_Control(pDX, IDC_CHECK_DNS, m_checkDNS);
	DDX_Control(pDX, IDC_CHECK_ASN, m_checkASN);
}


//*****************************************************************************
// WinMTROptions::OnInitDialog
//
// 
//*****************************************************************************
BOOL WinMTROptions::OnInitDialog() 
{
	CDialog::OnInitDialog();
	Theme::ApplyToDialog(this);
	
	char strtmp[20];
	
	sprintf(strtmp, "%.1f", interval);
	m_editInterval.SetWindowText(strtmp);
	
	sprintf(strtmp, "%d", pingsize);
	m_editSize.SetWindowText(strtmp);
	
	sprintf(strtmp, "%d", maxLRU);
	m_editMaxLRU.SetWindowText(strtmp);

	m_checkDNS.SetCheck(useDNS);
	m_checkASN.SetCheck(useASN);
	
	m_editInterval.SetFocus();
	return FALSE;
}


//*****************************************************************************
// WinMTROptions::OnOK
//
// 
//*****************************************************************************
void WinMTROptions::OnOK() 
{
	char tmpstr[20];
	CString msg;

	m_editInterval.GetWindowText(tmpstr, 20);
	double newInterval = atof(tmpstr);
	if(newInterval < MIN_INTERVAL || newInterval > MAX_INTERVAL) {
		msg.Format("Interval must be between %.1f and %.0f seconds.", MIN_INTERVAL, MAX_INTERVAL);
		AfxMessageBox(msg, MB_ICONWARNING);
		m_editInterval.SetFocus();
		return;
	}

	m_editSize.GetWindowText(tmpstr, 20);
	int newSize = atoi(tmpstr);
	if(newSize < MIN_PING_SIZE || newSize > MAX_PING_SIZE) {
		msg.Format("Ping size must be between %d and %d bytes.", MIN_PING_SIZE, MAX_PING_SIZE);
		AfxMessageBox(msg, MB_ICONWARNING);
		m_editSize.SetFocus();
		return;
	}

	m_editMaxLRU.GetWindowText(tmpstr, 20);
	int newMaxLRU = atoi(tmpstr);
	if(newMaxLRU < 1 || newMaxLRU > 1000) {
		AfxMessageBox("Max. hosts in history must be between 1 and 1000.", MB_ICONWARNING);
		m_editMaxLRU.SetFocus();
		return;
	}

	useDNS = m_checkDNS.GetCheck();
	useASN = m_checkASN.GetCheck();
	interval = newInterval;
	pingsize = newSize;
	maxLRU = newMaxLRU;

	CDialog::OnOK();
}

//*****************************************************************************
// WinMTROptions::OnLicense
//
// 
//*****************************************************************************
void WinMTROptions::OnLicense() 
{
	WinMTRLicense mtrlicense;
	mtrlicense.DoModal();
}

HBRUSH WinMTROptions::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	return Theme::CtlColor(pDC, pWnd, nCtlColor);
}
