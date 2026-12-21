#include "FluentOptionKind.h"

#include <windows.h>
#include <cwchar>

FluentOptionKind::Kind FluentOptionKind::Classify(const wchar_t* className, std::uint32_t style)
{
	if (className == nullptr)
		return Unsupported;

	if (_wcsicmp(className, L"Button") == 0)
	{
		if (style & (BS_BITMAP | BS_ICON | BS_PUSHLIKE | BS_MULTILINE))
			return Unsupported;
		switch (style & BS_TYPEMASK)
		{
		case BS_PUSHBUTTON:
		case BS_DEFPUSHBUTTON:
			return Button;
		case BS_CHECKBOX:
		case BS_AUTOCHECKBOX:
			return CheckBox;
		case BS_RADIOBUTTON:
		case BS_AUTORADIOBUTTON:
			return Radio;
		default:
			return Unsupported;
		}
	}

	if (_wcsicmp(className, L"ComboBox") == 0)
		return SupportsCombo(style) ? Combo : Unsupported;

	return Unsupported;
}

bool FluentOptionKind::SupportsCombo(std::uint32_t style)
{
	// 下拉项绘制器只读取固定高度的字符串，不能将自定义数据当成文本。
	constexpr std::uint32_t required = CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS;
	return (style & (required | CBS_OWNERDRAWVARIABLE)) == required;
}
