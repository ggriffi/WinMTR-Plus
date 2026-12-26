//*****************************************************************************
// FILE:            WinMTRHopInfo.cpp
//
//*****************************************************************************

#include "WinMTRGlobal.h"
#include "WinMTRTheme.h"
#include "WinMTRNet.h"
#include "WinMTRHopInfo.h"

#define WM_WHOIS_DONE	(WM_APP + 20)

BEGIN_MESSAGE_MAP(WinMTRHopInfo, CDialog)
	ON_WM_CTLCOLOR()
	ON_WM_SIZE()
	ON_WM_GETMINMAXINFO()
	ON_BN_CLICKED(IDC_BTN_HOPCOPY, OnCopy)
	ON_BN_CLICKED(IDC_BTN_HOPBGP, OnBgp)
	ON_MESSAGE(WM_WHOIS_DONE, OnWhoisDone)
END_MESSAGE_MAP()

// Handed to the worker thread; the result comes back in the same object.
struct whois_job {
	HWND			hwnd;
	unsigned long	addr;
	AsnInfo			asn;		// in: what the trace already knows; out: completed
	CString			server;
	CString			text;
};

static void WhoisThread(void *p)
{
	whois_job *job = (whois_job *)p;

	// The trace may not have looked up the ASN (option off, or still pending).
	if(job->asn.state != AsnInfo::DONE && job->asn.state != AsnInfo::SPECIAL)
		Asn::Lookup(job->addr, job->asn);

	if(job->asn.state == AsnInfo::SPECIAL) {
		job->text = CString("No public WHOIS record: ") + job->asn.asname + " address space.";
	} else {
		job->text = Asn::Whois(job->addr, job->asn.registry, job->server);
	}

	// If the window was closed meanwhile, the post fails and we clean up.
	if(!::IsWindow(job->hwnd) || !::PostMessage(job->hwnd, WM_WHOIS_DONE, 0, (LPARAM)job))
		delete job;
}


WinMTRHopInfo::WinMTRHopInfo(WinMTRNet *net, int hop, int hopCount, CWnd *pParent)
	: CDialog(WinMTRHopInfo::IDD, pParent), m_hop(hop), m_hopCount(hopCount), m_whoisDone(false)
{
	char name[256];
	net->GetName(hop, name);
	m_name = name;
	m_addr = (unsigned long)net->GetAddr(hop);
	m_xmit = net->GetXmit(hop);
	m_returned = net->GetReturned(hop);
	m_best = net->GetBest(hop);
	m_worst = net->GetWorst(hop);
	m_last = net->GetLast(hop);
	m_loss = net->GetPercentF(hop);
	m_avg = net->GetAvgF(hop);
	m_stdev = net->GetStDev(hop);
	m_jitter = net->GetJitter(hop);
	net->GetAsn(hop, m_asn);
}

BOOL WinMTRHopInfo::OnInitDialog()
{
	CDialog::OnInitDialog();
	m_edit.SubclassDlgItem(IDC_EDIT_HOPINFO, this);
	Theme::ApplyToDialog(this);

	m_mono.CreatePointFont(95, "Consolas");
	m_edit.SetFont(&m_mono);
	m_edit.SetLimitText(0);

	CString title;
	title.Format("Hop %d details", m_hop + 1);
	SetWindowText(title);

	if(m_addr == 0) {
		m_whoisDone = true;
		GetDlgItem(IDC_BTN_HOPBGP)->EnableWindow(FALSE);
	} else {
		whois_job *job = new whois_job;
		job->hwnd = GetSafeHwnd();
		job->addr = m_addr;
		job->asn = m_asn;
		if(_beginthread(WhoisThread, 0, job) == (uintptr_t)-1L) {
			delete job;
			m_whoisDone = true;
			m_whoisText = "Error: could not start the WHOIS lookup.";
		}
	}

	Render();
	GetDlgItem(IDOK)->SetFocus();
	return FALSE;
}

