//*****************************************************************************
// FILE:            WinMTRTheme.cpp
//
//*****************************************************************************

#include "WinMTRGlobal.h"
#include "WinMTRTheme.h"
#include <uxtheme.h>
#include <dwmapi.h>

#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "dwmapi.lib")

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static char THIS_FILE[] = __FILE__;
#endif

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

namespace {
	CBrush	g_bgBrush;
	CBrush	g_panelBrush;
	CFont	g_font;
	CFont	g_fontBold;

	// Undocumented uxtheme exports (stable since Windows 10 1809, build 17763),
	// used by Explorer, Notepad, Terminal etc. for dark scrollbars and menus.
	typedef int  (WINAPI *PFN_SetPreferredAppMode)(int mode);	// ordinal 135
	typedef BOOL (WINAPI *PFN_AllowDarkModeForWindow)(HWND, BOOL);	// ordinal 133
	PFN_AllowDarkModeForWindow g_allowDarkForWindow = NULL;

	DWORD WindowsBuild()
	{
		typedef LONG (WINAPI *PFN_RtlGetVersion)(OSVERSIONINFOW *);
		static DWORD build = 0;
		if(build == 0) {
			OSVERSIONINFOW vi = { sizeof(vi) };
			PFN_RtlGetVersion pfn = (PFN_RtlGetVersion)GetProcAddress(GetModuleHandleA("ntdll.dll"), "RtlGetVersion");
			if(pfn && pfn(&vi) == 0)
				build = vi.dwBuildNumber;
			else
				build = 1;
		}
		return build;
	}

	void MakeFont(CFont &f, int weight)
	{
		if(f.GetSafeHandle())
			return;
		LOGFONT lf = { 0 };
		HDC hdc = ::GetDC(NULL);
		lf.lfHeight = -MulDiv(9, GetDeviceCaps(hdc, LOGPIXELSY), 72);
		::ReleaseDC(NULL, hdc);
		lf.lfWeight = weight;
		lf.lfQuality = CLEARTYPE_QUALITY;
		strcpy(lf.lfFaceName, "Segoe UI");
		f.CreateFontIndirect(&lf);
	}

	void DarkTitleBar(HWND hWnd)
	{
		BOOL dark = TRUE;
		// Attribute 20 on Windows 10 20H1+ / 11; 19 on earlier Windows 10 builds.
		if(FAILED(DwmSetWindowAttribute(hWnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark))))
			DwmSetWindowAttribute(hWnd, 19, &dark, sizeof(dark));
	}
}

HBRUSH Theme::BgBrush()
{
	if(!g_bgBrush.GetSafeHandle())
		g_bgBrush.CreateSolidBrush(Bg);
	return (HBRUSH)g_bgBrush.GetSafeHandle();
}

HBRUSH Theme::PanelBrush()
{
	if(!g_panelBrush.GetSafeHandle())
		g_panelBrush.CreateSolidBrush(Panel);
	return (HBRUSH)g_panelBrush.GetSafeHandle();
}

CFont *Theme::UIFont()
{
	MakeFont(g_font, FW_NORMAL);
	return &g_font;
}

CFont *Theme::UIFontBold()
{
	MakeFont(g_fontBold, FW_SEMIBOLD);
	return &g_fontBold;
}

