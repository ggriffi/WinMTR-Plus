//*****************************************************************************
// FILE:            WinMTRGraph.h
//
// DESCRIPTION:
//   Live graphs drawn with double-buffered GDI:
//   - TIMELINE: round-trip time of one hop over the last GRAPH_SAMPLES pings,
//               with timeouts marked in red and the average as a dotted line.
//   - ROUTE:    one bar per hop (average RTT, colored by loss) with a
//               best-to-worst whisker. Clicking a bar selects that hop.
//
//*****************************************************************************

#ifndef WINMTRGRAPH_H_
#define WINMTRGRAPH_H_

class WinMTRNet;

// Posted to the parent when a hop is clicked in the ROUTE graph. wParam = hop index.
#define WM_GRAPH_HOP_CLICKED (WM_APP + 10)

class WinMTRGraph : public CWnd
{
public:
	enum MODE { TIMELINE, ROUTE };

	WinMTRGraph();

	BOOL Create(MODE mode, WinMTRNet *net, CWnd *parent, UINT id);

	// -1 = follow the destination (last hop)
	void SetHop(int hop);
	int  GetHop() const { return m_hop; }

protected:
	MODE		m_mode;
	WinMTRNet	*m_net;
	int			m_hop;

	// ROUTE hit-testing, saved during paint
	int			m_barLeft;
	int			m_barStep;
	int			m_barCount;

	void PaintTimeline(CDC &dc, const CRect &rc);
	void PaintRoute(CDC &dc, const CRect &rc);
	void PaintTitle(CDC &dc, const CRect &rc, const CString &left, const CString &right);
	void PaintYAxis(CDC &dc, const CRect &plot, int maxMs);
	void PaintMessage(CDC &dc, const CRect &rc, const char *msg);
	int  ResolveHop(int nh) const;

	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC *pDC);
	afx_msg void OnLButtonDown(UINT nFlags, CPoint point);
	DECLARE_MESSAGE_MAP()
};

#endif // WINMTRGRAPH_H_
