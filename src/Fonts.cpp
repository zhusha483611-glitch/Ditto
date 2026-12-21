#include "stdafx.h"
#include "Fonts.h"
#include "Options.h"

AppFonts& AppFonts::Inst()
{
	// MFC 的句柄映射属于创建窗口的线程。
	static thread_local AppFonts fonts;
	return fonts;
}

const CString& AppFonts::ResolvedFamily()
{
	const auto& requested = CGetSetOptions::m_Theme.GetTokenSnapshot().fontFamily;
	if (m_family.IsEmpty() || requested != m_requestedFamily)
	{
		m_requestedFamily = requested;
		m_family = ResolveFamily(CString(requested.c_str())).Left(LF_FACESIZE - 1);
	}
	return m_family;
}

CFont* AppFonts::Get(FontToken token, UINT dpi)
{
	if (token < 0 || token >= Font_Count)
		return NULL;
	if (dpi == 0)
		dpi = 96;

	auto& fonts = m_cache.Get(dpi, ResolvedFamily().GetString()).fonts;
	if (!fonts[Font_Body].GetSafeHandle())
		BuildFont(fonts[Font_Body], Font_Body, dpi);
	if (token != Font_Body && !fonts[token].GetSafeHandle())
		BuildFont(fonts[token], token, dpi);
	int slot = ditto::fonts::ResolveFontSlot(token, fonts[Font_Body].GetSafeHandle() != NULL,
		fonts[token].GetSafeHandle() != NULL);
	return slot >= 0 ? &fonts[slot] : CFont::FromHandle((HFONT)::GetStockObject(DEFAULT_GUI_FONT));
}

void AppFonts::BuildFont(CFont& font, FontToken token, UINT dpi)
{
	LOGFONT lf{};
	lf.lfHeight = ditto::fonts::FontHeight(token, dpi);
	lf.lfWeight = token == Font_BodyStrong ? FW_SEMIBOLD : FW_NORMAL;
	lf.lfCharSet = DEFAULT_CHARSET;
	lf.lfOutPrecision = OUT_TT_PRECIS;
	lf.lfClipPrecision = CLIP_DEFAULT_PRECIS;
	lf.lfQuality = CLEARTYPE_QUALITY;
	lf.lfPitchAndFamily = VARIABLE_PITCH | FF_SWISS;
	_tcsncpy_s(lf.lfFaceName, LF_FACESIZE, (LPCTSTR)m_family, _TRUNCATE);
	font.CreateFontIndirect(&lf);
}

// The chosen family must cover the latin and cjk test glyphs with its own
// outlines: GDI font linking would render the cjk text, but metrics and the
// semibold weight would come from a different face, so we require a real match.
// With this rule the chain deterministically lands on Microsoft YaHei UI on
// any os that has it (Segoe UI* carries no CJK outlines).
CString AppFonts::ResolveFamily(const CString& csOverride)
{
	if (!csOverride.IsEmpty() && csOverride.CompareNoCase(_T("auto")) != 0)
	{
		if (FamilyCoversTestGlyphs(csOverride))
			return csOverride;
	}

	static LPCTSTR candidates[] =
	{
		_T("Segoe UI Variable"),
		_T("Segoe UI"),
		_T("Microsoft YaHei UI"),
		_T("Microsoft YaHei"),
	};

	for (int i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++)
	{
		if (FamilyCoversTestGlyphs(candidates[i]))
			return candidates[i];
	}

	return _T("Microsoft YaHei UI");
}

bool AppFonts::FamilyCoversTestGlyphs(const CString& csFamily)
{
	// latin base, latin extended and a cjk ideograph
	static const wchar_t testGlyphs[] = { 0x0041, 0x00E9, 0x4E2D };

	HDC hdc = GetDC(NULL);
	if (hdc == NULL)
		return false;

	HFONT font = CreateFont(-16, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
		OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
		DEFAULT_PITCH | FF_SWISS, csFamily);
	if (font == NULL)
	{
		ReleaseDC(NULL, hdc);
		return false;
	}

	HGDIOBJ oldFont = SelectObject(hdc, font);

	bool covered = true;
	for (int i = 0; i < sizeof(testGlyphs) / sizeof(testGlyphs[0]); i++)
	{
		WORD glyph = 0xFFFF;
		if (GetGlyphIndicesW(hdc, &testGlyphs[i], 1, &glyph, GGI_MARK_NONEXISTING_GLYPHS) == GDI_ERROR ||
			glyph == 0xFFFF)
		{
			covered = false;
			break;
		}
	}

	SelectObject(hdc, oldFont);
	DeleteObject(font);
	ReleaseDC(NULL, hdc);

	return covered;
}

struct FontEnumContext
{
	HFONT hFont;
};

static BOOL CALLBACK FontEnumProc(HWND hWnd, LPARAM lParam)
{
	FontEnumContext* pContext = (FontEnumContext*)lParam;
	::SendMessage(hWnd, WM_SETFONT, (WPARAM)pContext->hFont, TRUE);
	return TRUE;
}

void AppFonts::ApplyToChildren(CWnd* pWnd, UINT dpi)
{
	if (pWnd == NULL || pWnd->GetSafeHwnd() == NULL)
		return;

	CFont* font = Inst().Get(Font_Body, dpi);
	if (font == NULL || font->GetSafeHandle() == NULL)
		return;

	FontEnumContext context;
	context.hFont = (HFONT)font->GetSafeHandle();

	::EnumChildWindows(pWnd->GetSafeHwnd(), FontEnumProc, (LPARAM)&context);
}
