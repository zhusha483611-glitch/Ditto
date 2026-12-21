#include "ThemeRefreshPolicy.h"

#include <cassert>
#include <cstdint>
#include <string>

using ditto::theme::ThemeRefreshPolicy;

void test_preview_during_automatic_refresh()
{
	const std::wstring saved = L"Fluent Light";
	std::wstring preview = L"Ocean";
	// 重显和强调色变化都应刷新预览主题。
	auto active = ThemeRefreshPolicy::SelectTheme(saved, preview, true);
	assert(active.name == L"Ocean" && !active.syncFluentPair);

	// 明确预览 Fluent Dark 时，浅色系统的计时器也不能切换或写回配对主题。
	preview = L"Fluent Dark";
	active = ThemeRefreshPolicy::SelectTheme(saved, preview, true);
	assert(active.name == L"Fluent Dark" && !active.syncFluentPair);

	// 空名称代表跟随系统，也是一项有效预览。
	preview.clear();
	active = ThemeRefreshPolicy::SelectTheme(saved, preview, true);
	assert(active.name.empty() && !active.syncFluentPair);

	assert(ThemeRefreshPolicy::ReloadOnClose(false, true));
	active = ThemeRefreshPolicy::SelectTheme(saved, preview, false);
	assert(active.name == L"Fluent Light" && active.syncFluentPair);
	active = ThemeRefreshPolicy::SelectTheme(std::wstring(L"Ocean"), preview, false);
	assert(active.name == L"Ocean" && !active.syncFluentPair);
}

int main()
{
	test_preview_during_automatic_refresh();
	const std::uint32_t base = 0x00112233u;
	const std::uint32_t elevated = 0x00445566u;

	assert(ThemeRefreshPolicy::NeedsBrushRefresh(false, base, elevated, base, elevated));
	assert(!ThemeRefreshPolicy::NeedsBrushRefresh(true, base, elevated, base, elevated));
	assert(ThemeRefreshPolicy::NeedsBrushRefresh(true, base, elevated, 0x00778899u, elevated));
	assert(ThemeRefreshPolicy::NeedsBrushRefresh(true, base, elevated, base, 0x00AABBCCu));

	struct Page { bool created; int refreshCount; };
	Page pages[] = { { true, 0 }, { true, 0 }, { false, 0 } };
	ThemeRefreshPolicy::ForEachFluentPage(4,
		[&](std::size_t index) { return index == 3 ? nullptr : &pages[index]; },
		[](Page* page) { return page->created; },
		[](Page* page) { ++page->refreshCount; });
	assert(pages[0].refreshCount == 1);
	assert(pages[1].refreshCount == 1);
	assert(pages[2].refreshCount == 0);
	assert(ThemeRefreshPolicy::ReloadOnClose(true, false));
	assert(!ThemeRefreshPolicy::ReloadOnClose(false, false));

	return 0;
}
