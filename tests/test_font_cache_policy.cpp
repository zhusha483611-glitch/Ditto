#include "../src/FontCachePolicy.h"

#include <cassert>

#ifdef _WIN32
#include <windows.h>
#ifdef _MSC_VER
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")
#endif

static void test_control_keeps_borrowed_font_across_displays()
{
	struct FontSet
	{
		HFONT body = nullptr;
		~FontSet() { if (body) DeleteObject(body); }
	};
	ditto::fonts::FontCache<FontSet> cache;
	auto bind = [&](HWND control, unsigned dpi, const wchar_t* family) {
		auto& set = cache.Get(dpi, family);
		LOGFONTW font{};
		font.lfHeight = ditto::fonts::FontHeight(Font_Body, dpi);
		lstrcpynW(font.lfFaceName, family, LF_FACESIZE);
		set.body = CreateFontIndirectW(&font);
		assert(set.body);
		SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(set.body), FALSE);
		return set.body;
	};
	HWND first = CreateWindowW(L"Static", L"", WS_POPUP, 0, 0, 100, 40, nullptr, nullptr, nullptr, nullptr);
	HWND second = CreateWindowW(L"Static", L"", WS_POPUP, 0, 0, 100, 40, nullptr, nullptr, nullptr, nullptr);
	assert(first && second);
	const HFONT small = bind(first, 96, L"Segoe UI");
	const HFONT large = bind(second, 144, L"Segoe UI");
	bind(second, 144, L"Arial");
	assert(reinterpret_cast<HFONT>(SendMessageW(first, WM_GETFONT, 0, 0)) == small);
	LOGFONTW font{};
	assert(GetObjectW(small, sizeof(font), &font) && font.lfHeight == -14);
	assert(GetObjectW(large, sizeof(font), &font) && font.lfHeight == -21);
	assert(cache.Get(96, L"Segoe UI").body == small);
	DestroyWindow(first);
	DestroyWindow(second);
}
#endif

int main()
{
#ifdef _WIN32
	test_control_keeps_borrowed_font_across_displays();
#endif
	assert(ditto::fonts::FontHeight(Font_Caption, 120) == -15);
	assert(ditto::fonts::FontHeight(Font_BodyStrong, 144) == -21);
	assert(ditto::fonts::FontHeight(Font_Title, 0) == -20);
	// 控件只持有借用的句柄，另一扇窗口请求不同字体时不能替换原对象。
	struct FontSet { int bodyHeight = 0; };
	ditto::fonts::FontCache<FontSet> cache;
	auto& first = cache.Get(96, L"Segoe UI");
	first.bodyHeight = 14;
	auto& second = cache.Get(144, L"Segoe UI");
	second.bodyHeight = 21;
	assert(&first != &second);
	assert(&cache.Get(96, L"Arial") != &first);
	assert(&cache.Get(96, L"Segoe UI") == &first);
	assert(cache.Get(0, L"Segoe UI").bodyHeight == 14);
	assert(cache.Get(144, L"Segoe UI").bodyHeight == 21);

	using ditto::fonts::ResolveFontSlot;
	assert(ResolveFontSlot(Font_Caption, true, true) == Font_Caption);
	assert(ResolveFontSlot(Font_Caption, true, false) == Font_Body);
	assert(ResolveFontSlot(Font_BodyStrong, true, false) == Font_Body);
	assert(ResolveFontSlot(Font_Body, true, true) == Font_Body);
	assert(ResolveFontSlot(Font_Body, true, false) == -1);
	assert(ResolveFontSlot(Font_Body, false, false) == -1);
	assert(ResolveFontSlot(Font_Caption, false, true) == -1);
	return 0;
}
