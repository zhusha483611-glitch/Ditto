#pragma once
#include "FontCachePolicy.h"

class AppFonts
{
public:
	static AppFonts& Inst();
	CFont* Get(FontToken token, UINT dpi);
	const CString& ResolvedFamily();
	static void ApplyToChildren(CWnd* window, UINT dpi);

private:
	AppFonts() = default;

	struct FontSet
	{
		CFont fonts[Font_Count];
	};

	CString ResolveFamily(const CString& csOverride);
	bool FamilyCoversTestGlyphs(const CString& csFamily);
	void BuildFont(CFont& font, FontToken token, UINT dpi);

	ditto::fonts::FontCache<FontSet> m_cache;
	std::wstring m_requestedFamily;
	CString m_family;
};
