//*****************************************************************************
// FILE:            WinMTRDialog.h
//
//
// DESCRIPTION:
//   
//
// NOTES:
//    
//
//*****************************************************************************

#ifndef WINMTRDIALOG_H_
#define WINMTRDIALOG_H_

#define WINMTR_DIALOG_TIMER 100

#include "WinMTRStatusBar.h"
#include "WinMTRNet.h"
#include "WinMTRTheme.h"
#include "WinMTRGraph.h"

#define IDC_GRAPH_TIME	2001
#define IDC_GRAPH_ROUTE	2002

//*****************************************************************************
// CLASS:  WinMTRDialog
//
//
//*****************************************************************************

class WinMTRDialog : public CDialog
{
public:
	WinMTRDialog(CWnd* pParent = NULL);
	~WinMTRDialog();

	enum { IDD = IDD_WINMTR_DIALOG };

	afx_msg BOOL InitRegistry();

	WinMTRStatusBar	statusBar;

	enum STATES {
		IDLE,
		TRACING,
		STOPPING,
		EXIT
	};

	enum STATE_TRANSITIONS {
		IDLE_TO_IDLE,
		IDLE_TO_TRACING,
		IDLE_TO_EXIT,
		TRACING_TO_TRACING,
		TRACING_TO_STOPPING,
		TRACING_TO_EXIT,
		STOPPING_TO_IDLE,
		STOPPING_TO_STOPPING,
		STOPPING_TO_EXIT
	};

	WinMTRDarkButton	m_buttonOptions;
	WinMTRDarkButton	m_buttonExit;
	WinMTRDarkButton	m_buttonStart;
	CComboBox m_comboHost;
	CComboBox m_comboMode;
	CListCtrl	m_listMTR;

	CStatic	m_staticS;
	CStatic	m_staticJ;

	WinMTRDarkButton	m_buttonExpT;
	WinMTRDarkButton	m_buttonExpH;
	WinMTRDarkButton	m_buttonCTTC;
	WinMTRDarkButton	m_buttonCHTC;
	WinMTRDarkButton	m_buttonHopInfo;

	WinMTRDarkHeader	m_header;
	WinMTRGraph			m_graphTime;	// latency over time for the selected hop
	WinMTRGraph			m_graphRoute;	// per-hop overview
	
	int InitMTRNet();

	int DisplayRedraw();
	void Transit(STATES new_state);

	STATES				state;
	STATE_TRANSITIONS	transition;
	volatile LONG		traceRunning;	// 1 while PingThread is active
	double				interval;
	bool				hasIntervalFromCmdLine;
	int					pingsize;
	bool				hasPingsizeFromCmdLine;
	int					maxLRU;
	bool				hasMaxLRUFromCmdLine;
	int					nrLRU;
	BOOL				useDNS;
	bool				hasUseDNSFromCmdLine;
	BOOL				useASN;
	bool				hasUseASNFromCmdLine;
	int					mode;			// TraceMode chosen in the Mode box
	bool				hasModeFromCmdLine;
	WinMTRNet*			wmtrnet;

	void SetHostName(const char *host);
	void SetInterval(float i);
	void SetPingSize(int ps);
	void SetMaxLRU(int mlru);
	void SetUseDNS(BOOL udns);
	void SetUseASN(BOOL uasn);
	void SetMode(int m);

	// Report formats shared by Copy/Export
	enum REPORT_FORMAT { REPORT_TEXT, REPORT_HTML, REPORT_CSV };
	CString BuildReport(REPORT_FORMAT fmt);
	CString BuildAsPath();			// "AS7018 > AS3356 > AS13335"

	CString				m_traceTarget;	// host as typed when the trace started
	CTime				m_traceStart;

protected:
	virtual void DoDataExchange(CDataExchange* pDX);

	int m_autostart;
	char msz_defaulthostname[1000];
	
	HICON m_hIcon;

	virtual BOOL OnInitDialog();
	afx_msg void OnPaint();
	afx_msg void OnSize(UINT, int, int);
	afx_msg void OnSizing(UINT, LPRECT); 
	afx_msg HCURSOR OnQueryDragIcon();
	afx_msg void OnRestart();
	afx_msg void OnOptions();
	virtual void OnCancel();

	afx_msg void OnCTTC();
	afx_msg void OnCHTC();
	afx_msg void OnEXPT();
	afx_msg void OnEXPH();
	afx_msg void OnHopInfo();
	afx_msg void OnCbnSelchangeComboMode();

	afx_msg void OnDblclkList(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnCustomDrawList(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnItemChangedList(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg LRESULT OnGraphHopClicked(WPARAM wParam, LPARAM lParam);
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);

	void LayoutControls();
	void SelectHop(int hop);	// -1 = follow destination
	int  SelectedHop();			// -1 = none
	void OpenHopDetails(int hop);

	BOOL CopyToClipboard(const CString &text);
	BOOL SaveToFile(const CString &path, const CString &text);
	
	DECLARE_MESSAGE_MAP()
public:
	afx_msg void OnCbnSelchangeComboHost();
	afx_msg void OnCbnSelendokComboHost();
private:
	void ClearHistory();
	HKEY OpenAppKey(const char *subkey);	// HKCU\Software\WinMTR\<subkey>, caller closes
public:
	afx_msg void OnCbnCloseupComboHost();
	afx_msg void OnTimer(UINT_PTR nIDEvent);
	afx_msg void OnClose();
	afx_msg void OnBnClickedCancel();
};

#endif // ifndef WINMTRDIALOG_H_
