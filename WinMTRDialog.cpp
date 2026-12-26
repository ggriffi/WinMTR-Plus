//*****************************************************************************
// FILE:            WinMTRDialog.cpp
//
//
//*****************************************************************************

#include "WinMTRGlobal.h"
#include "WinMTRDialog.h"
#include "WinMTROptions.h"
#include "WinMTRHopInfo.h"
#include "WinMTRNet.h"
#include <iostream>
#include <sstream>

#define TRACE_MSG(msg)										\
	{														\
	std::ostringstream dbg_msg(std::ostringstream::out);	\
	dbg_msg << msg << std::endl;							\
	OutputDebugString(dbg_msg.str().c_str());				\
	}

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static	 char THIS_FILE[] = __FILE__;
#endif

void PingThread(void *p);

//*****************************************************************************
// BEGIN_MESSAGE_MAP
//
// 
//*****************************************************************************
BEGIN_MESSAGE_MAP(WinMTRDialog, CDialog)
	ON_WM_PAINT()
	ON_WM_SIZE()
	ON_WM_SIZING()
	ON_WM_QUERYDRAGICON()
	ON_BN_CLICKED(ID_RESTART, OnRestart)
	ON_BN_CLICKED(ID_OPTIONS, OnOptions)
	ON_BN_CLICKED(ID_CTTC, OnCTTC)
	ON_BN_CLICKED(ID_CHTC, OnCHTC)
	ON_BN_CLICKED(ID_EXPT, OnEXPT)
	ON_BN_CLICKED(ID_EXPH, OnEXPH)
	ON_BN_CLICKED(ID_HOPINFO, OnHopInfo)
	ON_CBN_SELCHANGE(IDC_COMBO_MODE, &WinMTRDialog::OnCbnSelchangeComboMode)
	ON_NOTIFY(NM_DBLCLK, IDC_LIST_MTR, OnDblclkList)
	ON_NOTIFY(NM_CUSTOMDRAW, IDC_LIST_MTR, OnCustomDrawList)
	ON_NOTIFY(LVN_ITEMCHANGED, IDC_LIST_MTR, OnItemChangedList)
	ON_MESSAGE(WM_GRAPH_HOP_CLICKED, OnGraphHopClicked)
	ON_WM_CTLCOLOR()
	ON_CBN_SELCHANGE(IDC_COMBO_HOST, &WinMTRDialog::OnCbnSelchangeComboHost)
	ON_CBN_SELENDOK(IDC_COMBO_HOST, &WinMTRDialog::OnCbnSelendokComboHost)
	ON_CBN_CLOSEUP(IDC_COMBO_HOST, &WinMTRDialog::OnCbnCloseupComboHost)
	ON_WM_TIMER()
	ON_WM_CLOSE()
	ON_BN_CLICKED(IDCANCEL, &WinMTRDialog::OnBnClickedCancel)
END_MESSAGE_MAP()


//*****************************************************************************
// WinMTRDialog::WinMTRDialog
//
// 
//*****************************************************************************
WinMTRDialog::WinMTRDialog(CWnd* pParent) 
			: CDialog(WinMTRDialog::IDD, pParent),
			state(IDLE),
			transition(IDLE_TO_IDLE)
{
	m_hIcon = AfxGetApp()->LoadIcon(IDR_MAINFRAME);
	m_autostart = 0;
	useDNS = DEFAULT_DNS;
	useASN = DEFAULT_ASN;
	mode = DEFAULT_MODE;
	interval = DEFAULT_INTERVAL;
	pingsize = DEFAULT_PING_SIZE;
	maxLRU = DEFAULT_MAX_LRU;
	nrLRU = 0;

	hasIntervalFromCmdLine = false;
	hasPingsizeFromCmdLine = false;
	hasMaxLRUFromCmdLine = false;
	hasUseDNSFromCmdLine = false;
	hasUseASNFromCmdLine = false;
	hasModeFromCmdLine = false;

	traceRunning = 0;
	msz_defaulthostname[0] = '\0';
	wmtrnet = new WinMTRNet(this);
}

WinMTRDialog::~WinMTRDialog()
{
	delete wmtrnet;
}

//*****************************************************************************
// WinMTRDialog::DoDataExchange
//
// 
//*****************************************************************************
void WinMTRDialog::DoDataExchange(CDataExchange* pDX)
{
	CDialog::DoDataExchange(pDX);
	DDX_Control(pDX, ID_OPTIONS, m_buttonOptions);
	DDX_Control(pDX, IDCANCEL, m_buttonExit);
	DDX_Control(pDX, ID_RESTART, m_buttonStart);
	DDX_Control(pDX, IDC_COMBO_HOST, m_comboHost);
	DDX_Control(pDX, IDC_COMBO_MODE, m_comboMode);
	DDX_Control(pDX, ID_HOPINFO, m_buttonHopInfo);
	DDX_Control(pDX, IDC_LIST_MTR, m_listMTR);
	DDX_Control(pDX, IDC_STATICS, m_staticS);
	DDX_Control(pDX, IDC_STATICJ, m_staticJ);
	DDX_Control(pDX, ID_EXPH, m_buttonExpH);
	DDX_Control(pDX, ID_EXPT, m_buttonExpT);
	DDX_Control(pDX, ID_CTTC, m_buttonCTTC);
	DDX_Control(pDX, ID_CHTC, m_buttonCHTC);
}


