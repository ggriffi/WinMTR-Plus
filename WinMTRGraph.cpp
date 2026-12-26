//*****************************************************************************
// FILE:            WinMTRGraph.cpp
//
//*****************************************************************************

#include "WinMTRGlobal.h"
#include "WinMTRGraph.h"
#include "WinMTRNet.h"
#include "WinMTRTheme.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static char THIS_FILE[] = __FILE__;
#endif

BEGIN_MESSAGE_MAP(WinMTRGraph, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_LBUTTONDOWN()
END_MESSAGE_MAP()

// Smallest "round" axis maximum that fits v (ms).
static int NiceMax(double v)
{
	static const int steps[] = { 10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
	for(int i = 0; i < sizeof(steps) / sizeof(steps[0]); i++)
		if(v <= steps[i])
			return steps[i];
	return 10000;
}

static COLORREF LossColor(double loss)
{
	if(loss >= 20.0) return Theme::Bad;
	if(loss > 0.0)   return Theme::Warn;
	return Theme::Good;
}

WinMTRGraph::WinMTRGraph()
	: m_mode(TIMELINE), m_net(NULL), m_hop(-1), m_barLeft(0), m_barStep(0), m_barCount(0)
{
}

BOOL WinMTRGraph::Create(MODE mode, WinMTRNet *net, CWnd *parent, UINT id)
{
	m_mode = mode;
	m_net = net;
	CString cls = AfxRegisterWndClass(CS_HREDRAW | CS_VREDRAW, ::LoadCursor(NULL, mode == ROUTE ? IDC_HAND : IDC_ARROW), NULL, NULL);
	return CWnd::Create(cls, NULL, WS_CHILD | WS_VISIBLE, CRect(0, 0, 10, 10), parent, id);
}

void WinMTRGraph::SetHop(int hop)
{
	if(hop != m_hop) {
		m_hop = hop;
		if(m_hWnd)
			Invalidate(FALSE);
	}
}

int WinMTRGraph::ResolveHop(int nh) const
{
	if(m_hop >= 0 && m_hop < nh)
		return m_hop;
	return nh - 1;
}

BOOL WinMTRGraph::OnEraseBkgnd(CDC *pDC)
{
	return TRUE;	// everything is painted in OnPaint (no flicker)
}

void WinMTRGraph::OnPaint()
{
	CPaintDC dc(this);
	CRect rc;
	GetClientRect(&rc);
	if(rc.IsRectEmpty())
		return;

	CDC mem;
	mem.CreateCompatibleDC(&dc);
	CBitmap bmp;
	bmp.CreateCompatibleBitmap(&dc, rc.Width(), rc.Height());
	CBitmap *oldBmp = mem.SelectObject(&bmp);
	CFont *oldFont = mem.SelectObject(Theme::UIFont());
	mem.SetBkMode(TRANSPARENT);

	// panel with a 1px border
	mem.FillSolidRect(rc, Theme::Panel);
	CPen border(PS_SOLID, 1, Theme::Border);
	CPen *oldPen = mem.SelectObject(&border);
	mem.SelectStockObject(NULL_BRUSH);
	mem.Rectangle(rc);
	mem.SelectObject(oldPen);

	if(m_mode == TIMELINE)
		PaintTimeline(mem, rc);
	else
		PaintRoute(mem, rc);

	dc.BitBlt(0, 0, rc.Width(), rc.Height(), &mem, 0, 0, SRCCOPY);
	mem.SelectObject(oldFont);
	mem.SelectObject(oldBmp);
}

void WinMTRGraph::PaintTitle(CDC &dc, const CRect &rc, const CString &left, const CString &right)
{
	CRect t(rc.left + 10, rc.top + 4, rc.right - 10, rc.top + 22);

	// Right-hand stats first; the title gets whatever space is left (ellipsized).
	CFont *old = dc.SelectObject(Theme::UIFont());
	dc.SetTextColor(Theme::TextDim);
	CSize rs = right.IsEmpty() ? CSize(0, 0) : dc.GetTextExtent(right);
	dc.DrawText(right, t, DT_RIGHT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);

	CRect lt(t);
	lt.right = max(lt.left, t.right - rs.cx - (rs.cx ? 16 : 0));
	dc.SelectObject(Theme::UIFontBold());
	dc.SetTextColor(Theme::Text);
	dc.DrawText(left, lt, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
	dc.SelectObject(old);
}

void WinMTRGraph::PaintYAxis(CDC &dc, const CRect &plot, int maxMs)
{
	CPen grid(PS_SOLID, 1, Theme::Grid);
	CPen *old = dc.SelectObject(&grid);
	dc.SetTextColor(Theme::TextDim);
	for(int i = 0; i <= 4; i++) {
		int y = plot.bottom - i * plot.Height() / 4;
		dc.MoveTo(plot.left, y);
		dc.LineTo(plot.right, y);
		CString label;
		label.Format(i == 4 ? "%d ms" : "%d", maxMs * i / 4);
		CRect lr(plot.left - 56, y - 8, plot.left - 6, y + 8);
		dc.DrawText(label, lr, DT_RIGHT | DT_SINGLELINE | DT_VCENTER);
	}
	dc.SelectObject(old);
}

void WinMTRGraph::PaintMessage(CDC &dc, const CRect &rc, const char *msg)
{
	dc.SetTextColor(Theme::TextDim);
	CRect r(rc);
	dc.DrawText(msg, -1, r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}

void WinMTRGraph::PaintTimeline(CDC &dc, const CRect &rc)
{
	int nh = m_net ? m_net->GetMax() : 0;
	int hop = ResolveHop(nh);
	if(nh <= 0 || hop < 0 || m_net->GetXmit(hop) == 0) {
		PaintTitle(dc, rc, "Latency over time", "");
		PaintMessage(dc, rc, "Start a trace to see live latency");
		return;
	}

	int samples[GRAPH_SAMPLES];
	int n = m_net->GetHistory(hop, samples, GRAPH_SAMPLES);

	char name[256];
	m_net->GetName(hop, name);
	if(name[0] == '\0') strcpy(name, "no reply");

	CString left, right;
	// Only the target itself is "the destination"; when it never answers, the
	// last row is just the last router that did.
	bool isDest = m_net->GetAddr(hop) != 0 && m_net->GetAddr(hop) == (int)ntohl(m_net->last_remote_addr);
	left.Format("Hop %d  %s%s", hop + 1, name, isDest ? "  (destination)" : "");
	right.Format("avg %.1f ms   jitter %.1f ms   loss %.1f%%", m_net->GetAvgF(hop), m_net->GetJitter(hop), m_net->GetPercentF(hop));
	PaintTitle(dc, rc, left, right);

	CRect plot(rc.left + 60, rc.top + 34, rc.right - 12, rc.bottom - 12);
	if(plot.Width() < 20 || plot.Height() < 20)
		return;

	double maxV = 0;
	for(int i = 0; i < n; i++)
		if(samples[i] > maxV) maxV = samples[i];
	int maxMs = NiceMax(maxV * 1.15);
	PaintYAxis(dc, plot, maxMs);

	double step = (double)plot.Width() / (GRAPH_SAMPLES - 1);
	#define SX(i) (plot.right - (int)((n - 1 - (i)) * step))
	#define SY(v) (plot.bottom - (int)((double)min((v), maxMs) * plot.Height() / maxMs))

	// timeouts: faint full-height band with a red tick at the bottom
	for(int i = 0; i < n; i++) {
		if(samples[i] >= 0) continue;
		int x = SX(i);
		dc.FillSolidRect(x - 1, plot.top, 3, plot.Height(), RGB(70, 36, 36));
		dc.FillSolidRect(x - 1, plot.bottom - 8, 3, 8, Theme::Bad);
	}

	// area + line for each run of replies (a timeout breaks the line)
	CPen line(PS_SOLID, 2, Theme::Accent);
	CBrush fill(Theme::AccentFill);
	CPoint pts[GRAPH_SAMPLES + 2];
	int i = 0;
	while(i < n) {
		if(samples[i] < 0) { i++; continue; }
		int start = i;
		while(i < n && samples[i] >= 0) i++;
		int count = i - start;

		if(count == 1) {
			CBrush dot(Theme::Accent);
			CBrush *ob = dc.SelectObject(&dot);
			dc.SelectStockObject(NULL_PEN);
			dc.Ellipse(SX(start) - 3, SY(samples[start]) - 3, SX(start) + 3, SY(samples[start]) + 3);
			dc.SelectObject(ob);
			continue;
		}

		pts[0] = CPoint(SX(start), plot.bottom);
		for(int k = 0; k < count; k++)
			pts[k + 1] = CPoint(SX(start + k), SY(samples[start + k]));
		pts[count + 1] = CPoint(SX(i - 1), plot.bottom);

		CBrush *ob = dc.SelectObject(&fill);
		dc.SelectStockObject(NULL_PEN);
		dc.Polygon(pts, count + 2);
		dc.SelectObject(ob);

		CPen *op = dc.SelectObject(&line);
		dc.Polyline(pts + 1, count);
		dc.SelectObject(op);
	}

	// average
	double avg = m_net->GetAvgF(hop);
	if(avg > 0) {
		CPen dash(PS_DOT, 1, Theme::Warn);
		CPen *op = dc.SelectObject(&dash);
		dc.SetBkMode(TRANSPARENT);
		int y = SY((int)(avg + 0.5));
		dc.MoveTo(plot.left, y);
		dc.LineTo(plot.right, y);
		dc.SelectObject(op);
	}
	#undef SX
	#undef SY
}

void WinMTRGraph::PaintRoute(CDC &dc, const CRect &rc)
{
	int nh = m_net ? m_net->GetMax() : 0;
	bool any = false;
	for(int i = 0; i < nh; i++)
		if(m_net->GetXmit(i) > 0) { any = true; break; }

	PaintTitle(dc, rc, "Route overview", "bar = avg,  line = best to worst");
	if(!any) {
		m_barCount = 0;
		PaintMessage(dc, rc, "Hops appear here during a trace");
		return;
	}

	CRect plot(rc.left + 60, rc.top + 34, rc.right - 12, rc.bottom - 24);
	if(plot.Width() < 20 || plot.Height() < 20)
		return;

	// Scale to the averages, letting outlier "worst" values clip rather than
	// squashing every bar flat.
	double maxAvg = 0, maxWorst = 0;
	for(int i = 0; i < nh; i++) {
		if(m_net->GetReturned(i) == 0) continue;
		maxAvg = max(maxAvg, m_net->GetAvgF(i));
		maxWorst = max(maxWorst, (double)m_net->GetWorst(i));
	}
	int maxMs = NiceMax(max(maxAvg * 1.3, min(maxWorst, maxAvg * 3.0)));
	PaintYAxis(dc, plot, maxMs);

	int step = max(1, plot.Width() / nh);
	int barW = max(3, step * 6 / 10);
	int selected = ResolveHop(nh);
	m_barLeft = plot.left;
	m_barStep = step;
	m_barCount = nh;

	CPen whisker(PS_SOLID, 1, Theme::TextDim);
	CPen outline(PS_SOLID, 2, Theme::Text);

	for(int i = 0; i < nh; i++) {
		int cx = plot.left + i * step + step / 2;
		CRect bar;

		if(m_net->GetReturned(i) == 0) {
			// no replies from this hop: small gray stub
			bar.SetRect(cx - barW / 2, plot.bottom - 3, cx + barW / 2, plot.bottom);
			dc.FillSolidRect(bar, Theme::Border);
		} else {
			int best = m_net->GetBest(i), worst = m_net->GetWorst(i);
			double avg = m_net->GetAvgF(i);
			int yAvg = plot.bottom - (int)(min(avg, (double)maxMs) * plot.Height() / maxMs);
			int yBest = plot.bottom - (int)(min(best, maxMs) * plot.Height() / maxMs);
			int yWorst = plot.bottom - (int)(min(worst, maxMs) * plot.Height() / maxMs);

			bar.SetRect(cx - barW / 2, yAvg, cx + barW / 2, plot.bottom);
			if(bar.Height() < 2) bar.top = plot.bottom - 2;
			dc.FillSolidRect(bar, LossColor(m_net->GetPercentF(i)));

			CPen *op = dc.SelectObject(&whisker);
			dc.MoveTo(cx, yBest);
			dc.LineTo(cx, yWorst - 1);
			dc.MoveTo(cx - barW / 4, yWorst);
			dc.LineTo(cx + barW / 4 + 1, yWorst);
			dc.SelectObject(op);
		}

		if(i == selected) {
			CPen *op = dc.SelectObject(&outline);
			dc.SelectStockObject(NULL_BRUSH);
			dc.Rectangle(bar.left - 2, bar.top - 2, bar.right + 2, bar.bottom + 1);
			dc.SelectObject(op);
		}

		// hop numbers, thinned out when bars are narrow
		int every = step >= 18 ? 1 : (step >= 9 ? 2 : 5);
		if((i + 1) % every == 0 || i == 0) {
			CString num;
			num.Format("%d", i + 1);
			CRect nr(cx - 15, plot.bottom + 3, cx + 15, plot.bottom + 20);
			dc.SetTextColor(i == selected ? Theme::Text : Theme::TextDim);
			dc.DrawText(num, nr, DT_CENTER | DT_SINGLELINE | DT_TOP);
		}
	}
}

void WinMTRGraph::OnLButtonDown(UINT nFlags, CPoint point)
{
	if(m_mode == ROUTE && m_barCount > 0 && m_barStep > 0 && point.x >= m_barLeft) {
		int hop = (point.x - m_barLeft) / m_barStep;
		if(hop >= 0 && hop < m_barCount)
			GetParent()->PostMessage(WM_GRAPH_HOP_CLICKED, (WPARAM)hop, 0);
	}
	CWnd::OnLButtonDown(nFlags, point);
}
