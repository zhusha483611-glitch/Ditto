// OptionsSheet.cpp : implementation file
//

#include "stdafx.h"
#include "CP_Main.h"
#include "OptionsSheet.h"
#include "OptionsKeyBoard.h"
#include "OptionsGeneral.h"
#include "OptionsQuickPaste.h"
#include "OptionsStats.h"
#include "OptionsTypes.h"
#include "About.h"
#include "OptionFriends.h"
#include "OptionsCopyBuffers.h"
#include "Misc.h"
#include "QuickPasteKeyboard.h"
#include "Fonts.h"
#include "DwmTheme.h"
#include "DPI.h"
#include "OptionsLayoutMath.h"
#include "FluentDialog.h"
#include "ThemeRefreshPolicy.h"
#include "FluentOptionSubclass.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static char THIS_FILE[] = __FILE__;
#endif 


/////////////////////////////////////////////////////////////////////////////
// COptionsSheet

IMPLEMENT_DYNAMIC(COptionsSheet, CPropertySheet)

COptionsSheet::COptionsSheet(LPCTSTR pszCaption, CWnd* pParentWnd, UINT iSelectPage)
	:CPropertySheet(pszCaption, pParentWnd, iSelectPage)
{
	m_themeChanged = FALSE;
	m_pKeyBoardOptions = NULL;
	m_pGeneralOptions = NULL;

	m_pCopyBuffers = NULL;
	m_pStats = NULL;
	m_pTypes = NULL;
	m_pAbout = NULL;
	m_pFriends = NULL;

	m_pQuickPasteShortCuts = NULL;
	

	m_hWndParent = NULL;
	m_navWidth = 0;
	m_bNavCreated = false;
	m_bPageOriginValid = false;
	m_ptPageOrigin = CPoint(0, 0);
	ZeroMemory(m_bButtonBaseValid, sizeof(m_bButtonBaseValid));

	EnableStackedTabs(TRUE);

	m_pGeneralOptions = new COptionsGeneral;
	m_pKeyBoardOptions = new COptionsKeyBoard;
	m_pQuickPasteShortCuts = new CQuickPasteKeyboard;

	m_pCopyBuffers = new COptionsCopyBuffers;
	m_pStats = new COptionsStats;
	m_pTypes = new COptionsTypes;
	m_pAbout = new CAbout;

	AddPage(m_pGeneralOptions);
	AddPage(m_pTypes);
	AddPage(m_pKeyBoardOptions);
	AddPage(m_pCopyBuffers);

	AddPage(m_pQuickPasteShortCuts);
	if(CGetSetOptions::GetAllowFriends())
	{
		m_pFriends = new COptionFriends;
		AddPage(m_pFriends);
	}
	AddPage(m_pStats);
	AddPage(m_pAbout);

	
}

COptionsSheet::~COptionsSheet()
{
	delete m_pGeneralOptions;
	delete m_pKeyBoardOptions;
	delete m_pCopyBuffers;
	delete m_pStats;
	delete m_pTypes;
	delete m_pAbout;	
	delete m_pFriends;

	delete m_pQuickPasteShortCuts;	
}

#define IDC_NAV_LIST 0x37F

// IDOK / IDCANCEL / ID_APPLY_NOW, in m_rcButtonBase index order
static const int s_frameButtonIds[] = { IDOK, IDCANCEL, ID_APPLY_NOW };

BEGIN_MESSAGE_MAP(COptionsSheet, CPropertySheet)
	//{{AFX_MSG_MAP(COptionsSheet)
		// NOTE - the ClassWizard will add and remove mapping macros here.
	ON_WM_DESTROY()
	ON_WM_NCDESTROY()
	ON_WM_DRAWITEM()
	ON_WM_MEASUREITEM()
	ON_LBN_SELCHANGE(IDC_NAV_LIST, OnNavSelect)
	ON_WM_SIZE()
	ON_MESSAGE(WM_DPICHANGED, OnDpiChanged)
	ON_WM_CTLCOLOR()
	//ON_WM_CLOSE()
	//}}AFX_MSG_MAP