//*****************************************************************************
// WinMTRDialog::OnInitDialog
//
// 
//*****************************************************************************
BOOL WinMTRDialog::OnInitDialog()
{
	CDialog::OnInitDialog();

	SetTimer(1, WINMTR_DIALOG_TIMER, NULL);
	SetWindowText(APP_NAME " v" APP_VERSION " (" APP_ARCH ") by " APP_AUTHOR);

	SetIcon(m_hIcon, TRUE);			
	SetIcon(m_hIcon, FALSE);
	
	if(!statusBar.Create( this ))
		AfxMessageBox("Error creating status bar");
	statusBar.GetStatusBarCtrl().SetMinHeight(23);
		
	UINT sbi[1];
	sbi[0] = IDS_STRING_SB_NAME;	
	statusBar.SetIndicators( sbi,1);
	statusBar.SetPaneInfo(0, statusBar.GetItemID(0),SBPS_STRETCH, NULL );

	// Dark theme: buttons, inputs, title bar
	Theme::ApplyToDialog(this);

	// Full-row select and double buffering (no flicker on refresh). Rows are
	// striped in OnCustomDrawList instead of grid lines, which can't be recolored.
	m_listMTR.SetExtendedStyle(m_listMTR.GetExtendedStyle() | LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
	m_listMTR.SetBkColor(Theme::Panel);
	m_listMTR.SetTextBkColor(Theme::Panel);
	m_listMTR.SetTextColor(Theme::Text);
	if(m_listMTR.GetHeaderCtrl())
		m_header.SubclassWindow(m_listMTR.GetHeaderCtrl()->GetSafeHwnd());

	for(int i = 0; i< MTR_NR_COLS; i++)
		m_listMTR.InsertColumn(i, MTR_COLS[i],
			(i == COL_HOST || i == COL_ASN || i == COL_NETWORK) ? LVCFMT_LEFT : LVCFMT_RIGHT, MTR_COL_LENGTH[i] , -1);

	for(int i = 0; i < MODE_COUNT; i++)
		m_comboMode.AddString(MODE_NAMES[i]);

	m_graphTime.Create(WinMTRGraph::TIMELINE, wmtrnet, this, IDC_GRAPH_TIME);
	m_graphRoute.Create(WinMTRGraph::ROUTE, wmtrnet, this, IDC_GRAPH_ROUTE);
   
	m_comboHost.SetFocus();

	// We need to resize the dialog to make room for control bars.
	// First, figure out how big the control bars are.
	CRect rcClientStart;
	CRect rcClientNow;
	GetClientRect(rcClientStart);
	RepositionBars(AFX_IDW_CONTROLBAR_FIRST, AFX_IDW_CONTROLBAR_LAST,
				   0, reposQuery, rcClientNow);

	// Now move all the controls so they are in the same relative
	// position within the remaining client area as they would be
	// with no control bars.
	CPoint ptOffset(rcClientNow.left - rcClientStart.left,
					rcClientNow.top - rcClientStart.top);

	CRect  rcChild;
	CWnd* pwndChild = GetWindow(GW_CHILD);
	while (pwndChild)
	{
		pwndChild->GetWindowRect(rcChild);
		ScreenToClient(rcChild);
		rcChild.OffsetRect(ptOffset);
		pwndChild->MoveWindow(rcChild, FALSE);
		pwndChild = pwndChild->GetNextWindow();
	}

	// Adjust the dialog window dimensions
	CRect rcWindow;
	GetWindowRect(rcWindow);
	rcWindow.right += rcClientStart.Width() - rcClientNow.Width();
	rcWindow.bottom += rcClientStart.Height() - rcClientNow.Height();
	MoveWindow(rcWindow, FALSE);

	// And position the control bars
	RepositionBars(AFX_IDW_CONTROLBAR_FIRST, AFX_IDW_CONTROLBAR_LAST, 0);
	LayoutControls();

	InitRegistry();
	m_comboMode.SetCurSel(mode);

	if (m_autostart) {
		m_comboHost.SetWindowText(msz_defaulthostname);
		OnRestart();
	}

	return FALSE;
}

//*****************************************************************************
// WinMTRDialog::InitRegistry
//
// 
//*****************************************************************************
HKEY WinMTRDialog::OpenAppKey(const char *subkey)
{
	// Settings stay under Software\WinMTR so existing history and options carry over.
	char path[128];
	_snprintf(path, sizeof(path) - 1, "Software\\WinMTR%s%s", subkey && *subkey ? "\\" : "", subkey ? subkey : "");
	path[sizeof(path) - 1] = '\0';

	HKEY hKey = NULL;
	DWORD disposition;
	if(RegCreateKeyEx(HKEY_CURRENT_USER, path, 0, NULL, REG_OPTION_NON_VOLATILE,
					  KEY_READ | KEY_WRITE, NULL, &hKey, &disposition) != ERROR_SUCCESS)
		return NULL;
	return hKey;
}

static bool RegReadDword(HKEY hKey, const char *name, DWORD &out)
{
	DWORD type = 0, value = 0, size = sizeof(DWORD);
	if(RegQueryValueEx(hKey, name, 0, &type, (LPBYTE)&value, &size) != ERROR_SUCCESS || type != REG_DWORD)
		return false;
	out = value;
	return true;
}

static void RegWriteDword(HKEY hKey, const char *name, DWORD value)
{
	RegSetValueEx(hKey, name, 0, REG_DWORD, (const BYTE *)&value, sizeof(DWORD));
}

static void RegWriteString(HKEY hKey, const char *name, const char *value)
{
	RegSetValueEx(hKey, name, 0, REG_SZ, (const BYTE *)value, (DWORD)strlen(value) + 1);
}

BOOL WinMTRDialog::InitRegistry()
{
	DWORD tmp_dword;

	HKEY hKey = OpenAppKey("");
	if(!hKey)
		return FALSE;
	RegWriteString(hKey, "Version", WINMTR_VERSION);
	RegWriteString(hKey, "License", WINMTR_LICENSE);
	RegWriteString(hKey, "HomePage", WINMTR_HOMEPAGE);
	RegCloseKey(hKey);

	hKey = OpenAppKey("Config");
	if(!hKey)
		return FALSE;

	if(!RegReadDword(hKey, "PingSize", tmp_dword))
		RegWriteDword(hKey, "PingSize", pingsize);
	else if(!hasPingsizeFromCmdLine)
		pingsize = (int)tmp_dword;

	if(!RegReadDword(hKey, "MaxLRU", tmp_dword))
		RegWriteDword(hKey, "MaxLRU", maxLRU);
	else if(!hasMaxLRUFromCmdLine)
		maxLRU = (int)tmp_dword;

	if(!RegReadDword(hKey, "UseDNS", tmp_dword))
		RegWriteDword(hKey, "UseDNS", useDNS ? 1 : 0);
	else if(!hasUseDNSFromCmdLine)
		useDNS = (BOOL)tmp_dword;

	if(!RegReadDword(hKey, "UseASN", tmp_dword))
		RegWriteDword(hKey, "UseASN", useASN ? 1 : 0);
	else if(!hasUseASNFromCmdLine)
		useASN = (BOOL)tmp_dword;

	if(!RegReadDword(hKey, "Mode", tmp_dword))
		RegWriteDword(hKey, "Mode", mode);
	else if(!hasModeFromCmdLine)
		mode = (int)tmp_dword;

	if(!RegReadDword(hKey, "Interval", tmp_dword))
		RegWriteDword(hKey, "Interval", (DWORD)(interval * 1000));
	else if(!hasIntervalFromCmdLine)
		interval = (double)tmp_dword / 1000.0;

	RegCloseKey(hKey);

	// Guard against bad values from the registry or command line.
	if(pingsize < MIN_PING_SIZE) pingsize = MIN_PING_SIZE;
	if(pingsize > MAX_PING_SIZE) pingsize = MAX_PING_SIZE;
	if(interval < MIN_INTERVAL) interval = MIN_INTERVAL;
	if(interval > MAX_INTERVAL) interval = MAX_INTERVAL;
	if(maxLRU < 1) maxLRU = 1;
	if(mode < 0 || mode >= MODE_COUNT) mode = DEFAULT_MODE;

	hKey = OpenAppKey("LRU");
	if(!hKey)
		return FALSE;

	if(!RegReadDword(hKey, "NrLRU", tmp_dword)) {
		RegWriteDword(hKey, "NrLRU", nrLRU);
	} else {
		char key_name[20];
		char str_host[256];
		nrLRU = (int)tmp_dword;
		for(int i = 0; i < maxLRU; i++) {
			sprintf(key_name, "Host%d", i + 1);
			DWORD type = 0, value_size = sizeof(str_host) - 1;
			if(RegQueryValueEx(hKey, key_name, 0, &type, (LPBYTE)str_host, &value_size) == ERROR_SUCCESS && type == REG_SZ) {
				str_host[value_size < sizeof(str_host) ? value_size : sizeof(str_host) - 1] = '\0';
				if(str_host[0])
					m_comboHost.AddString(str_host);
			}
		}
	}
	m_comboHost.AddString(CString((LPCSTR)IDS_STRING_CLEAR_HISTORY));
	RegCloseKey(hKey);
	return TRUE;
}


//*****************************************************************************
// WinMTRDialog::OnSizing
//
// 
//*****************************************************************************
void WinMTRDialog::OnSizing(UINT fwSide, LPRECT pRect) 
{
	CDialog::OnSizing(fwSide, pRect);

	int iWidth = (pRect->right)-(pRect->left);
	int iHeight = (pRect->bottom)-(pRect->top);

	if (iWidth < 820)
		pRect->right = pRect->left + 820;
	if (iHeight < 480)
		pRect->bottom = pRect->top + 480;
}


//*****************************************************************************
// WinMTRDialog::OnSize
//
// 
//*****************************************************************************
void WinMTRDialog::OnSize(UINT nType, int cx, int cy)
{
	CDialog::OnSize(nType, cx, cy);
	LayoutControls();
}


//*****************************************************************************
// WinMTRDialog::LayoutControls
//
// Right-aligns the button groups and splits the area below them between
// the hop list (top) and the two graphs (bottom).
//*****************************************************************************
void WinMTRDialog::LayoutControls()
{
	if(!::IsWindow(m_listMTR.m_hWnd))
		return;

	CRect r, lb;
	GetClientRect(&r);
	m_listMTR.GetWindowRect(&lb);
	ScreenToClient(&lb);

	const int M = lb.left;			// outer margin, taken from the dialog template
	const int gap = 8;
	const int right = r.Width() - M;

	// Right-align a button so its right edge lands at x; returns its new left edge.
	auto placeRight = [&](CWnd &w, int x) -> int {
		if(!::IsWindow(w.m_hWnd)) return x;
		CRect b;
		w.GetWindowRect(&b);
		ScreenToClient(&b);
		w.SetWindowPos(NULL, x - b.Width(), b.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
		return x - b.Width();
	};
	int x = placeRight(m_buttonExit, right);
	placeRight(m_buttonOptions, x - gap);
	x = placeRight(m_buttonExpH, right);
	placeRight(m_buttonExpT, x - gap);

	int sbH = 0;
	if(::IsWindow(statusBar.m_hWnd)) {
		CRect sb;
		statusBar.GetWindowRect(&sb);
		sbH = sb.Height();
	}

	int avail = r.Height() - lb.top - sbH - gap;
	int graphH = max(150, avail * 48 / 100);
	int listH = avail - graphH - gap;
	if(listH < 90) {
		listH = 90;
		graphH = max(60, avail - listH - gap);
	}

	m_listMTR.SetWindowPos(NULL, M, lb.top, right - M, listH, SWP_NOZORDER);

	// The Network column takes whatever width the other columns leave over.
	if(m_listMTR.GetHeaderCtrl() && m_listMTR.GetHeaderCtrl()->GetItemCount() == MTR_NR_COLS) {
		CRect lc;
		m_listMTR.GetClientRect(&lc);
		int used = 0;
		for(int i = 0; i < MTR_NR_COLS; i++)
			if(i != COL_NETWORK) used += m_listMTR.GetColumnWidth(i);
		int w = lc.Width() - used - GetSystemMetrics(SM_CXVSCROLL);
		m_listMTR.SetColumnWidth(COL_NETWORK, max(MTR_COL_LENGTH[COL_NETWORK], w));
	}

	if(::IsWindow(m_graphTime.m_hWnd) && ::IsWindow(m_graphRoute.m_hWnd)) {
		int y = lb.top + listH + gap;
		int wTime = (right - M - gap) * 58 / 100;
		m_graphTime.SetWindowPos(NULL, M, y, wTime, graphH, SWP_NOZORDER);
		m_graphRoute.SetWindowPos(NULL, M + wTime + gap, y, right - (M + wTime + gap), graphH, SWP_NOZORDER);
	}

	RepositionBars(AFX_IDW_CONTROLBAR_FIRST, AFX_IDW_CONTROLBAR_LAST, 0);
	Invalidate(FALSE);
}


//*****************************************************************************
// WinMTRDialog::OnCtlColor
//*****************************************************************************
HBRUSH WinMTRDialog::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	return Theme::CtlColor(pDC, pWnd, nCtlColor);
}


//*****************************************************************************
// Hop selection: list click, route-graph click, or -1 to follow the destination
//*****************************************************************************
void WinMTRDialog::SelectHop(int hop)
{
	m_graphTime.SetHop(hop);
	m_graphRoute.SetHop(hop);
}

int WinMTRDialog::SelectedHop()
{
	POSITION pos = m_listMTR.GetFirstSelectedItemPosition();
	return pos ? m_listMTR.GetNextSelectedItem(pos) : -1;
}

void WinMTRDialog::OpenHopDetails(int hop)
{
	int count = m_listMTR.GetItemCount();
	if(count == 0) {
		statusBar.SetPaneText(0, "Run a trace first, then pick a hop.");
		return;
	}
	if(hop < 0 || hop >= count)
		hop = count - 1;	// nothing selected: the destination
	WinMTRHopInfo dlg(wmtrnet, hop, count, this);
	dlg.DoModal();
}

void WinMTRDialog::OnHopInfo()
{
	OpenHopDetails(SelectedHop());
}

void WinMTRDialog::OnItemChangedList(NMHDR* pNMHDR, LRESULT* pResult)
{
	NMLISTVIEW *lv = (NMLISTVIEW *)pNMHDR;
	*pResult = 0;
	if((lv->uChanged & LVIF_STATE) && (lv->uNewState & LVIS_SELECTED) && !(lv->uOldState & LVIS_SELECTED))
		SelectHop(lv->iItem);
}

LRESULT WinMTRDialog::OnGraphHopClicked(WPARAM wParam, LPARAM lParam)
{
	int hop = (int)wParam;
	if(hop >= 0 && hop < m_listMTR.GetItemCount()) {
		m_listMTR.SetItemState(hop, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
		m_listMTR.EnsureVisible(hop, FALSE);
	}
	SelectHop(hop);
	return 0;
}


//*****************************************************************************
// WinMTRDialog::OnPaint
//
// 
//*****************************************************************************
void WinMTRDialog::OnPaint() 
{
	if (IsIconic())
	{
		CPaintDC dc(this);

		SendMessage(WM_ICONERASEBKGND, (WPARAM) dc.GetSafeHdc(), 0);

		int cxIcon = GetSystemMetrics(SM_CXICON);
		int cyIcon = GetSystemMetrics(SM_CYICON);
		CRect rect;
		GetClientRect(&rect);
		int x = (rect.Width() - cxIcon + 1) / 2;
		int y = (rect.Height() - cyIcon + 1) / 2;

		dc.DrawIcon(x, y, m_hIcon);
	}
	else
	{
		CDialog::OnPaint();
	}
}


//*****************************************************************************
// WinMTRDialog::OnQueryDragIcon
//
// 
//*****************************************************************************
HCURSOR WinMTRDialog::OnQueryDragIcon()
{
	return (HCURSOR) m_hIcon;
}


//*****************************************************************************
// WinMTRDialog::OnDblclkList
//
//*****************************************************************************
void WinMTRDialog::OnDblclkList(NMHDR* pNMHDR, LRESULT* pResult)
{
	*pResult = 0;
	NMITEMACTIVATE *ia = (NMITEMACTIVATE *)pNMHDR;
	if(ia->iItem >= 0)
		OpenHopDetails(ia->iItem);
}


//*****************************************************************************
// WinMTRDialog::OnCustomDrawList
//
// Colors rows by health: red = 20%+ loss, orange = some loss,
// gray = no reply from that hop.
//*****************************************************************************
void WinMTRDialog::OnCustomDrawList(NMHDR* pNMHDR, LRESULT* pResult)
{
	NMLVCUSTOMDRAW *cd = (NMLVCUSTOMDRAW *)pNMHDR;
	*pResult = CDRF_DODEFAULT;

	switch(cd->nmcd.dwDrawStage) {
		case CDDS_PREPAINT:
			*pResult = CDRF_NOTIFYITEMDRAW;
		break;
		case CDDS_ITEMPREPAINT: {
			int i = (int)cd->nmcd.dwItemSpec;
			cd->clrText = Theme::Text;
			cd->clrTextBk = (i % 2) ? Theme::PanelAlt : Theme::Panel;
			if(m_listMTR.GetItemState(i, LVIS_SELECTED) & LVIS_SELECTED) {
				// draw the selection ourselves, or the stripe color would hide it
				cd->clrTextBk = Theme::AccentFill;
				cd->nmcd.uItemState &= ~CDIS_SELECTED;
			}
			if(i < 0 || i >= MAX_HOPS || wmtrnet->GetXmit(i) == 0)
				break;
			if(wmtrnet->GetAddr(i) == 0)
				cd->clrText = Theme::TextDim;
			else {
				double loss = wmtrnet->GetPercentF(i);
				if(loss >= 20.0)
					cd->clrText = Theme::Bad;
				else if(loss > 0.0)
					cd->clrText = Theme::Warn;
			}
		}
		break;
	}
}


//*****************************************************************************
// WinMTRDialog::SetHostName
//
//*****************************************************************************
void WinMTRDialog::SetHostName(const char *host)
{
	m_autostart = 1;
	strncpy(msz_defaulthostname, host, sizeof(msz_defaulthostname) - 1);
	msz_defaulthostname[sizeof(msz_defaulthostname) - 1] = '\0';
}


//*****************************************************************************
// WinMTRDialog::SetPingSize
//
//*****************************************************************************
void WinMTRDialog::SetPingSize(int ps)
{
	pingsize = ps;
}

//*****************************************************************************
// WinMTRDialog::SetMaxLRU
//
//*****************************************************************************
void WinMTRDialog::SetMaxLRU(int mlru)
{
	maxLRU = mlru;
}


//*****************************************************************************
// WinMTRDialog::SetInterval
//
//*****************************************************************************
void WinMTRDialog::SetInterval(float i)
{
	interval = i;
}

//*****************************************************************************
// WinMTRDialog::SetUseDNS
//
//*****************************************************************************
void WinMTRDialog::SetUseDNS(BOOL udns)
{
	useDNS = udns;
}

void WinMTRDialog::SetUseASN(BOOL uasn)
{
	useASN = uasn;
}

void WinMTRDialog::SetMode(int m)
{
	if(m >= 0 && m < MODE_COUNT)
		mode = m;
}

void WinMTRDialog::OnCbnSelchangeComboMode()
{
	int sel = m_comboMode.GetCurSel();
	if(sel < 0 || sel >= MODE_COUNT)
		return;
	mode = sel;
	HKEY hKey = OpenAppKey("Config");
	if(hKey) {
		RegWriteDword(hKey, "Mode", mode);
		RegCloseKey(hKey);
	}
}


//*****************************************************************************
// WinMTRDialog::OnRestart
//
//
//*****************************************************************************
void WinMTRDialog::OnRestart()
{
	// If clear history is selected, just clear the registry and listbox and return
	if(m_comboHost.GetCurSel() == m_comboHost.GetCount() - 1) {
		ClearHistory();
		return;
	}

	if(state != IDLE) {
		Transit(STOPPING);
		return;
	}

	CString sHost;
	m_comboHost.GetWindowText(sHost);
	sHost.Trim();	// was TrimLeft() twice, so trailing spaces broke lookups

	if(sHost.IsEmpty()) {
		AfxMessageBox("No host specified!");
		m_comboHost.SetFocus();
		return;
	}
	m_comboHost.SetWindowText(sHost);
	m_listMTR.DeleteAllItems();
	SelectHop(-1);

	if(!InitMTRNet())
		return;

	if(m_comboHost.FindStringExact(-1, sHost) == CB_ERR) {
		m_comboHost.InsertString(m_comboHost.GetCount() - 1, sHost);

		HKEY hKey = OpenAppKey("LRU");
		if(hKey) {
			char key_name[20];
			if(nrLRU >= maxLRU)
				nrLRU = 0;
			nrLRU++;
			sprintf(key_name, "Host%d", nrLRU);
			RegSetValueEx(hKey, key_name, 0, REG_SZ, (const BYTE *)(LPCTSTR)sHost, sHost.GetLength() + 1);
			DWORD tmp_dword = nrLRU;
			RegSetValueEx(hKey, "NrLRU", 0, REG_DWORD, (const BYTE *)&tmp_dword, sizeof(DWORD));
			RegCloseKey(hKey);
		}
	}

	m_traceTarget = sHost;
	m_traceStart = CTime::GetCurrentTime();
	Transit(TRACING);
}


//*****************************************************************************
// WinMTRDialog::OnOptions
//
//
//*****************************************************************************
void WinMTRDialog::OnOptions()
{
	WinMTROptions optDlg;

	optDlg.SetPingSize(pingsize);
	optDlg.SetInterval(interval);
	optDlg.SetMaxLRU(maxLRU);
	optDlg.SetUseDNS(useDNS);
	optDlg.SetUseASN(useASN);

	if(IDOK != optDlg.DoModal())
		return;

	pingsize = optDlg.GetPingSize();
	interval = optDlg.GetInterval();
	maxLRU = optDlg.GetMaxLRU();
	useDNS = optDlg.GetUseDNS();
	useASN = optDlg.GetUseASN();

	HKEY hKey = OpenAppKey("Config");
	if(hKey) {
		RegWriteDword(hKey, "PingSize", pingsize);
		RegWriteDword(hKey, "MaxLRU", maxLRU);
		RegWriteDword(hKey, "UseDNS", useDNS ? 1 : 0);
		RegWriteDword(hKey, "UseASN", useASN ? 1 : 0);
		RegWriteDword(hKey, "Interval", (DWORD)(interval * 1000));
		RegCloseKey(hKey);
	}

	if(maxLRU < nrLRU) {
		hKey = OpenAppKey("LRU");
		if(hKey) {
			char key_name[20];
			// keep Host1..HostmaxLRU (the old loop also deleted HostmaxLRU)
			for(int i = maxLRU + 1; i <= nrLRU; i++) {
				sprintf(key_name, "Host%d", i);
				RegDeleteValue(hKey, key_name);
			}
			nrLRU = maxLRU;
			RegWriteDword(hKey, "NrLRU", nrLRU);
			RegCloseKey(hKey);
		}
	}
}


//*****************************************************************************
// Report helpers
//
//*****************************************************************************
static CString HtmlEscape(const char *s)
{
	CString out;
	for(; *s; s++) {
		switch(*s) {
			case '&': out += "&amp;"; break;
			case '<': out += "&lt;"; break;
			case '>': out += "&gt;"; break;
			case '"': out += "&quot;"; break;
			default: out += *s;
		}
	}
	return out;
}

static CString CsvQuote(const char *s)
{
	CString v(s);
	v.Replace("\"", "\"\"");
	return "\"" + v + "\"";
}

static void FormatIP(int addr, char *buf, size_t len)
{
	if(addr == 0) {
		buf[0] = '\0';
		return;
	}
	_snprintf(buf, len - 1, "%d.%d.%d.%d", (addr >> 24) & 0xff, (addr >> 16) & 0xff, (addr >> 8) & 0xff, addr & 0xff);
	buf[len - 1] = '\0';
}

static CString AsnColumn(const AsnInfo &a)
{
	if(a.state == AsnInfo::DONE)	return Asn::Label(a);
	if(a.state == AsnInfo::SPECIAL)	return "-";
	if(a.state == AsnInfo::PENDING)	return "...";
	return "";
}

static CString NetworkColumn(const AsnInfo &a)
{
	if(a.state == AsnInfo::DONE || a.state == AsnInfo::SPECIAL) {
		CString n(a.asname);
		if(a.state == AsnInfo::DONE && a.cc[0])
			n += CString(" [") + a.cc + "]";
		return n;
	}
	return "";
}

//*****************************************************************************
// WinMTRDialog::BuildAsPath
//
// Distinct origin ASes along the route, in order.
//*****************************************************************************
CString WinMTRDialog::BuildAsPath()
{
	CString path, last;
	int nh = wmtrnet->GetMax();
	for(int i = 0; i < nh; i++) {
		AsnInfo a;
		wmtrnet->GetAsn(i, a);
		CString label = Asn::Label(a);
		if(label.IsEmpty() || label == last)
			continue;
		if(!path.IsEmpty()) path += " > ";
		path += label;
		last = label;
	}
	return path;
}

//*****************************************************************************
// WinMTRDialog::BuildReport
//
// One place that formats results for clipboard and file export. Replaces
// four copies that strcat'ed into a fixed 25 KB stack buffer.
//*****************************************************************************
CString WinMTRDialog::BuildReport(REPORT_FORMAT fmt)
{
	CString out, line;
	char name[256], ip[32];
	int nh = wmtrnet->GetMax();

	CTime when = m_traceStart.GetTime() != 0 ? m_traceStart : CTime::GetCurrentTime();
	CString whenStr = when.Format("%Y-%m-%d %H:%M:%S");
	CString target = m_traceTarget.IsEmpty() ? CString("(none)") : m_traceTarget;
	int m = wmtrnet->mode;
	const char *modeName = (m >= 0 && m < MODE_COUNT) ? MODE_NAMES[m] : "MTR";
	CString asPath = BuildAsPath();

	if(fmt == REPORT_TEXT) {
		CString header;
		header.Format("%3s  %-40s %-9s %-24s %7s %5s %5s %5s %7s %5s %5s %6s %6s",
					"Nr", "Host", "ASN", "Network", "Loss%", "Sent", "Recv", "Best", "Avg", "Worst", "Last", "StDev", "Jitter");
		CString sep('-', header.GetLength());

		out.Format("%s %s report\r\nTarget:  %s\r\nMode:    %s\r\nStarted: %s\r\n", APP_NAME, APP_VERSION,
				   (LPCTSTR)target, modeName, (LPCTSTR)whenStr);
		if(!asPath.IsEmpty())
			out += "AS path: " + asPath + "\r\n";
		out += "\r\n" + header + "\r\n" + sep + "\r\n";

		for(int i = 0; i < nh; i++) {
			AsnInfo asn;
			wmtrnet->GetAsn(i, asn);
			wmtrnet->GetName(i, name);
			if(name[0] == '\0') strcpy(name, "No response from host");
			line.Format("%3d  %-40.40s %-9.9s %-24.24s %6.1f%% %5d %5d %5d %7.1f %5d %5d %6.1f %6.1f\r\n",
						i + 1, name, (LPCTSTR)AsnColumn(asn), (LPCTSTR)NetworkColumn(asn),
						wmtrnet->GetPercentF(i), wmtrnet->GetXmit(i), wmtrnet->GetReturned(i),
						wmtrnet->GetBest(i), wmtrnet->GetAvgF(i), wmtrnet->GetWorst(i), wmtrnet->GetLast(i),
						wmtrnet->GetStDev(i), wmtrnet->GetJitter(i));
			out += line;
		}
		out += sep + "\r\n";
		out += WINMTR_COPYRIGHT "\r\n";
	}
	else if(fmt == REPORT_CSV) {
		out = "Hop,Host,IP,ASN,Network,Prefix,Country,Loss%,Sent,Recv,Best,Avg,Worst,Last,StDev,Jitter,Target,Mode,Started\r\n";
		for(int i = 0; i < nh; i++) {
			AsnInfo asn;
			wmtrnet->GetAsn(i, asn);
			wmtrnet->GetName(i, name);
			FormatIP(wmtrnet->GetAddr(i), ip, sizeof(ip));
			bool done = asn.state == AsnInfo::DONE;
			line.Format("%d,%s,%s,%s,%s,%s,%s,%.1f,%d,%d,%d,%.1f,%d,%d,%.1f,%.1f,%s,%s,%s\r\n",
						i + 1, (LPCTSTR)CsvQuote(name), ip, (LPCTSTR)Asn::Label(asn),
						(LPCTSTR)CsvQuote(asn.state == AsnInfo::DONE || asn.state == AsnInfo::SPECIAL ? asn.asname : ""),
						done ? asn.prefix : "", done ? asn.cc : "",
						wmtrnet->GetPercentF(i), wmtrnet->GetXmit(i), wmtrnet->GetReturned(i),
						wmtrnet->GetBest(i), wmtrnet->GetAvgF(i), wmtrnet->GetWorst(i), wmtrnet->GetLast(i),
						wmtrnet->GetStDev(i), wmtrnet->GetJitter(i), (LPCTSTR)CsvQuote(target), modeName, (LPCTSTR)whenStr);
			out += line;
		}
	}
	else { // REPORT_HTML
		out.Format("<!DOCTYPE html>\r\n<html><head><meta charset=\"windows-1252\"><title>%s report - %s</title>\r\n"
				"<style>body{font-family:Segoe UI,Arial,sans-serif;margin:24px;color:#222}"
				"table{border-collapse:collapse}th,td{border:1px solid #ccc;padding:4px 10px}"
				"th{background:#f2f2f2}td.n{text-align:right;font-variant-numeric:tabular-nums}"
				"tr.warn td{color:#c06e00}tr.bad td{color:#c80000}tr.none td{color:#888}"
				"p.meta{color:#555}</style></head><body>\r\n",
				APP_NAME, (LPCTSTR)HtmlEscape(target));
		line.Format("<h2>%s report</h2>\r\n<p class=\"meta\">Target: <b>%s</b><br>Mode: %s<br>Started: %s",
				APP_NAME, (LPCTSTR)HtmlEscape(target), modeName, (LPCTSTR)whenStr);
		out += line;
		if(!asPath.IsEmpty())
			out += "<br>AS path: " + HtmlEscape(asPath);
		out += "</p>\r\n";
		out += "<table>\r\n<tr><th>Nr</th><th>Host</th><th>IP</th><th>ASN</th><th>Network</th><th>Loss %</th><th>Sent</th><th>Recv</th>"
			   "<th>Best</th><th>Avg</th><th>Worst</th><th>Last</th><th>StDev</th><th>Jitter</th></tr>\r\n";

		for(int i = 0; i < nh; i++) {
			AsnInfo asn;
			wmtrnet->GetAsn(i, asn);
			wmtrnet->GetName(i, name);
			FormatIP(wmtrnet->GetAddr(i), ip, sizeof(ip));
			double loss = wmtrnet->GetPercentF(i);
			const char *cls = ip[0] == '\0' ? "none" : (loss >= 20.0 ? "bad" : (loss > 0.0 ? "warn" : ""));
			if(name[0] == '\0') strcpy(name, "No response from host");
			line.Format("<tr class=\"%s\"><td class=\"n\">%d</td><td>%s</td><td>%s</td><td>%s</td><td>%s</td><td class=\"n\">%.1f</td>"
						"<td class=\"n\">%d</td><td class=\"n\">%d</td><td class=\"n\">%d</td><td class=\"n\">%.1f</td>"
						"<td class=\"n\">%d</td><td class=\"n\">%d</td><td class=\"n\">%.1f</td><td class=\"n\">%.1f</td></tr>\r\n",
						cls, i + 1, (LPCTSTR)HtmlEscape(name), ip,
						(LPCTSTR)HtmlEscape(AsnColumn(asn)), (LPCTSTR)HtmlEscape(NetworkColumn(asn)),
						loss, wmtrnet->GetXmit(i), wmtrnet->GetReturned(i),
						wmtrnet->GetBest(i), wmtrnet->GetAvgF(i), wmtrnet->GetWorst(i), wmtrnet->GetLast(i),
						wmtrnet->GetStDev(i), wmtrnet->GetJitter(i));
			out += line;
		}
		out += "</table>\r\n<p class=\"meta\">" + HtmlEscape(WINMTR_COPYRIGHT) + "</p>\r\n</body></html>\r\n";
	}
	return out;
}


//*****************************************************************************
// WinMTRDialog::CopyToClipboard
//
//*****************************************************************************
BOOL WinMTRDialog::CopyToClipboard(const CString &text)
{
	if(!OpenClipboard()) {
		AfxMessageBox("Could not open the clipboard.");
		return FALSE;
	}
	EmptyClipboard();

	HGLOBAL clipbuffer = GlobalAlloc(GMEM_MOVEABLE, text.GetLength() + 1);
	if(clipbuffer) {
		char *buffer = (char *)GlobalLock(clipbuffer);
		memcpy(buffer, (LPCSTR)text, text.GetLength() + 1);
		GlobalUnlock(clipbuffer);
		if(!SetClipboardData(CF_TEXT, clipbuffer))
			GlobalFree(clipbuffer);
	}
	CloseClipboard();
	statusBar.SetPaneText(0, "Copied to clipboard.");
	return clipbuffer != NULL;
}


//*****************************************************************************
// WinMTRDialog::SaveToFile
//
//*****************************************************************************
BOOL WinMTRDialog::SaveToFile(const CString &path, const CString &text)
{
	// Binary mode: the report already uses \r\n ("wt" turned it into \r\r\n).
	FILE *fp = fopen(path, "wb");
	if(fp == NULL) {
		AfxMessageBox("Could not write the file:\n" + path, MB_ICONERROR);
		return FALSE;
	}
	fwrite((LPCSTR)text, 1, text.GetLength(), fp);
	fclose(fp);
	statusBar.SetPaneText(0, "Saved " + path);
	return TRUE;
}

static CString DefaultReportName(const CString &target, const CTime &start, const char *ext)
{
	CString t = target.IsEmpty() ? CString("trace") : target;
	const char *bad = "\\/:*?\"<>| ";
	for(int i = 0; i < t.GetLength(); i++)
		if(strchr(bad, t[i])) t.SetAt(i, '_');
	CTime when = start.GetTime() != 0 ? start : CTime::GetCurrentTime();
	return "winmtr-" + t + when.Format("-%Y%m%d-%H%M%S.") + ext;
}


//*****************************************************************************
// WinMTRDialog::OnCTTC  -  copy text report
//*****************************************************************************
void WinMTRDialog::OnCTTC()
{
	CopyToClipboard(BuildReport(REPORT_TEXT));
}


//*****************************************************************************
// WinMTRDialog::OnCHTC  -  copy HTML report
//*****************************************************************************
void WinMTRDialog::OnCHTC()
{
	CopyToClipboard(BuildReport(REPORT_HTML));
}


//*****************************************************************************
// WinMTRDialog::OnEXPT  -  export as text or CSV
//*****************************************************************************
void WinMTRDialog::OnEXPT()
{
	TCHAR BASED_CODE szFilter[] = _T("Text Files (*.txt)|*.txt|CSV Files (*.csv)|*.csv|All Files (*.*)|*.*||");

	CFileDialog dlg(FALSE, _T("txt"), DefaultReportName(m_traceTarget, m_traceStart, "txt"),
					OFN_HIDEREADONLY | OFN_EXPLORER | OFN_OVERWRITEPROMPT, szFilter, this);
	if(dlg.DoModal() != IDOK)
		return;

	CString ext = dlg.GetFileExt();
	bool csv = ext.CompareNoCase("csv") == 0 || (ext.IsEmpty() && dlg.m_ofn.nFilterIndex == 2);
	SaveToFile(dlg.GetPathName(), BuildReport(csv ? REPORT_CSV : REPORT_TEXT));
}


//*****************************************************************************
// WinMTRDialog::OnEXPH  -  export as HTML
//*****************************************************************************
void WinMTRDialog::OnEXPH()
{
	TCHAR BASED_CODE szFilter[] = _T("HTML Files (*.htm, *.html)|*.htm;*.html|All Files (*.*)|*.*||");

	CFileDialog dlg(FALSE, _T("html"), DefaultReportName(m_traceTarget, m_traceStart, "html"),
					OFN_HIDEREADONLY | OFN_EXPLORER | OFN_OVERWRITEPROMPT, szFilter, this);
	if(dlg.DoModal() == IDOK)
		SaveToFile(dlg.GetPathName(), BuildReport(REPORT_HTML));
}


//*****************************************************************************
// WinMTRDialog::OnCancel
//
//
//*****************************************************************************
void WinMTRDialog::OnCancel()
{
}


//*****************************************************************************
// WinMTRDialog::DisplayRedraw
//
//
//*****************************************************************************
int WinMTRDialog::DisplayRedraw()
{
	char buf[256], nr_crt[16];
	int nh = wmtrnet->GetMax();
	while( m_listMTR.GetItemCount() > nh ) m_listMTR.DeleteItem(m_listMTR.GetItemCount() - 1);

	for(int i=0;i <nh ; i++) {

		wmtrnet->GetName(i, buf);
		if(buf[0] == '\0') strcpy(buf, "No response from host");

		sprintf(nr_crt, "%d", i+1);
		if(m_listMTR.GetItemCount() <= i )
			m_listMTR.InsertItem(i, buf);
		else
			m_listMTR.SetItemText(i, COL_HOST, buf);

		m_listMTR.SetItemText(i, COL_NR, nr_crt);

		AsnInfo asn;
		wmtrnet->GetAsn(i, asn);
		m_listMTR.SetItemText(i, COL_ASN, AsnColumn(asn));
		m_listMTR.SetItemText(i, COL_NETWORK, NetworkColumn(asn));

		sprintf(buf, "%.1f", wmtrnet->GetPercentF(i));	m_listMTR.SetItemText(i, COL_LOSS, buf);
		sprintf(buf, "%d", wmtrnet->GetXmit(i));		m_listMTR.SetItemText(i, COL_SENT, buf);
		sprintf(buf, "%d", wmtrnet->GetReturned(i));	m_listMTR.SetItemText(i, COL_RECV, buf);
		sprintf(buf, "%d", wmtrnet->GetBest(i));		m_listMTR.SetItemText(i, COL_BEST, buf);
		sprintf(buf, "%.1f", wmtrnet->GetAvgF(i));		m_listMTR.SetItemText(i, COL_AVG, buf);
		sprintf(buf, "%d", wmtrnet->GetWorst(i));		m_listMTR.SetItemText(i, COL_WORST, buf);
		sprintf(buf, "%d", wmtrnet->GetLast(i));		m_listMTR.SetItemText(i, COL_LAST, buf);
		sprintf(buf, "%.1f", wmtrnet->GetStDev(i));		m_listMTR.SetItemText(i, COL_STDEV, buf);
		sprintf(buf, "%.1f", wmtrnet->GetJitter(i));	m_listMTR.SetItemText(i, COL_JITTER, buf);
	}

	m_graphTime.Invalidate(FALSE);
	m_graphRoute.Invalidate(FALSE);

	return 0;
}


//*****************************************************************************
// Resolve a host name or dotted IPv4 address. Returns INADDR_NONE on failure.
//*****************************************************************************
static unsigned long ResolveIPv4(const char *hostname)
{
	int isIP = 1;
	for(const char *t = hostname; *t; t++) {
		if(!isdigit((unsigned char)*t) && *t != '.') {
			isIP = 0;
			break;
		}
	}

	if(isIP)
		return inet_addr(hostname);

	struct hostent *host = gethostbyname(hostname);
	if(host == NULL || host->h_addrtype != AF_INET || host->h_addr_list[0] == NULL)
		return INADDR_NONE;
	return *(unsigned long *)host->h_addr_list[0];
}


//*****************************************************************************
// WinMTRDialog::InitMTRNet
//
//
//*****************************************************************************
int WinMTRDialog::InitMTRNet()
{
	if(!wmtrnet->initialized) {
		AfxMessageBox("The ICMP engine failed to start, so tracing is unavailable.");
		return 0;
	}

	CString sHost;
	m_comboHost.GetWindowText(sHost);

	CString msg;
	msg.Format("Resolving host %s...", (LPCTSTR)sHost);
	statusBar.SetPaneText(0, msg);

	if(ResolveIPv4(sHost) == INADDR_NONE) {
		statusBar.SetPaneText(0, CString((LPCSTR)IDS_STRING_SB_NAME) );
		AfxMessageBox("Unable to resolve hostname (only IPv4 targets are supported).");
		return 0;
	}

	return 1;
}


//*****************************************************************************
// PingThread
//
//
//*****************************************************************************
void PingThread(void *p)
{
	WinMTRDialog *wmtrdlg = (WinMTRDialog *)p;

	// Use the target captured on the UI thread; resolve again in case the
	// address changed. A failed lookup used to dereference NULL and crash.
	unsigned long traddr = ResolveIPv4(wmtrdlg->m_traceTarget);
	if(traddr != INADDR_NONE)
		wmtrdlg->wmtrnet->DoTrace((int)traddr, wmtrdlg->mode);

	InterlockedExchange(&wmtrdlg->traceRunning, 0);
}


void WinMTRDialog::OnCbnSelchangeComboHost()
{
}

void WinMTRDialog::ClearHistory()
{
	HKEY hKey = OpenAppKey("LRU");
	if(hKey) {
		char key_name[20];
		for(int i = 1; i <= nrLRU || i <= maxLRU; i++) {
			sprintf(key_name, "Host%d", i);
			RegDeleteValue(hKey, key_name);
		}
		nrLRU = 0;
		RegWriteDword(hKey, "NrLRU", 0);
		RegCloseKey(hKey);
	}

	m_comboHost.ResetContent();
	m_comboHost.AddString(CString((LPCSTR)IDS_STRING_CLEAR_HISTORY));
	m_comboHost.SetWindowText("");
}

void WinMTRDialog::OnCbnSelendokComboHost()
{
}


void WinMTRDialog::OnCbnCloseupComboHost()
{
	if(m_comboHost.GetCurSel() == m_comboHost.GetCount() - 1) {
		ClearHistory();
	}
}

void WinMTRDialog::Transit(STATES new_state)
{
	switch(new_state) {
		case IDLE:
			switch (state) {
				case STOPPING:
				case TRACING:	// trace thread ended on its own
					transition = STOPPING_TO_IDLE;
				break;
				case IDLE:
					transition = IDLE_TO_IDLE;
				break;
				default:
					TRACE_MSG("Received state IDLE after " << state);
					return;
			}
			state = IDLE;
		break;
		case TRACING:
			switch (state) {
				case IDLE:
					transition = IDLE_TO_TRACING;
				break;
				case TRACING:
					transition = TRACING_TO_TRACING;
				break;
				default:
					TRACE_MSG("Received state TRACING after " << state);
					return;
			}
			state = TRACING;
		break;
		case STOPPING:
			switch (state) {
				case STOPPING:
					transition = STOPPING_TO_STOPPING;
				break;
				case TRACING:
					transition = TRACING_TO_STOPPING;
				break;
				default:
					TRACE_MSG("Received state STOPPING after " << state);
					return;
			}
			state = STOPPING;
		break;
		case EXIT:
			switch (state) {
				case IDLE:
					transition = IDLE_TO_EXIT;
				break;
				case STOPPING:
					transition = STOPPING_TO_EXIT;
				break;
				case TRACING:
					transition = TRACING_TO_EXIT;
				break;
				case EXIT:
				break;
				default:
					TRACE_MSG("Received state EXIT after " << state);
					return;
			}
			state = EXIT;
		break;
		default:
			TRACE_MSG("Received state " << state);
	}

	// modify controls according to new state
	switch(transition) {
		case IDLE_TO_TRACING:
			m_buttonStart.EnableWindow(FALSE);
			m_buttonStart.SetWindowText("Stop");
			m_comboHost.EnableWindow(FALSE);
			m_comboMode.EnableWindow(FALSE);
			m_buttonOptions.EnableWindow(FALSE);
			{
				CString msg;
				if(mode == MODE_PING)
					msg.Format("Pinging %s ... double-click the row for details and WHOIS.", (LPCTSTR)m_traceTarget);
				else if(mode == MODE_TRACE)
					msg.Format("Tracing route to %s (%d probes per hop) ...", (LPCTSTR)m_traceTarget, TRACE_PROBES);
				else
					msg.Format("MTR to %s ... double-click a hop for details and WHOIS.", (LPCTSTR)m_traceTarget);
				statusBar.SetPaneText(0, msg);
			}
			// Mark running on the UI thread *before* starting the worker, so the
			// timer can never see an idle engine during start-up.
			InterlockedExchange(&traceRunning, 1);
			if(_beginthread(PingThread, 0 , this) == (uintptr_t)-1L) {
				InterlockedExchange(&traceRunning, 0);
				AfxMessageBox("Could not start the trace thread.");
			}
			m_buttonStart.EnableWindow(TRUE);
		break;
		case IDLE_TO_IDLE:
			// nothing to be done
		break;
		case STOPPING_TO_IDLE:
			m_buttonStart.EnableWindow(TRUE);
			statusBar.SetPaneText(0, CString((LPCSTR)IDS_STRING_SB_NAME) );
			m_buttonStart.SetWindowText("Start");
			m_comboHost.EnableWindow(TRUE);
			m_comboMode.EnableWindow(TRUE);
			m_buttonOptions.EnableWindow(TRUE);
			m_comboHost.SetFocus();
		break;
		case STOPPING_TO_STOPPING:
			DisplayRedraw();
		break;
		case TRACING_TO_TRACING:
			DisplayRedraw();
		break;
		case TRACING_TO_STOPPING:
			m_buttonStart.EnableWindow(FALSE);
			m_comboHost.EnableWindow(FALSE);
			m_comboMode.EnableWindow(FALSE);
			m_buttonOptions.EnableWindow(FALSE);
			wmtrnet->StopTrace();
			statusBar.SetPaneText(0, "Waiting for last packets in order to stop trace ...");
			DisplayRedraw();
		break;
		case IDLE_TO_EXIT:
			m_buttonStart.EnableWindow(FALSE);
			m_comboHost.EnableWindow(FALSE);
			m_comboMode.EnableWindow(FALSE);
			m_buttonOptions.EnableWindow(FALSE);
		break;
		case TRACING_TO_EXIT:
			m_buttonStart.EnableWindow(FALSE);
			m_comboHost.EnableWindow(FALSE);
			m_comboMode.EnableWindow(FALSE);
			m_buttonOptions.EnableWindow(FALSE);
			wmtrnet->StopTrace();
			statusBar.SetPaneText(0, "Waiting for last packets in order to stop trace ...");
		break;
		case STOPPING_TO_EXIT:
			m_buttonStart.EnableWindow(FALSE);
			m_comboHost.EnableWindow(FALSE);
			m_comboMode.EnableWindow(FALSE);
			m_buttonOptions.EnableWindow(FALSE);
		break;
		default:
			TRACE_MSG("Unknown transition " << transition);
	}
}


void WinMTRDialog::OnTimer(UINT_PTR nIDEvent)
{
	static unsigned int call_count = 0;
	call_count += 1;

	bool running = InterlockedCompareExchange(&traceRunning, 0, 0) != 0;

	if(!running) {
		if(state == EXIT) {
			KillTimer(1);
			OnOK();
			return;
		}
		if(state != IDLE) {
			DisplayRedraw();	// show the final numbers
			Transit(IDLE);
			if(wmtrnet->completed && wmtrnet->mode == MODE_TRACE) {
				CString msg, path = BuildAsPath();
				msg.Format("Traceroute complete: %d hops.%s%s", wmtrnet->GetMax(),
						   path.IsEmpty() ? "" : "  AS path: ", (LPCTSTR)path);
				statusBar.SetPaneText(0, msg);
			}
		}
	} else if(call_count % 10 == 0) {
		if( state == TRACING) Transit(TRACING);
		else if( state == STOPPING) Transit(STOPPING);
	}

	CDialog::OnTimer(nIDEvent);
}


void WinMTRDialog::OnClose()
{
	Transit(EXIT);
}


void WinMTRDialog::OnBnClickedCancel()
{
	Transit(EXIT);
}
