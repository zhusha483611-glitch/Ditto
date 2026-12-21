#pragma once

#include <cstddef>
#include <cstdint>

namespace ditto
{
namespace theme
{

struct ThemeRefreshPolicy
{
	template <typename String>
	struct Selection
	{
		String name;
		bool syncFluentPair;
	};

	template <typename String>
	static Selection<String> SelectTheme(const String& saved, const String& preview, bool previewed)
	{
		// 空名称也可被预览，表示跟随系统。明确预览的明暗主题不自动配对。
		if (previewed)
			return { preview, false };
		return { saved, saved == L"Fluent Light" || saved == L"Fluent Dark" };
	}

	static bool ReloadOnClose(bool changed, bool previewed)
	{
		return changed || previewed;
	}

	static bool NeedsBrushRefresh(bool hasBrushes,
		std::uint32_t oldSurfaceBase,
		std::uint32_t oldSurfaceElevated,
		std::uint32_t newSurfaceBase,
		std::uint32_t newSurfaceElevated)
	{
		return !hasBrushes ||
			oldSurfaceBase != newSurfaceBase ||
			oldSurfaceElevated != newSurfaceElevated;
	}

	template <typename GetPage, typename IsFluentPage, typename RefreshPage>
	static void ForEachFluentPage(std::size_t pageCount, GetPage getPage,
		IsFluentPage isFluentPage, RefreshPage refreshPage)
	{
		for (std::size_t i = 0; i < pageCount; ++i)
		{
			auto* page = getPage(i);
			if (page != nullptr && isFluentPage(page))
				refreshPage(page);
		}
	}
};

} // namespace theme
} // namespace ditto