END_MESSAGE_MAP()

/////////////////////////////////////////////////////////////////////////////
// COptionsSheet message handlers

void COptionsSheet::OnDestroy()
{
	FluentOptionSubclass::Remove(m_hWnd);
	CPropertySheet::OnDestroy();
}

void COptionsSheet::SetNotifyWnd(HWND hWnd)
{
	m_hWndParent = hWnd;
}

BOOL COptionsSheet::OnInitDialog()
{
	m_bModeless = FALSE;
	m_nFlags |= WF_CONTINUEMODAL;

	HICON b = (HICON)LoadImage(AfxGetInstanceHandle(), MAKEINTRESOURCE(IDR_MAINFRAME), IMAGE_ICON, 64, 64, LR_SHARED);
	SetIcon(b, TRUE);

	BOOL bResult = CPropertySheet::OnInitDialog();

	SetWindowText(_T("Options"));

	theApp.m_Language.UpdateOptionsSheet(this);

	::ShowWindow(::GetDlgItem(m_hWnd, ID_APPLY_NOW), SW_HIDE);

	// left navigation shell instead of stacked tabs (plan section 5.6)
	CRect rcWindow;
	GetWindowRect(rcWindow);

	CDPI dpi;
	dpi.SetHwnd(m_hWnd);
	m_initialDpi = m_layoutDpi = dpi.GetDPI();
	m_navWidth = dpi.Scale(OptionsLayoutMath::kNavWidth);

	if (GetTabControl() != NULL)
	{
		GetTabControl()->ShowWindow(SW_HIDE);
	}

	// WS_TABSTOP: without it the new page selector cannot be reached with the
	// keyboard at all.
	m_nav.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_OWNERDRAWVARIABLE | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | LBS_HASSTRINGS,
		CRect(0, 0, m_navWidth, rcWindow.Height()), this, IDC_NAV_LIST);
	m_nav.SetFont(AppFonts::Inst().Get(Font_Body, dpi.GetDPI()));
	// The list only owner-draws its items, so the empty area below the last
	// one kept the system window colour -- a light strip under a dark sheet.
	m_navBg.DeleteObject();
	m_navBg.CreateSolidBrush(CGetSetOptions::m_Theme.GetTokenSnapshot().surfaceBase);
	m_bNavCreated = true;
	FillNavItems();

	// Record the sheet-native rects before the widening below shifts anything:
	// every WM_SIZE re-applies the nav offset and must position from this base
	// instead of the already-shifted current rect.
	RecordNativeLayout();

	// widen the sheet and push the pages right of the nav column
	SetWindowPos(NULL, 0, 0, rcWindow.Width() + m_navWidth, rcWindow.Height(),
		SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

	ShiftFrameButtons();

	ShiftPages();

	m_nav.SetCurSel(GetActiveIndex());
	FluentOptionSubclass::Install(m_hWnd);

	// fluent window chrome (no custom frame rework on the property sheet)
	DwmTheme::ApplyRoundedCorners(m_hWnd, true);
	DwmTheme::ApplyDarkCaption(m_hWnd, CGetSetOptions::m_Theme.GetTokenSnapshot().isDarkTheme);

	m_bModeless = TRUE;
	m_nFlags &= ~WF_CONTINUEMODAL;

	return bResult;
}

