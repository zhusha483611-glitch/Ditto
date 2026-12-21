#pragma once
#include "LayoutMath.h"

namespace OptionsLayoutMath
{
using LayoutMath::IntRect;
using LayoutMath::ScaleValue;

constexpr int kNavWidth = 180;

// 原始坐标在打开设置时记录，已按初始 DPI 缩放，尚未叠加导航宽度。
inline IntRect ControlRect(IntRect original, int sourceDpi, int dpi)
{
	const int nav = ScaleValue(kNavWidth, dpi);
	return { nav + ScaleValue(original.left, dpi, sourceDpi), ScaleValue(original.top, dpi, sourceDpi),
		nav + ScaleValue(original.right, dpi, sourceDpi), ScaleValue(original.bottom, dpi, sourceDpi) };
}
} // namespace OptionsLayoutMath
