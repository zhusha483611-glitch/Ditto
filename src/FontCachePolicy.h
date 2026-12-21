#pragma once

#include <string>
#include <map>

enum FontToken
{
	Font_Caption,    // 12 - badges, meta text
	Font_Body,       // 14 - default ui text
	Font_BodyStrong, // 14 semibold - titles, emphasized
	Font_Subtitle,   // 16 - section headers
	Font_Title,      // 20 - window titles

	Font_Count
};

namespace ditto::fonts {

inline int FontHeight(FontToken token, unsigned int dpi)
{
	static constexpr int sizes[Font_Count] = { 12, 14, 14, 16, 20 };
	if (token < 0 || token >= Font_Count)
		return 0;
	return -static_cast<int>((sizes[token] * (dpi ? dpi : 96u) + 48ULL) / 96);
}

// 控件通过 WM_SETFONT 借用字体，插入新的 DPI 或字体家族时必须保留原对象地址。
template<class FontSet>
class FontCache
{
	std::map<std::pair<unsigned int, std::wstring>, FontSet> m_sets;

public:
	FontSet& Get(unsigned int dpi, const std::wstring& family)
	{
		return m_sets[{ dpi ? dpi : 96u, family }];
	}
};

inline int ResolveFontSlot(FontToken token, bool bodyAvailable, bool tokenAvailable)
{
	if (!bodyAvailable)
		return -1;
	if (tokenAvailable)
		return token;
	return token == Font_Body ? -1 : Font_Body;
}

}