void COptionsSheet::FillNavItems()
{
	m_nav.ResetContent();

	// labels must match the AddPage order in the constructor
	CString csTitles[8];
	csTitles[0] = theApp.m_Language.GetString(_T("GeneralTitle"), _T("General"));
	csTitles[1] = theApp.m_Language.GetString(_T("SupportedTypesTitle"), _T("Supported Types"));
	csTitles[2] = theApp.m_Language.GetString(_T("KeyboardShortcutsTitle"), _T("Keyboard Shortcuts"));
	csTitles[3] = theApp.m_Language.GetString(_T("CopyBuffersTitle"), _T("Copy Buffers"));
	csTitles[4] = theApp.m_Language.GetString(_T("QuickPasteKeyboardTitle"), _T("Quick Paste Keyboard"));

	int index = 5;
	if (m_pFriends != NULL)
	{
		csTitles[index++] = theApp.m_Language.GetString(_T("FriendsTitle"), _T("Friends"));
	}
	csTitles[index++] = theApp.m_Language.GetString(_T("StatsTitle"), _T("Stats"));
	csTitles[index++] = theApp.m_Language.GetString(_T("AboutTitle"), _T("About Ditto"));

	for (int i = 0; i < index; i++)
	{
		m_nav.AddString(csTitles[i]);
	}
}

HBRUSH COptionsSheet::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	// The nav list only owner-draws its items, so the empty area below the
	// last one falls back to the system window colour -- a light strip under a
	// dark sheet. A list box background can only be set through its parent's
	// WM_CTLCOLORLISTBOX (CListBox has no SetBkColor and there is no
	// LB_SETBKGND message).
	if (m_bNavCreated && (nCtlColor == CTLCOLOR_DLG || (nCtlColor == CTLCOLOR_LISTBOX &&
		pWnd != NULL && pWnd->GetSafeHwnd() == m_nav.GetSafeHwnd())))
	{
		pDC->SetTextColor(CGetSetOptions::m_Theme.GetTokenSnapshot().textPrimary);
		pDC->SetBkColor(CGetSetOptions::m_Theme.GetTokenSnapshot().surfaceBase);
		if (m_navBg.GetSafeHandle() != NULL)
			return (HBRUSH)m_navBg.GetSafeHandle();
	}

	return CPropertySheet::OnCtlColor(pDC, pWnd, nCtlColor);
}

void COptionsSheet::RefreshThemeColors()
{
	if (m_bNavCreated == false || GetSafeHwnd() == NULL)
		return;

	m_navBg.DeleteObject();
	m_navBg.CreateSolidBrush(CGetSetOptions::m_Theme.GetTokenSnapshot().surfaceBase);

	DwmTheme::ApplyDarkCaption(m_hWnd, CGetSetOptions::m_Theme.GetTokenSnapshot().isDarkTheme);
	if (m_nav.GetSafeHwnd() != NULL)
		m_nav.SetFont(AppFonts::Inst().Get(Font_Body, CDPI(m_hWnd).GetDPI()));

	ditto::theme::ThemeRefreshPolicy::ForEachFluentPage(GetPageCount(),
		[this](std::size_t index) { return GetPage(static_cast<int>(index)); },
		[](CPropertyPage* page) { return page->GetSafeHwnd() && page->IsKindOf(RUNTIME_CLASS(CFluentPropertyPage)); },
		[](CPropertyPage* pPage) { ((CFluentPropertyPage*)pPage)->RefreshThemeColors(); });

	RedrawWindow(NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_FRAME);
}

void COptionsSheet::LayoutNav(int cx, int cy)
{
	if (m_bNavCreated == false)
		return;

	m_nav.MoveWindow(0, 0, m_navWidth, cy);
}

// The nav offset is re-applied by every WM_SIZE (the widening SetWindowPos
// fires one, OnInitDialog makes two more explicit calls, and each later resize
// another). Positioning from the current rect therefore accumulates one nav
// width per call and slides the pages and buttons off the window, so both
// shifts position from the pre-widening rects captured here. All pages share
// one top-left and the active page is the only one with a hwnd at this point;
// pages created later are laid out by the system at that same origin. Must run
// before the widening SetWindowPos in OnInitDialog.
void COptionsSheet::RecordNativeLayout()
{
	CWnd* pPage = GetActivePage();
	if (pPage != NULL && pPage->GetSafeHwnd() != NULL)
	{
		CRect rcPage;
		if (::GetWindowRect(pPage->GetSafeHwnd(), &rcPage))
		{
			ScreenToClient(rcPage);
			m_ptPageOrigin = rcPage.TopLeft();
			m_bPageOriginValid = true;
		}
	}

	for (int i = 0; i < (int)(sizeof(s_frameButtonIds) / sizeof(s_frameButtonIds[0])); i++)
	{
		CWnd* pButton = GetDlgItem(s_frameButtonIds[i]);
		if (pButton == NULL || pButton->GetSafeHwnd() == NULL)
			continue;

		CRect rc;
		if (::GetWindowRect(pButton->GetSafeHwnd(), &rc) == FALSE)
			continue;

		ScreenToClient(rc);
		m_rcButtonBase[i] = rc;
		m_bButtonBaseValid[i] = true;
	}
}

