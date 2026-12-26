//*****************************************************************************
// FILE:            WinMTRTheme.h
//
// DESCRIPTION:
//   Dark theme for WinMTR+: palette, brushes, fonts, owner-drawn buttons,
//   a dark list header, and helpers that apply the theme to any dialog.
//
//*****************************************************************************

#ifndef WINMTRTHEME_H_
#define WINMTRTHEME_H_

namespace Theme {
	// Palette
	const COLORREF Bg			= RGB(32, 32, 32);		// window background
	const COLORREF Panel		= RGB(40, 40, 40);		// inputs, list, graphs
	const COLORREF PanelAlt		= RGB(46, 46, 46);		// list striping
	const COLORREF Header		= RGB(52, 52, 52);
	const COLORREF Border		= RGB(70, 70, 70);
	const COLORREF Grid			= RGB(58, 58, 58);
	const COLORREF Text			= RGB(232, 232, 232);
	const COLORREF TextDim		= RGB(150, 150, 150);
	const COLORREF Accent		= RGB(76, 160, 255);
	const COLORREF AccentDark	= RGB(0, 95, 184);
	const COLORREF AccentFill	= RGB(28, 58, 92);
	const COLORREF Good			= RGB(80, 200, 120);
	const COLORREF Warn			= RGB(255, 170, 60);
	const COLORREF Bad			= RGB(255, 95, 95);
	const COLORREF Button		= RGB(58, 58, 58);
	const COLORREF ButtonHover	= RGB(72, 72, 72);
	const COLORREF ButtonDown	= RGB(44, 44, 44);

	HBRUSH BgBrush();
	HBRUSH PanelBrush();
	CFont *UIFont();		// Segoe UI, normal
	CFont *UIFontBold();	// Segoe UI, semibold

	// Opt the process into dark scrollbars/menus (Windows 10 1809+). Call once at start-up.
	void InitApp();

	// Dark title bar, dark buttons, dark inputs, hide decorative group boxes.
	void ApplyToDialog(CWnd *dlg);

	// Call from a dialog's OnCtlColor.
	HBRUSH CtlColor(CDC *pDC, CWnd *pWnd, UINT nCtlColor);

	// Allow dark mode for one window and set its visual-style class.
	void DarkWindow(HWND hWnd, LPCWSTR themeClass);
}


//*****************************************************************************
// CLASS:  WinMTRDarkButton - owner-drawn flat button with hover state
//*****************************************************************************
class WinMTRDarkButton : public CButton
{
public:
	WinMTRDarkButton() : m_hover(false), m_tracking(false), m_autoDelete(false), m_primary(false) {}

	bool m_autoDelete;	// delete this object when the window is destroyed
	bool m_primary;		// draw with the accent color

	virtual void DrawItem(LPDRAWITEMSTRUCT lpDIS);

protected:
	bool m_hover;
	bool m_tracking;

	virtual LRESULT WindowProc(UINT message, WPARAM wParam, LPARAM lParam);
	virtual void PostNcDestroy();
	afx_msg void OnMouseMove(UINT nFlags, CPoint point);
	afx_msg void OnMouseLeave();
	afx_msg void OnLButtonDblClk(UINT nFlags, CPoint point);
	DECLARE_MESSAGE_MAP()
};


//*****************************************************************************
// CLASS:  WinMTRDarkHeader - list-view header painted in the dark palette
//*****************************************************************************
class WinMTRDarkHeader : public CHeaderCtrl
{
protected:
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC *pDC);
	DECLARE_MESSAGE_MAP()
};

#endif // WINMTRTHEME_H_
