#include "../src/FluentOptionKind.h"
#include "../src/FluentOptionSubclass.h"
#include <windows.h>
#include <commctrl.h>

#include <cassert>
#include <cstdio>
#include <cwchar>
#include <initializer_list>

namespace
{
int g_failures = 0;

#define CHECK_KIND(className, style, expected) do { \
	const auto actual_ = FluentOptionKind::Classify((className), (style)); \
	if (actual_ != (expected)) { \
		++g_failures; \
		std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #className " / " #style); \
	} \
} while (0)

void test_push_buttons()
{
	CHECK_KIND(L"Button", BS_PUSHBUTTON, FluentOptionKind::Button);
	CHECK_KIND(L"BUTTON", BS_DEFPUSHBUTTON, FluentOptionKind::Button);
	CHECK_KIND(L"Button", BS_OWNERDRAW | WS_TABSTOP, FluentOptionKind::Unsupported);
	CHECK_KIND(L"Button", BS_ICON, FluentOptionKind::Unsupported);
	CHECK_KIND(L"Button", BS_BITMAP, FluentOptionKind::Unsupported);
}

void test_check_boxes()
{
	CHECK_KIND(L"Button", BS_CHECKBOX, FluentOptionKind::CheckBox);
	CHECK_KIND(L"Button", BS_AUTOCHECKBOX, FluentOptionKind::CheckBox);
}

void test_radio_buttons()
{
	CHECK_KIND(L"Button", BS_RADIOBUTTON, FluentOptionKind::Radio);
	CHECK_KIND(L"Button", BS_AUTORADIOBUTTON, FluentOptionKind::Radio);
}

void test_combo_boxes()
{
	constexpr auto fixedStrings = CBS_OWNERDRAWFIXED | CBS_HASSTRINGS;
	CHECK_KIND(L"ComboBox", CBS_DROPDOWNLIST | fixedStrings | WS_TABSTOP, FluentOptionKind::Combo);
	CHECK_KIND(L"ComboBox", CBS_DROPDOWNLIST, FluentOptionKind::Unsupported);
	CHECK_KIND(L"ComboBox", CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED, FluentOptionKind::Unsupported);
	CHECK_KIND(L"ComboBox", CBS_DROPDOWNLIST | CBS_HASSTRINGS, FluentOptionKind::Unsupported);
	CHECK_KIND(L"ComboBox", CBS_DROPDOWNLIST | CBS_OWNERDRAWVARIABLE | CBS_HASSTRINGS, FluentOptionKind::Unsupported);
	CHECK_KIND(L"ComboBox", CBS_DROPDOWNLIST | fixedStrings | CBS_OWNERDRAWVARIABLE, FluentOptionKind::Unsupported);
	CHECK_KIND(L"ComboBox", CBS_DROPDOWN | fixedStrings, FluentOptionKind::Unsupported);
	CHECK_KIND(L"ComboBox", CBS_SIMPLE | fixedStrings, FluentOptionKind::Unsupported);
}

void test_unsupported_class_and_style()
{
	CHECK_KIND(L"Edit", BS_PUSHBUTTON, FluentOptionKind::Unsupported);
	CHECK_KIND(L"Button", BS_GROUPBOX, FluentOptionKind::Unsupported);
	CHECK_KIND(nullptr, BS_PUSHBUTTON, FluentOptionKind::Unsupported);
}

unsigned clicks = 0;
unsigned paints = 0;
unsigned rows = 0;
constexpr LPARAM itemData = sizeof(LPARAM) == 8 ? static_cast<LPARAM>(0x123456789LL) : 123;

LRESULT CALLBACK ParentProc(HWND hwnd, UINT message, WPARAM wp, LPARAM lp)
{
	if (message == WM_COMMAND && HIWORD(wp) == BN_CLICKED && LOWORD(wp) == 101)
		++clicks;
	if (message == WM_MEASUREITEM)
	{
		reinterpret_cast<MEASUREITEMSTRUCT*>(lp)->itemHeight = 20;
		return TRUE;
	}
	if (message == WM_DRAWITEM)
		return FluentOptionSubclass::DrawItem(reinterpret_cast<DRAWITEMSTRUCT*>(lp));
	return DefWindowProcW(hwnd, message, wp, lp);
}