void COptionsSheet::ShiftFrameButtons()
{
	// CPropertySheet positioned IDOK / IDCANCEL / ID_APPLY_NOW for the original
	// client width. Widening the window by m_navWidth leaves them where they
	// were, i.e. overlapping the shifted page instead of hugging the new right
	// edge.
	if (m_bNavCreated == false)
		return;

	for (int i = 0; i < (int)(sizeof(s_frameButtonIds) / sizeof(s_frameButtonIds[0])); i++)
	{
		if (m_bButtonBaseValid[i] == false)
			continue;

		CWnd* pButton = GetDlgItem(s_frameButtonIds[i]);
		if (pButton == NULL || pButton->GetSafeHwnd() == NULL)
			continue;

		const CRect& base = m_rcButtonBase[i];
		const auto rect = OptionsLayoutMath::ControlRect({ static_cast<int>(base.left),
			static_cast<int>(base.top), static_cast<int>(base.right), static_cast<int>(base.bottom) },
			m_initialDpi, m_layoutDpi);
		pButton->MoveWindow(rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top);
	}
}

void COptionsSheet::ShiftPages()
{
	if (m_bPageOriginValid == false)
		return;

	int pageCount = (int)GetPageCount();

	for (int i = 0; i < pageCount; i++)
	{
		CPropertyPage* pPage = GetPage(i);
		if (pPage == NULL || pPage->GetSafeHwnd() == NULL)
			continue; // pages are created lazily; an untouched page has no hwnd yet

		CRect rcPage(0, 0, 0, 0);
		if (::GetWindowRect(pPage->GetSafeHwnd(), &rcPage) == FALSE)
			continue;

		ScreenToClient(rcPage);
		// x is absolute (recorded origin + nav width), never relative to the
		// current rect -- OnSize re-runs this on every resize.
		int x = OptionsLayoutMath::ScaleValue(m_ptPageOrigin.x, m_layoutDpi, m_initialDpi);
		pPage->MoveWindow(x + m_navWidth, rcPage.top, rcPage.Width(), rcPage.Height());
	}
}

void COptionsSheet::OnNavSelect()
{
	int sel = m_nav.GetCurSel();
	if (sel >= 0 && sel < (int)GetPageCount() && sel != GetActiveIndex())
	{
		SetActivePage(sel);
		// A page selected for the first time gets its hwnd inside
		// SetActivePage, so no earlier ShiftPages call can have covered it and
		// it would sit at the sheet-native x, under the nav column.
		ShiftPages();
	}
}

void COptionsSheet::OnMeasureItem(int nIDCtl, LPMEASUREITEMSTRUCT lpMeasureItemStruct)
{
	if (lpMeasureItemStruct->CtlType == ODT_LISTBOX)
	{
		CDPI dpi;
		dpi.SetHwnd(m_hWnd);
		lpMeasureItemStruct->itemHeight = dpi.Scale(34);
	}
}

