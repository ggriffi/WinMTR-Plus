//*****************************************************************************
// FILE:            WinMTRHopInfo.h
//
// DESCRIPTION:
//   "Hop details" window: statistics, ASN breakdown and WHOIS for one hop.
//   The WHOIS query runs on a worker thread and posts its answer back.
//
//*****************************************************************************

#ifndef WINMTRHOPINFO_H_
#define WINMTRHOPINFO_H_

#include "WinMTRAsn.h"

class WinMTRNet;

class WinMTRHopInfo : public CDialog
{
public:
	WinMTRHopInfo(WinMTRNet *net, int hop, int hopCount, CWnd *pParent = NULL);

	enum { IDD = IDD_DIALOG_HOPINFO };

protected:
	virtual BOOL OnInitDialog();
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnGetMinMaxInfo(MINMAXINFO *mmi);
	afx_msg void OnCopy();
	afx_msg void OnBgp();
	afx_msg LRESULT OnWhoisDone(WPARAM wParam, LPARAM lParam);
	DECLARE_MESSAGE_MAP()

private:
	void Render();

	// snapshot taken when the window opens
	int			m_hop, m_hopCount;
	CString		m_name;
	unsigned long m_addr;		// host byte order, 0 = no reply
	int			m_xmit, m_returned, m_best, m_worst, m_last;
	double		m_loss, m_avg, m_stdev, m_jitter;
	AsnInfo		m_asn;

	CString		m_whoisServer;
	CString		m_whoisText;
	bool		m_whoisDone;

	CFont		m_mono;
	CEdit		m_edit;
};

#endif // ifndef WINMTRHOPINFO_H_
