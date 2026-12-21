#pragma once

namespace LayoutMath
{
struct IntRect
{
	int left;
	int top;
	int right;
	int bottom;
};

inline bool operator==(IntRect a, IntRect b)
{
	return a.left == b.left && a.top == b.top &&
		a.right == b.right && a.bottom == b.bottom;
}

// Mirrors CDPI::Scale (DPI.h:22): MulDiv(x, dpi, 96), half-up rounding.
inline int ScaleValue(int logical, int dpi, int sourceDpi = 96)
{
	if (sourceDpi <= 0)
		sourceDpi = 96;
	long long product = (long long)logical * dpi;
	if (product >= 0)
		return (int)((product + sourceDpi / 2) / sourceDpi);
	return (int)((product - sourceDpi / 2) / sourceDpi);
}
} // namespace LayoutMath
