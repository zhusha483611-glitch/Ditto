#include "FluentOptionSubclass.h"
#include <commctrl.h>
#include <iterator>
#include <memory>

namespace
{
constexpr UINT_PTR kSubclassId = 1;

int ComboFieldHeight(HWND combo, int minimum)
{
	HDC dc = ::GetDC(combo);
	if (!dc)
		return minimum;

	HGDIOBJ oldFont = ::SelectObject(dc, FluentOptionPaint::ControlFont(combo));
	if (oldFont)
	{
		TEXTMETRICW metrics{};
		if (::GetTextMetricsW(dc, &metrics) && metrics.tmHeight > minimum)
			minimum = metrics.tmHeight;
		::SelectObject(dc, oldFont);
	}
	::ReleaseDC(combo, dc);
	return minimum;
}

LRESULT CALLBACK OptionSubclassProc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp,
	UINT_PTR id, DWORD_PTR reference)
{
	auto* state = reinterpret_cast<FluentControlState*>(reference);
	switch (message)
	{
	case WM_NCDESTROY:
		::RemoveWindowSubclass(hwnd, OptionSubclassProc, id);
		delete state;
		break;
	case WM_ERASEBKGND:
		return TRUE;
	case WM_PAINT:
	{
		// 测量和绘制都会同步发送消息，回调返回后不再借用窗口的状态指针。
		auto control = *state;
		if (control.kind == FluentOptionKind::Combo && control.bDirtyWidth)
		{
			state->bDirtyWidth = false;
			FluentOptionPaint::UpdateComboDropWidth(hwnd);
		}
		return FluentOptionPaint::Paint(hwnd, control);
	}
	case WM_MOUSEMOVE:
		if (!state->bHover)
		{
			TRACKMOUSEEVENT track{ sizeof(track), TME_LEAVE, hwnd, 0 };
			state->bHover = ::TrackMouseEvent(&track) != FALSE;
			::InvalidateRect(hwnd, nullptr, FALSE);
		}
		break;
	case WM_MOUSELEAVE:
		state->bHover = false;
		::InvalidateRect(hwnd, nullptr, FALSE);
		break;
	case WM_ENABLE:
		state->bEnabled = wp != FALSE;
		[[fallthrough]];
	case WM_CAPTURECHANGED:
	case WM_CANCELMODE:
	case WM_LBUTTONUP:
	case WM_KILLFOCUS:
		state->bPressed = false;
		::InvalidateRect(hwnd, nullptr, FALSE);
		break;
	case WM_LBUTTONDOWN:
	case BM_SETSTATE:
		state->bPressed = message == WM_LBUTTONDOWN || wp != FALSE;
		[[fallthrough]];
	case WM_SETFOCUS:
	case BM_SETCHECK:
	case WM_SETTEXT:
	case CB_SETCURSEL:
	case CB_SHOWDROPDOWN:
		::InvalidateRect(hwnd, nullptr, FALSE);
		break;
	case WM_SIZE:
	case WM_SETFONT:
	case CB_ADDSTRING:
	case CB_INSERTSTRING:
	case CB_DELETESTRING:
	case CB_RESETCONTENT:
		state->bDirtyWidth = true;
		::InvalidateRect(hwnd, nullptr, FALSE);
		break;
	}
	// 由原窗口过程处理 DDX、键盘、选中状态和父窗口通知，回调中可能销毁控件。
	return ::DefSubclassProc(hwnd, message, wp, lp);
}

BOOL CALLBACK InstallChild(HWND hwnd, LPARAM owner)
{
	if (::GetParent(hwnd) != reinterpret_cast<HWND>(owner))
		return TRUE;
	wchar_t name[32]{};
	if (!::GetClassNameW(hwnd, name, static_cast<int>(std::size(name))))
		return TRUE;
	const auto style = static_cast<DWORD>(::GetWindowLongPtrW(hwnd, GWL_STYLE));
	const auto kind = FluentOptionKind::Classify(name, style);
	DWORD_PTR previous = 0;
	if (kind == FluentOptionKind::Unsupported || ::GetWindowSubclass(hwnd, OptionSubclassProc, kSubclassId, &previous))
		return TRUE;

	auto state = std::make_unique<FluentControlState>();
	state->hwnd = hwnd;
	state->kind = kind;
	state->bEnabled = ::IsWindowEnabled(hwnd) != FALSE;
	state->bDirtyWidth = true;
	if (::SetWindowSubclass(hwnd, OptionSubclassProc, kSubclassId, reinterpret_cast<DWORD_PTR>(state.get())))
		state.release();
	return TRUE;
}

BOOL CALLBACK RemoveChild(HWND hwnd, LPARAM owner)
{
	DWORD_PTR reference = 0;
	if (::GetParent(hwnd) == reinterpret_cast<HWND>(owner) &&
		::GetWindowSubclass(hwnd, OptionSubclassProc, kSubclassId, &reference) &&
		::RemoveWindowSubclass(hwnd, OptionSubclassProc, kSubclassId))
		delete reinterpret_cast<FluentControlState*>(reference);
	return TRUE;
}
}

void FluentOptionSubclass::Install(HWND parent)
{
	if (parent)
		::EnumChildWindows(parent, InstallChild, reinterpret_cast<LPARAM>(parent));
}

void FluentOptionSubclass::Remove(HWND parent)
{
	if (parent)
		::EnumChildWindows(parent, RemoveChild, reinterpret_cast<LPARAM>(parent));
}

void FluentOptionSubclass::RefreshControls(HWND parent, COLORREF background, COLORREF text,
	COLORREF treeBackground, COLORREF treeText, int rowHeight, int fieldHeight)
{
	for (HWND child = ::GetWindow(parent, GW_CHILD); child; child = ::GetWindow(child, GW_HWNDNEXT))
	{
		wchar_t name[32]{};
		::GetClassNameW(child, name, static_cast<int>(std::size(name)));
		if (_wcsicmp(name, WC_TREEVIEWW) == 0)
		{
			TreeView_SetBkColor(child, treeBackground);
			TreeView_SetTextColor(child, treeText);
		}
		else if (_wcsicmp(name, WC_LISTVIEWW) == 0)
		{
			ListView_SetBkColor(child, background);
			ListView_SetTextBkColor(child, background);
			ListView_SetTextColor(child, text);
		}
		else if (_wcsicmp(name, L"ComboBox") == 0 &&
			FluentOptionKind::SupportsCombo(static_cast<DWORD>(::GetWindowLongPtrW(child, GWL_STYLE))))
		{
			if (rowHeight > 0)
				::SendMessageW(child, CB_SETITEMHEIGHT, 0, rowHeight);
			if (fieldHeight > 0)
				::SendMessageW(child, CB_SETITEMHEIGHT, static_cast<WPARAM>(-1), ComboFieldHeight(child, fieldHeight));
		}
	}
}

bool FluentOptionSubclass::DrawItem(const DRAWITEMSTRUCT* item)
{
	if (!item || item->CtlType != ODT_COMBOBOX || !item->hwndItem)
		return false;
	DWORD_PTR reference = 0;
	if (!::GetWindowSubclass(item->hwndItem, OptionSubclassProc, kSubclassId, &reference) ||
		reinterpret_cast<FluentControlState*>(reference)->kind != FluentOptionKind::Combo)
		return false;
	FluentOptionPaint::PaintComboItem(item);
	return true;
}
