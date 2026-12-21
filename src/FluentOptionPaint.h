#pragma once

// FluentOptionPaint: the single owner of how every owner-drawn option control
// looks. Checkbox, radio button, combo box field, combo drop item and push
// button all draw through here, which is what keeps them reading as one set
// instead of five.
//
// 下拉框在资源中声明固定高度自绘并保留字符串，DDX 继续管理原控件。
//
// Colours come from the v4 theme tokens on every paint -- never cached -- so a
// theme switch is picked up by the next redraw with no extra invalidation
// plumbing. Sizes come from the tokens too, which is also what gives
// CTheme::RadiusControl() and CTheme::RowHeightCompact() their first callers.

#include <windows.h>
#include <afxwin.h>
#include "FluentOptionSubclass.h"

// Only ever passed by reference, so forward declarations are enough here and
// the header stays free of the gdiplus include.
namespace Gdiplus
{
	class GraphicsPath;
	struct RectF;
}

class CDPI;

enum FluentButtonStyle
{
	FBS_Accent = 0,		// solid accent fill, TextOnAccent
	FBS_Secondary,		// Control.Fill + 1px Stroke.Card
	FBS_Subtle,			// transparent, fill only on hover / press
};

namespace FluentOptionPaint
{
	// Shared geometry, in physical pixels for the given window's dpi. The two
	// theme-derived fields (radius, rowH) are what re-enable the RadiusControl
	// and RowHeightCompact tokens; the rest are the fixed part of the visual
	// language from the design plan section 2.2.
	struct Metrics
	{
		int box;			// checkbox / radio box edge
		int boxGap;			// box -> label
		int ringGap;		// focus ring inset from the box edge
		int ringWidth;		// focus ring stroke
		int markWidth;		// check glyph / radio dot stroke; Scale() is int-only,
							// so the 1.6px logical value is what makes the
							// glyph look drawn rather than stepped
		int radius;			// rounded corner radius, from RadiusControl
		int rowH;			// combo drop item height, from RowHeightCompact
		int comboH;			// 选中字段的最小高度，独立于下拉列表行高
		int arrowZoneW;		// combo arrow hit zone
		int arrowW;			// combo chevron width
		int arrowH;			// combo chevron height
		int textPadL;		// combo drop item left padding
		int selBarW;		// selected marker bar, matches CSidebar
		int markInset;		// checkbox glyph inset from the box edge
	};

	Metrics GetMetrics(HWND hwndControl);

	void PaintCheckBox(HDC hdc, const CRect& rc, const Metrics& m, const FluentControlState& state, bool bChecked);
	void PaintRadio(HDC hdc, const CRect& rc, const Metrics& m, const FluentControlState& state, bool bChecked);

	// styleOfCtrlId picks the variant from a control id (IDOK -> accent, and so
	// on) for the subclass path; PaintButtonAs takes the style directly for
	// CFluentButton, which was configured in code rather than from the rc.
	// radiusOverride lets CFluentButton::SetCornerRadius keep working; pass -1
	// to use the RadiusControl token.
	void PaintButton(HDC hdc, const CRect& rc, const Metrics& m, const FluentControlState& state, int nCtrlId);
	void PaintButtonAs(HDC hdc, const CRect& rc, const Metrics& m, const FluentControlState& state,
		FluentButtonStyle style, int radiusOverride = -1);

	// Text measurement against the control's own font. Single entry point on
	// purpose -- measuring against a default DC yields DEFAULT_GUI_FONT metrics
	// and every caller then computes the wrong width.
	CSize MeasureText(HWND hwndControl, const CString& csText);

	// Shared with CFluentButton and the sidebar/chip rows. Kept here so the
	// radius clamp lives in exactly one place: AddArc with an out-of-range
	// diameter draws nothing, and the 16px checkbox box is the tight case.
	void AddRoundPath(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& rect, float radius);
}