void test_native_controls_keep_their_input_and_data()
{
	WNDCLASSW wc{};
	wc.hInstance = GetModuleHandleW(nullptr);
	wc.lpszClassName = L"FluentTest";
	wc.lpfnWndProc = ParentProc;
	assert(RegisterClassW(&wc));
	HWND parent = CreateWindowW(wc.lpszClassName, L"", WS_POPUP, 0, 0, 300, 160,
		nullptr, nullptr, wc.hInstance, nullptr);
	assert(parent);
	HWND check = CreateWindowW(L"Button", L"check", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
		0, 0, 120, 24, parent, reinterpret_cast<HMENU>(101), wc.hInstance, nullptr);
	HWND combo = CreateWindowW(L"ComboBox", L"", WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST |
		CBS_OWNERDRAWFIXED | CBS_HASSTRINGS, 0, 30, 220, 100, parent, reinterpret_cast<HMENU>(102), wc.hInstance, nullptr);
	assert(check && combo);
	INITCOMMONCONTROLSEX init{ sizeof(init), ICC_TREEVIEW_CLASSES | ICC_LISTVIEW_CLASSES };
	assert(InitCommonControlsEx(&init));
	HWND tree = CreateWindowW(WC_TREEVIEWW, L"", WS_CHILD, 0, 0, 100, 80, parent, nullptr, wc.hInstance, nullptr);
	HWND list = CreateWindowW(WC_LISTVIEWW, L"", WS_CHILD, 0, 0, 100, 80, parent, nullptr, wc.hInstance, nullptr);
	assert(tree && list);
	FluentOptionSubclass::Install(parent);
	FluentOptionSubclass::Install(parent);
	constexpr WPARAM selection = static_cast<WPARAM>(-1);
	FluentOptionSubclass::RefreshControls(parent, 0xFFFFFF, 0, 0xEEEEEE, 0x111111, 30, 24);
	const LRESULT normalHeight = SendMessageW(combo, CB_GETITEMHEIGHT, selection, 0);
	assert(normalHeight >= 24);
	FluentOptionSubclass::RefreshControls(parent, 0x202020, 0xFFFFFF, 0x303030, 0xFEFEFE, 45, 36);
	assert(TreeView_GetBkColor(tree) == 0x303030 && TreeView_GetTextColor(tree) == 0xFEFEFE);
	assert(ListView_GetBkColor(list) == 0x202020 && ListView_GetTextColor(list) == 0xFFFFFF);
	assert(ListView_GetTextBkColor(list) == 0x202020);
	assert(SendMessageW(combo, CB_GETITEMHEIGHT, 0, 0) == 45);
	// 原生控件会按字体与 DPI 增加字段高度，验证布局下限而不绑定具体边框差值。
	assert(SendMessageW(combo, CB_GETITEMHEIGHT, selection, 0) >= 36);
	HFONT largeFont = CreateFontW(-40, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
		OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY, DEFAULT_PITCH, L"Arial");
	assert(largeFont);
	SendMessageW(combo, WM_SETFONT, reinterpret_cast<WPARAM>(largeFont), FALSE);
	FluentOptionSubclass::RefreshControls(parent, 0xFFFFFF, 0, 0xEEEEEE, 0x111111, 45, 36);
	assert(SendMessageW(combo, CB_GETITEMHEIGHT, selection, 0) >= 40);
	SendMessageW(combo, WM_SETFONT, 0, FALSE);
	assert(DeleteObject(largeFont));
	FluentOptionSubclass::RefreshControls(parent, 0xFFFFFF, 0, 0xEEEEEE, 0x111111, 30, 24);
	assert(SendMessageW(combo, CB_GETITEMHEIGHT, 0, 0) == 30);
	assert(SendMessageW(combo, CB_GETITEMHEIGHT, selection, 0) == normalHeight);
	constexpr wchar_t label[] = L"Fluent \u989c\u8272";
	assert(SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label)) == 0);
	assert(SendMessageW(combo, CB_SETITEMDATA, 0, itemData) != CB_ERR);
	assert(SendMessageW(combo, CB_SETCURSEL, 0, 0) == 0);
	wchar_t text[32]{};
	assert(SendMessageW(combo, CB_GETLBTEXT, 0, reinterpret_cast<LPARAM>(text)) == lstrlenW(label));
	assert(std::wcscmp(text, label) == 0);
	assert(SendMessageW(combo, CB_GETITEMDATA, 0, 0) == itemData);
	ShowWindow(parent, SW_SHOWNOACTIVATE);
	SendMessageW(check, BM_CLICK, 0, 0);
	assert(clicks == 1 && SendMessageW(check, BM_GETCHECK, 0, 0) == BST_CHECKED);
	InvalidateRect(check, nullptr, TRUE);
	UpdateWindow(check);
	assert(paints > 0 && !GetUpdateRect(check, nullptr, FALSE));
	DRAWITEMSTRUCT row{};
	row.CtlType = ODT_COMBOBOX;
	row.hwndItem = combo;
	row.itemData = itemData;
	row.hDC = GetDC(combo);
	assert(SendMessageW(parent, WM_DRAWITEM, 102, reinterpret_cast<LPARAM>(&row)) && rows > 0);
	ReleaseDC(combo, row.hDC);
	FluentOptionSubclass::Remove(parent);
	FluentOptionSubclass::Remove(parent);
	assert(!FluentOptionSubclass::DrawItem(&row));
	SendMessageW(check, BM_CLICK, 0, 0);
	assert(clicks == 2 && SendMessageW(check, BM_GETCHECK, 0, 0) == BST_UNCHECKED);
	FluentOptionSubclass::Install(parent);
	assert(DestroyWindow(combo));
	assert(DestroyWindow(parent));
}
}

// 在无 MFC 的独立测试中记录送达绘制边界的真实窗口消息。
LRESULT FluentOptionPaint::Paint(HWND hwnd, const FluentControlState& state)
{
	PAINTSTRUCT ps{};
	BeginPaint(hwnd, &ps);
	if (state.kind == FluentOptionKind::CheckBox)
		++paints;
	EndPaint(hwnd, &ps);
	return 0;
}

void FluentOptionPaint::PaintComboItem(const DRAWITEMSTRUCT* item)
{
	if (item->itemID == 0 && item->itemData == itemData)
		++rows;
}

void FluentOptionPaint::UpdateComboDropWidth(HWND hwnd)
{
	SendMessageW(hwnd, CB_GETCOUNT, 0, 0);
}

int main()
{
	test_push_buttons();
	test_check_boxes();
	test_radio_buttons();
	test_combo_boxes();
	test_unsupported_class_and_style();
	test_native_controls_keep_their_input_and_data();

	if (g_failures != 0)
	{
		std::printf("%d fluent option kind test(s) failed\n", g_failures);
		return 1;
	}

	std::printf("fluent option kind tests passed\n");
	return 0;
}