void Theme::InitApp()
{
	if(WindowsBuild() < 17763)
		return;
	HMODULE hUx = LoadLibraryExA("uxtheme.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
	if(!hUx)
		return;
	PFN_SetPreferredAppMode setMode = (PFN_SetPreferredAppMode)GetProcAddress(hUx, MAKEINTRESOURCEA(135));
	g_allowDarkForWindow = (PFN_AllowDarkModeForWindow)GetProcAddress(hUx, MAKEINTRESOURCEA(133));
	if(setMode)
		setMode(2);	// ForceDark (on 1809 this ordinal is AllowDarkModeForApp(TRUE))
}

void Theme::DarkWindow(HWND hWnd, LPCWSTR themeClass)
{
	if(g_allowDarkForWindow)
		g_allowDarkForWindow(hWnd, TRUE);
	SetWindowTheme(hWnd, themeClass, NULL);
}

void Theme::ApplyToDialog(CWnd *dlg)
{
	DarkTitleBar(dlg->GetSafeHwnd());

	for(CWnd *child = dlg->GetWindow(GW_CHILD); child; child = child->GetNextWindow()) {
		HWND h = child->GetSafeHwnd();
		char cls[64] = { 0 };
		::GetClassNameA(h, cls, sizeof(cls));
		LONG style = ::GetWindowLong(h, GWL_STYLE);

		if(_stricmp(cls, "Button") == 0) {
			LONG type = style & BS_TYPEMASK;
			if(type == BS_PUSHBUTTON || type == BS_DEFPUSHBUTTON || type == BS_OWNERDRAW) {
				CWnd *perm = CWnd::FromHandlePermanent(h);
				WinMTRDarkButton *b = perm ? dynamic_cast<WinMTRDarkButton *>(perm) : NULL;
				if(!perm) {
					b = new WinMTRDarkButton;
					b->m_autoDelete = true;
					b->SubclassWindow(h);
				}
				if(b) {
					if(type == BS_DEFPUSHBUTTON)
						b->m_primary = true;
					b->SetButtonStyle(BS_OWNERDRAW, TRUE);
				}
			} else if(type == BS_GROUPBOX) {
				char text[8] = { 0 };
				::GetWindowTextA(h, text, sizeof(text));
				if(text[0] == '\0')
					::ShowWindow(h, SW_HIDE);		// purely decorative frame
				else
					SetWindowTheme(h, L"", L"");	// classic look honors our text color
			} else {
				SetWindowTheme(h, L"", L"");		// checkboxes/radios: same reason
			}
		}
		else if(_stricmp(cls, "ComboBox") == 0) {
			DarkWindow(h, L"DarkMode_CFD");
		}
		else if(_stricmp(cls, "Edit") == 0 || _stricmp(cls, "SysListView32") == 0) {
			DarkWindow(h, L"DarkMode_Explorer");
		}
		child->SetFont(UIFont(), FALSE);
	}
	dlg->Invalidate();
}

HBRUSH Theme::CtlColor(CDC *pDC, CWnd *pWnd, UINT nCtlColor)
{
	switch(nCtlColor) {
		case CTLCOLOR_EDIT:
		case CTLCOLOR_LISTBOX:
			pDC->SetTextColor(Text);
			pDC->SetBkColor(Panel);
			return PanelBrush();
		case CTLCOLOR_STATIC: {
			// read-only edits arrive here too: give them the input background
			char cls[16] = { 0 };
			if(pWnd)
				::GetClassNameA(pWnd->GetSafeHwnd(), cls, sizeof(cls));
			if(_stricmp(cls, "Edit") == 0) {
				pDC->SetTextColor(Text);
				pDC->SetBkColor(Panel);
				return PanelBrush();
			}
			pDC->SetTextColor(Text);
			pDC->SetBkColor(Bg);
			return BgBrush();
		}
		default:
			pDC->SetTextColor(Text);
			pDC->SetBkColor(Bg);
			return BgBrush();
	}
}


//*****************************************************************************
// WinMTRDarkButton
//*****************************************************************************
BEGIN_MESSAGE_MAP(WinMTRDarkButton, CButton)
	ON_WM_MOUSEMOVE()
	ON_WM_MOUSELEAVE()
	ON_WM_LBUTTONDBLCLK()
END_MESSAGE_MAP()

LRESULT WinMTRDarkButton::WindowProc(UINT message, WPARAM wParam, LPARAM lParam)
{
	// The dialog manager toggles BS_DEFPUSHBUTTON on focus changes; that
	// would switch an owner-drawn button back to a stock one. Keep it ours.
	if(message == BM_SETSTYLE && (::GetWindowLong(m_hWnd, GWL_STYLE) & BS_TYPEMASK) == BS_OWNERDRAW)
		wParam = (wParam & ~BS_TYPEMASK) | BS_OWNERDRAW;
	return CButton::WindowProc(message, wParam, lParam);
}

void WinMTRDarkButton::DrawItem(LPDRAWITEMSTRUCT lpDIS)
{
	CDC *pDC = CDC::FromHandle(lpDIS->hDC);
	CRect rc(lpDIS->rcItem);
	UINT state = lpDIS->itemState;
	bool disabled = (state & ODS_DISABLED) != 0;
	bool pressed = (state & ODS_SELECTED) != 0;

	COLORREF fill, border = Theme::Border, text = Theme::Text;
	if(disabled) {
		fill = Theme::Panel;
		text = Theme::TextDim;
	} else if(m_primary) {
		fill = pressed ? Theme::AccentFill : (m_hover ? Theme::Accent : Theme::AccentDark);
		border = Theme::Accent;
	} else {
		fill = pressed ? Theme::ButtonDown : (m_hover ? Theme::ButtonHover : Theme::Button);
	}
	if((state & ODS_FOCUS) && !disabled)
		border = Theme::Accent;

	pDC->FillSolidRect(rc, Theme::Bg);
	CBrush brush(fill);
	CPen pen(PS_SOLID, 1, border);
	CBrush *oldBrush = pDC->SelectObject(&brush);
	CPen *oldPen = pDC->SelectObject(&pen);
	pDC->RoundRect(rc, CPoint(6, 6));
	pDC->SelectObject(oldBrush);
	pDC->SelectObject(oldPen);

	CString label;
	GetWindowText(label);
	CFont *oldFont = pDC->SelectObject(Theme::UIFont());
	pDC->SetBkMode(TRANSPARENT);
	pDC->SetTextColor(text);
	if(pressed)
		rc.OffsetRect(0, 1);
	UINT fmt = DT_CENTER | DT_VCENTER | DT_SINGLELINE;
	if(state & ODS_NOACCEL)
		fmt |= DT_HIDEPREFIX;
	pDC->DrawText(label, rc, fmt);
	pDC->SelectObject(oldFont);
}

void WinMTRDarkButton::OnMouseMove(UINT nFlags, CPoint point)
{
	if(!m_tracking) {
		TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, m_hWnd, 0 };
		m_tracking = TrackMouseEvent(&tme) != FALSE;
	}
	if(!m_hover) {
		m_hover = true;
		Invalidate(FALSE);
	}
	CButton::OnMouseMove(nFlags, point);
}