void COptionsSheet::OnDrawItem(int nIDCtl, LPDRAWITEMSTRUCT lpDrawItemStruct)
{
	if (lpDrawItemStruct == NULL ||
		lpDrawItemStruct->CtlType != ODT_LISTBOX ||
		lpDrawItemStruct->hwndItem != m_nav.GetSafeHwnd())
	{
		CPropertySheet::OnDrawItem(nIDCtl, lpDrawItemStruct);
		return;
	}

	CDC* pDC = CDC::FromHandle(lpDrawItemStruct->hDC);
	CRect rc(lpDrawItemStruct->rcItem);
	const auto& theme = CGetSetOptions::m_Theme.GetTokenSnapshot();

	bool bSelected = (lpDrawItemStruct->itemState & ODS_SELECTED) != 0;
	bool bFocused = (lpDrawItemStruct->itemState & ODS_FOCUS) != 0;

	// the nav column paints as one surface; the full-width item background
	// plus the active accent bar read as a single selection pill
	pDC->FillSolidRect(rc, bSelected ? theme.accentSubtle : theme.surfaceBase);

	if (bSelected)
	{
		CRect rcBar(rc.left + 4, rc.top + 6, rc.left + 7, rc.bottom - 6);
		pDC->FillSolidRect(rcBar, theme.accentDefault);
	}

	CString csText;
	m_nav.GetText(lpDrawItemStruct->itemID, csText);

	CDPI dpi;
	dpi.SetHwnd(lpDrawItemStruct->hwndItem);

	pDC->SetBkMode(TRANSPARENT);
	pDC->SetTextColor(bSelected ? theme.textPrimary : theme.textSecondary);
	CFont* pOld = pDC->SelectObject(AppFonts::Inst().Get(bSelected ? Font_BodyStrong : Font_Body, dpi.GetDPI()));
	// Same inset as the CSidebar rows: without it the label sits flush against
	// the window edge and runs over the accent bar drawn at rc.left + 4.
	CRect rcText(rc);
	rcText.left += dpi.Scale(12);
	pDC->DrawText(csText, rcText, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
	pDC->SelectObject(pOld);

	if (bFocused)
	{
		// keyboard focus ring on the nav entry
		CRect rcFocus(rc);
		rcFocus.DeflateRect(2, 2, 2, 2);
		CPen pen(PS_SOLID, 1, theme.accentDefault);
		CPen* pOldPen = pDC->SelectObject(&pen);
		pDC->SelectStockObject(NULL_BRUSH);
		pDC->Rectangle(rcFocus);
		pDC->SelectObject(pOldPen);
	}
}

LRESULT COptionsSheet::OnDpiChanged(WPARAM wParam, LPARAM)
{
	if (!m_bNavCreated || !HIWORD(wParam))
		return Default();
	// 系统布局期间同步触发的 WM_SIZE 也要使用新 DPI。
	m_layoutDpi = HIWORD(wParam);
	m_navWidth = OptionsLayoutMath::ScaleValue(OptionsLayoutMath::kNavWidth, m_layoutDpi);
	const LRESULT result = Default();
	m_nav.SetFont(AppFonts::Inst().Get(Font_Body, m_layoutDpi));
	const int rowHeight = OptionsLayoutMath::ScaleValue(34, m_layoutDpi);
	for (int i = 0; i < m_nav.GetCount(); ++i)
		m_nav.SetItemHeight(i, rowHeight);
	CRect client;
	GetClientRect(client);
	LayoutNav(client.Width(), client.Height());
	ShiftFrameButtons();
	ShiftPages();
	return result;
}

void COptionsSheet::OnSize(UINT nType, int cx, int cy)
{
	CPropertySheet::OnSize(nType, cx, cy);
	LayoutNav(cx, cy);

	// CPropertySheet::OnSize re-lays out the pages from the left edge against
	// the (now hidden) tab control, so any resize after init would slide the
	// page back under the nav column. Re-apply the offset.
	if (m_bNavCreated)
	{
		ShiftFrameButtons();
		ShiftPages();
	}
}

void COptionsSheet::OnNcDestroy()
{
	CPropertySheet::OnNcDestroy();
	::PostMessage(m_hWndParent, WM_OPTIONS_CLOSED, m_themeChanged, m_themePreviewed);
}
