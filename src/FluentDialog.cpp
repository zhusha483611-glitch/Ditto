#include "stdafx.h"
#include "FluentDialog.h"
#include "Fonts.h"
#include "Options.h"
#include "ThemeRefreshPolicy.h"
#include "FluentOptionPaint.h"
#include "DwmTheme.h"
#include "DPI.h"

void FluentDialogTheme::Refresh(CWnd& window)
{
	const auto& theme = CGetSetOptions::m_Theme.GetTokenSnapshot();
	if (ditto::theme::ThemeRefreshPolicy::NeedsBrushRefresh(background.GetSafeHandle() && control.GetSafeHandle(),
		base, elevated, theme.surfaceBase, theme.surfaceElevated))
	{
		CBrush nextBackground, nextControl;
		if (nextBackground.CreateSolidBrush(theme.surfaceBase) && nextControl.CreateSolidBrush(theme.surfaceElevated))
		{
			background.DeleteObject();
			control.DeleteObject();
			background.Attach(nextBackground.Detach());
			control.Attach(nextControl.Detach());
			base = theme.surfaceBase;
			elevated = theme.surfaceElevated;
		}
	}
	const UINT dpi = CDPI(window.m_hWnd).GetDPI();
	CFont* font = AppFonts::Inst().Get(Font_Body, dpi);
	if (font && (HFONT)font->GetSafeHandle() != body)
	{
		body = (HFONT)font->GetSafeHandle();
		AppFonts::ApplyToChildren(&window, dpi);
	}
	const auto metrics = FluentOptionPaint::GetMetrics(window.m_hWnd);
	FluentOptionSubclass::RefreshControls(window.m_hWnd, theme.surfaceElevated, theme.textPrimary,
		CGetSetOptions::m_Theme.GroupTreeBG(), CGetSetOptions::m_Theme.GroupTreeText(),
		metrics.rowH, metrics.comboH);
	window.RedrawWindow(NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

HBRUSH FluentDialogTheme::ControlColor(CDC* dc, CWnd* child, UINT type)
{
	const auto& theme = CGetSetOptions::m_Theme.GetTokenSnapshot();
	if (type == CTLCOLOR_DLG)
		return (HBRUSH)background.GetSafeHandle();
	if (type != CTLCOLOR_STATIC && type != CTLCOLOR_LISTBOX && type != CTLCOLOR_EDIT)
		return NULL;
	dc->SetTextColor(child && !child->IsWindowEnabled() ? theme.textDisabled : theme.textPrimary);
	if (type == CTLCOLOR_STATIC)
	{
		// 禁用或只读的编辑框也会发送 WM_CTLCOLORSTATIC。
		wchar_t name[16]{};
		if (child)
			::GetClassNameW(child->m_hWnd, name, _countof(name));
		if (_wcsicmp(name, L"Edit") != 0)
		{
			dc->SetBkMode(TRANSPARENT);
			return (HBRUSH)background.GetSafeHandle();
		}
	}
	dc->SetBkColor(theme.surfaceElevated);
	return (HBRUSH)control.GetSafeHandle();
}

// ------------------------------------------------------------------
// CFluentDialog

CFluentDialog::CFluentDialog()
	: CDialog()
	, m_pResizer(NULL)
	, m_bRescaling(false)
{
}

CFluentDialog::CFluentDialog(UINT nIDTemplate, CWnd* pParentWnd)
	: CDialog(nIDTemplate, pParentWnd)
	, m_pResizer(NULL)
	, m_bRescaling(false)
{
}

CFluentDialog::CFluentDialog(LPCTSTR lpszTemplateName, CWnd* pParentWnd)
	: CDialog(lpszTemplateName, pParentWnd)
	, m_pResizer(NULL)
	, m_bRescaling(false)
{
}

IMPLEMENT_DYNAMIC(CFluentDialog, CDialog)

BEGIN_MESSAGE_MAP(CFluentDialog, CDialog)
	ON_WM_DESTROY()
	ON_WM_DRAWITEM()
	ON_WM_MEASUREITEM()
	ON_WM_ERASEBKGND()
	ON_WM_CTLCOLOR()
	ON_WM_SIZE()
	ON_MESSAGE(WM_DPICHANGED, OnDpiChanged)
END_MESSAGE_MAP()

BOOL CFluentDialog::OnInitDialog()
{
	BOOL result = CDialog::OnInitDialog();
	WireFluentButtons();
	FluentOptionSubclass::Install(m_hWnd);
	RefreshThemeColors();
	return result;
}

// The plan's uniform dialog action (section 5.7): the template's standard
// OK / Cancel buttons become the fluent owner-draw variants. Controls a
// derived dialog already owns are skipped, which covers DDX_Control -- the
// contract for a derived dialog wanting its own OK/Cancel object is to bind
// it via DDX_Control (runs inside the CDialog::OnInitDialog chain, before
// this point). SubclassDlgItem-ing IDOK/IDCANCEL *after* the base call would
// double-attach and trip CWnd::Attach's assert.
void CFluentDialog::WireFluentButtons()
{
	struct Wiring
	{
		CFluentButton& button;
		UINT id;
		CFluentButton::Style style;
	};

	const Wiring wirings[] =
	{
		{ m_btnOk,		IDOK,		CFluentButton::Style_Accent },
		{ m_btnCancel,	IDCANCEL,	CFluentButton::Style_Secondary },
	};

	for (const Wiring& wiring : wirings)
	{
		HWND hwnd = ::GetDlgItem(GetSafeHwnd(), wiring.id);
		if (hwnd == NULL || CWnd::FromHandlePermanent(hwnd) != NULL)
			continue;

		if (wiring.button.SubclassDlgItem(wiring.id, this))
			wiring.button.SetStyle(wiring.style);
	}
}

void CFluentDialog::OnDestroy()
{
	FluentOptionSubclass::Remove(m_hWnd);
	m_colors.body = NULL;
	CDialog::OnDestroy();
}

void CFluentDialog::OnDrawItem(int id, LPDRAWITEMSTRUCT item)
{
	if (!FluentOptionSubclass::DrawItem(item))
		CDialog::OnDrawItem(id, item);
}

void CFluentDialog::OnMeasureItem(int id, LPMEASUREITEMSTRUCT item)
{
	if (item->CtlType == ODT_COMBOBOX)
		item->itemHeight = CDPI(m_hWnd).Scale(16);
	else
		CDialog::OnMeasureItem(id, item);
}

void CFluentDialog::RefreshThemeColors()
{
	DwmTheme::ApplyDarkCaption(m_hWnd, CGetSetOptions::m_Theme.GetTokenSnapshot().isDarkTheme);
	m_colors.Refresh(*this);
}

BOOL CFluentDialog::OnEraseBkgnd(CDC* pDC)
{
	if (m_colors.background.GetSafeHandle() != NULL)
	{
		CRect rcClient;
		GetClientRect(rcClient);
		pDC->FillRect(rcClient, &m_colors.background);
		return TRUE;
	}

	return CDialog::OnEraseBkgnd(pDC);
}

HBRUSH CFluentDialog::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	if (HBRUSH brush = m_colors.ControlColor(pDC, pWnd, nCtlColor))
		return brush;
	return CDialog::OnCtlColor(pDC, pWnd, nCtlColor);
}

void CFluentDialog::OnSize(UINT nType, int cx, int cy)
{
	CDialog::OnSize(nType, cx, cy);

	if (m_pResizer != NULL && nType != SIZE_MINIMIZED)
		m_pResizer->MoveControls(CSize(cx, cy));
}

LRESULT CFluentDialog::OnDpiChanged(WPARAM, LPARAM lParam)
{
	RECT* pSuggested = (RECT*)lParam;
	if (pSuggested == NULL)
		return 0;

	CRect rcOldClient;
	GetClientRect(rcOldClient);

	// SetWindowPos dispatches WM_SIZE synchronously, which runs the derived
	// OnSize and its own CDialogResizer pass; RescaleChildren below then scales
	// every child proportionally. Two passes for one dpi change displaces or
	// double-grows anchored and stretched controls, so flag the rescale and let
	// derived handlers skip their own.
	m_bRescaling = true;

	SetWindowPos(NULL, pSuggested->left, pSuggested->top,
		pSuggested->right - pSuggested->left, pSuggested->bottom - pSuggested->top,
		SWP_NOZORDER | SWP_NOACTIVATE);

	CRect rcNewClient;
	GetClientRect(rcNewClient);
	RescaleChildren(rcOldClient, rcNewClient);

	RefreshThemeColors();

	m_bRescaling = false;

	return 0;
}

void CFluentDialog::RescaleChildren(const CRect& rcOldClient, const CRect& rcNewClient)
{
	int oldWidth = max(1, rcOldClient.Width());
	int oldHeight = max(1, rcOldClient.Height());

	for (CWnd* pChild = GetWindow(GW_CHILD); pChild != NULL; pChild = pChild->GetNextWindow())
	{
		CRect rc;
		pChild->GetWindowRect(rc);
		ScreenToClient(rc);

		CRect rcScaled;
		rcScaled.left = rcNewClient.left + MulDiv(rc.left - rcOldClient.left, rcNewClient.Width(), oldWidth);
		rcScaled.top = rcNewClient.top + MulDiv(rc.top - rcOldClient.top, rcNewClient.Height(), oldHeight);
		rcScaled.right = rcNewClient.left + MulDiv(rc.right - rcOldClient.left, rcNewClient.Width(), oldWidth);
		rcScaled.bottom = rcNewClient.top + MulDiv(rc.bottom - rcOldClient.top, rcNewClient.Height(), oldHeight);

		pChild->MoveWindow(rcScaled);
	}

	if (m_pResizer != NULL)
		m_pResizer->MoveControls(CSize(rcNewClient.Width(), rcNewClient.Height()));
}

// ------------------------------------------------------------------
// CFluentPropertyPage

CFluentPropertyPage::CFluentPropertyPage()
	: CPropertyPage()
	, m_bRescaling(false)
{
}

CFluentPropertyPage::CFluentPropertyPage(UINT nIDTemplate, UINT nIDCaption, DWORD dwSize)
	: CPropertyPage(nIDTemplate, nIDCaption, dwSize)
	, m_bRescaling(false)
{
}

IMPLEMENT_DYNAMIC(CFluentPropertyPage, CPropertyPage)

BEGIN_MESSAGE_MAP(CFluentPropertyPage, CPropertyPage)
	ON_WM_DESTROY()
	ON_WM_DRAWITEM()
	ON_WM_MEASUREITEM()
	ON_MESSAGE(WM_DPICHANGED_AFTERPARENT, OnDpiChangedAfterParent)
	ON_WM_ERASEBKGND()
	ON_WM_CTLCOLOR()
	ON_MESSAGE(WM_DPICHANGED, OnDpiChanged)
END_MESSAGE_MAP()

BOOL CFluentPropertyPage::OnInitDialog()
{
	BOOL result = CPropertyPage::OnInitDialog();
	FluentOptionSubclass::Install(m_hWnd);
	RefreshThemeColors();
	return result;
}

void CFluentPropertyPage::OnDestroy()
{
	FluentOptionSubclass::Remove(m_hWnd);
	m_colors.body = NULL;
	CPropertyPage::OnDestroy();
}

void CFluentPropertyPage::OnDrawItem(int id, LPDRAWITEMSTRUCT item)
{
	if (!FluentOptionSubclass::DrawItem(item))
		CPropertyPage::OnDrawItem(id, item);
}

void CFluentPropertyPage::OnMeasureItem(int id, LPMEASUREITEMSTRUCT item)
{
	if (item->CtlType == ODT_COMBOBOX)
		item->itemHeight = CDPI(m_hWnd).Scale(16);
	else
		CPropertyPage::OnMeasureItem(id, item);
}

LRESULT CFluentPropertyPage::OnDpiChangedAfterParent(WPARAM, LPARAM)
{
	const LRESULT result = Default();
	RefreshThemeColors();
	return result;
}

void CFluentPropertyPage::RefreshThemeColors()
{
	m_colors.Refresh(*this);
}

BOOL CFluentPropertyPage::OnEraseBkgnd(CDC* pDC)
{
	if (m_colors.background.GetSafeHandle() != NULL)
	{
		CRect rcClient;
		GetClientRect(rcClient);
		pDC->FillRect(rcClient, &m_colors.background);
		return TRUE;
	}

	return CPropertyPage::OnEraseBkgnd(pDC);
}

HBRUSH CFluentPropertyPage::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	if (HBRUSH brush = m_colors.ControlColor(pDC, pWnd, nCtlColor))
		return brush;
	return CPropertyPage::OnCtlColor(pDC, pWnd, nCtlColor);
}

