#pragma once

#include <cstdint>

namespace FluentOptionKind
{
	enum Kind
	{
		Unsupported,
		Button,
		CheckBox,
		Radio,
		Combo,
	};

	Kind Classify(const wchar_t* className, std::uint32_t style);
	bool SupportsCombo(std::uint32_t style);
}