void WinMTRDarkButton::OnMouseLeave()
{
	m_tracking = false;
	m_hover = false;
	Invalidate(FALSE);
	CButton::OnMouseLeave();
}

void WinMTRDarkButton::OnLButtonDblClk(UINT nFlags, CPoint point)
{
	// Owner-drawn buttons turn a fast second click into a double-click;
	// treat it as a normal press so rapid clicks are not lost.
	SendMessage(WM_LBUTTONDOWN, nFlags, MAKELPARAM(point.x, point.y));
}

void WinMTRDarkButton::PostNcDestroy()
{
	CButton::PostNcDestroy();
	if(m_autoDelete)
		delete this;
}


//*****************************************************************************
// WinMTRDarkHeader
//*****************************************************************************
BEGIN_MESSAGE_MAP(WinMTRDarkHeader, CHeaderCtrl)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
END_MESSAGE_MAP()

BOOL WinMTRDarkHeader::OnEraseBkgnd(CDC *pDC)
{
	return TRUE;
}

void WinMTRDarkHeader::OnPaint()
{
	CPaintDC dc(this);
	CRect client;
	GetClientRect(&client);

	CDC mem;
	mem.CreateCompatibleDC(&dc);
	CBitmap bmp;
	bmp.CreateCompatibleBitmap(&dc, client.Width(), client.Height());
	CBitmap *oldBmp = mem.SelectObject(&bmp);

	mem.FillSolidRect(client, Theme::Header);
	mem.SetBkMode(TRANSPARENT);
	mem.SetTextColor(Theme::Text);
	CFont *oldFont = mem.SelectObject(Theme::UIFontBold());

	CPen pen(PS_SOLID, 1, Theme::Border);
	CPen *oldPen = mem.SelectObject(&pen);

	int count = GetItemCount();
	for(int i = 0; i < count; i++) {
		CRect rc;
		GetItemRect(i, &rc);

		char text[64] = { 0 };
		HDITEM hdi = { 0 };
		hdi.mask = HDI_TEXT | HDI_FORMAT;
		hdi.pszText = text;
		hdi.cchTextMax = sizeof(text);
		GetItem(i, &hdi);

		CRect trc(rc);
		trc.DeflateRect(6, 0);
		UINT fmt = DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX;
		fmt |= (hdi.fmt & HDF_RIGHT) ? DT_RIGHT : ((hdi.fmt & HDF_CENTER) ? DT_CENTER : DT_LEFT);
		mem.DrawText(text, -1, trc, fmt);

		mem.MoveTo(rc.right - 1, rc.top + 4);
		mem.LineTo(rc.right - 1, rc.bottom - 4);
	}
	mem.MoveTo(client.left, client.bottom - 1);
	mem.LineTo(client.right, client.bottom - 1);

	dc.BitBlt(0, 0, client.Width(), client.Height(), &mem, 0, 0, SRCCOPY);

	mem.SelectObject(oldPen);
	mem.SelectObject(oldFont);
	mem.SelectObject(oldBmp);
}