LRESULT CFluentPropertyPage::OnDpiChanged(WPARAM, LPARAM lParam)
{
	RECT* pSuggested = (RECT*)lParam;
	if (pSuggested == NULL)
		return 0;

	CRect rcOldClient;
	GetClientRect(rcOldClient);

	m_bRescaling = true;

	SetWindowPos(NULL, pSuggested->left, pSuggested->top,
		pSuggested->right - pSuggested->left, pSuggested->bottom - pSuggested->top,
		SWP_NOZORDER | SWP_NOACTIVATE);

	CRect rcNewClient;
	GetClientRect(rcNewClient);
	RescaleChildren(rcOldClient, rcNewClient);

	RefreshThemeColors();

	m_bRescaling = false;

	return 0;
}

void CFluentPropertyPage::RescaleChildren(const CRect& rcOldClient, const CRect& rcNewClient)
{
	int oldWidth = max(1, rcOldClient.Width());
	int oldHeight = max(1, rcOldClient.Height());

	for (CWnd* pChild = GetWindow(GW_CHILD); pChild != NULL; pChild = pChild->GetNextWindow())
	{
		CRect rc;
		pChild->GetWindowRect(rc);
		ScreenToClient(rc);

		CRect rcScaled;
		rcScaled.left = rcNewClient.left + MulDiv(rc.left - rcOldClient.left, rcNewClient.Width(), oldWidth);
		rcScaled.top = rcNewClient.top + MulDiv(rc.top - rcOldClient.top, rcNewClient.Height(), oldHeight);
		rcScaled.right = rcNewClient.left + MulDiv(rc.right - rcOldClient.left, rcNewClient.Width(), oldWidth);
		rcScaled.bottom = rcNewClient.top + MulDiv(rc.bottom - rcOldClient.top, rcNewClient.Height(), oldHeight);

		pChild->MoveWindow(rcScaled);
	}
}