void WinMTRHopInfo::Render()
{
	CString t, line;
	char ip[32] = "";
	if(m_addr)
		sprintf(ip, "%lu.%lu.%lu.%lu", (m_addr >> 24) & 0xff, (m_addr >> 16) & 0xff, (m_addr >> 8) & 0xff, m_addr & 0xff);

	if(m_addr == 0)
		line.Format("Hop %d of %d: no reply\r\n", m_hop + 1, m_hopCount);
	else if(m_name.Compare(ip) == 0)
		line.Format("Hop %d of %d: %s\r\n", m_hop + 1, m_hopCount, ip);
	else
		line.Format("Hop %d of %d: %s (%s)\r\n", m_hop + 1, m_hopCount, (LPCTSTR)m_name, ip);
	t += line;
	t += CString('=', line.GetLength() - 2) + "\r\n\r\n";

	t += "STATISTICS\r\n";
	line.Format("  %-16s %d / %d\r\n", "Sent / Recv", m_xmit, m_returned);				t += line;
	line.Format("  %-16s %.1f %%\r\n", "Loss", m_loss);									t += line;
	if(m_returned > 0) {
		line.Format("  %-16s %d / %.1f / %d ms\r\n", "Best/Avg/Worst", m_best, m_avg, m_worst);	t += line;
		line.Format("  %-16s %d ms\r\n", "Last", m_last);								t += line;
		line.Format("  %-16s %.1f ms\r\n", "StDev", m_stdev);							t += line;
		line.Format("  %-16s %.1f ms\r\n", "Jitter", m_jitter);						t += line;
	}
	if(m_addr == 0) {
		t += "\r\n  This router did not answer. Many routers drop or rate-limit the\r\n"
			 "  ICMP replies traceroute relies on; that alone is not a fault.\r\n";
		m_edit.SetWindowText(t);
		return;
	}
	if(m_loss > 0.0 && m_returned > 0)
		t += "\r\n  Note: loss that shows on this hop but not on the hops after it is\r\n"
			 "  usually ICMP rate-limiting on the router, not real packet loss.\r\n";

	t += "\r\nNETWORK  (Team Cymru IP-to-ASN)\r\n";
	if(m_asn.state == AsnInfo::DONE) {
		line.Format("  %-16s AS%s", "ASN", m_asn.asn);									t += line;
		if(strchr(m_asn.asnAll, ' '))
			t += CString("   (multi-origin: ") + m_asn.asnAll + ")";
		t += "\r\n";
		line.Format("  %-16s %s\r\n", "AS name", m_asn.asname[0] ? m_asn.asname : "?");	t += line;
		line.Format("  %-16s %s\r\n", "Prefix", m_asn.prefix);							t += line;
		line.Format("  %-16s %s\r\n", "Country", m_asn.cc);								t += line;
		line.Format("  %-16s %s\r\n", "Registry", m_asn.registry);						t += line;
		line.Format("  %-16s %s\r\n", "Allocated", m_asn.allocated);					t += line;
	} else if(m_asn.state == AsnInfo::SPECIAL) {
		line.Format("  %-16s %s (no public owner)\r\n", "Address", m_asn.asname);		t += line;
	} else if(m_whoisDone) {
		t += "  ASN lookup failed (DNS to asn.cymru.com unreachable?)\r\n";
	} else {
		t += "  Looking up...\r\n";
	}

	if(!m_whoisDone) {
		t += "\r\nWHOIS\r\n  Querying the registry...\r\n";
	} else if(m_asn.state != AsnInfo::SPECIAL) {
		CString summary = m_whoisText.Left(6) == "Error:" ? CString() : Asn::WhoisSummary(m_whoisText);
		if(!summary.IsEmpty()) {
			t += "\r\nWHOIS SUMMARY  (" + m_whoisServer + ")\r\n" + summary;
		}
		t += "\r\nWHOIS  (" + (m_whoisServer.IsEmpty() ? CString("n/a") : m_whoisServer) + ")\r\n";
		t += CString('-', 72) + "\r\n";
		t += m_whoisText;
	}

	// keep the scroll position when the WHOIS answer arrives
	int first = m_edit.GetFirstVisibleLine();
	m_edit.SetWindowText(t);
	m_edit.LineScroll(first);
}

LRESULT WinMTRHopInfo::OnWhoisDone(WPARAM, LPARAM lParam)
{
	whois_job *job = (whois_job *)lParam;
	m_asn = job->asn;
	m_whoisServer = job->server;
	m_whoisText = job->text;
	m_whoisDone = true;
	delete job;
	Render();
	return 0;
}

void WinMTRHopInfo::OnCopy()
{
	CString text;
	m_edit.GetWindowText(text);
	if(!OpenClipboard())
		return;
	EmptyClipboard();
	HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, text.GetLength() + 1);
	if(h) {
		memcpy(GlobalLock(h), (LPCSTR)text, text.GetLength() + 1);
		GlobalUnlock(h);
		if(!SetClipboardData(CF_TEXT, h))
			GlobalFree(h);
	}
	CloseClipboard();
}

void WinMTRHopInfo::OnBgp()
{
	CString url;
	if(m_asn.state == AsnInfo::DONE && m_asn.asn[0])
		url.Format("https://bgp.he.net/AS%s", m_asn.asn);
	else
		url.Format("https://bgp.he.net/ip/%lu.%lu.%lu.%lu",
				   (m_addr >> 24) & 0xff, (m_addr >> 16) & 0xff, (m_addr >> 8) & 0xff, m_addr & 0xff);
	ShellExecute(GetSafeHwnd(), "open", url, NULL, NULL, SW_SHOWNORMAL);
}

void WinMTRHopInfo::OnSize(UINT nType, int cx, int cy)
{
	CDialog::OnSize(nType, cx, cy);
	if(!::IsWindow(m_edit.m_hWnd))
		return;

	CRect e, b;
	m_edit.GetWindowRect(&e);
	ScreenToClient(&e);
	CWnd *ok = GetDlgItem(IDOK);
	ok->GetWindowRect(&b);
	ScreenToClient(&b);

	const int M = e.left;
	const int btnY = cy - M - b.Height();
	m_edit.SetWindowPos(NULL, M, e.top, cx - 2 * M, btnY - M - e.top, SWP_NOZORDER);

	ok->SetWindowPos(NULL, cx - M - b.Width(), btnY, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
	int ids[] = { IDC_BTN_HOPCOPY, IDC_BTN_HOPBGP };
	for(int i = 0; i < 2; i++) {
		CWnd *w = GetDlgItem(ids[i]);
		CRect r;
		w->GetWindowRect(&r);
		ScreenToClient(&r);
		w->SetWindowPos(NULL, r.left, btnY, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
	}
	Invalidate(FALSE);
}

void WinMTRHopInfo::OnGetMinMaxInfo(MINMAXINFO *mmi)
{
	mmi->ptMinTrackSize.x = 480;
	mmi->ptMinTrackSize.y = 320;
	CDialog::OnGetMinMaxInfo(mmi);
}

HBRUSH WinMTRHopInfo::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	return Theme::CtlColor(pDC, pWnd, nCtlColor);
}
