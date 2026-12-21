#pragma once

enum SidebarView
{
	VIEW_ALL = 0,
	VIEW_TEXT,
	VIEW_IMAGE,
	VIEW_FILE,
	VIEW_LINK,
	VIEW_STARRED,
	VIEW_COUNT
};

namespace ditto::ui
{
inline bool ShouldTypeToSearch(unsigned int ch, bool hasControlAltOrWin)
{
	return !hasControlAltOrWin && ch >= 0x20 && !(ch >= 0x7f && ch <= 0x9f);
}

inline int ActiveSidebarView(int typeFilter, bool starred)
{
	if (starred)
		return VIEW_STARRED;
	return typeFilter >= VIEW_ALL && typeFilter <= VIEW_LINK ? typeFilter : -1;
}

// 使用 Win32 虚拟键值。返回 -1 表示交给主窗口的快捷键处理。
inline int MoveSidebarSelection(int current, int key, int count, bool modified = false)
{
	if (count <= 0 || modified)
		return -1;
	switch (key)
	{
	case 0x27: // 右、下
	case 0x28:
		return current < 0 || current >= count - 1 ? 0 : current + 1;
	case 0x25: // 左、上
	case 0x26:
		return current <= 0 || current >= count ? count - 1 : current - 1;
	case 0x24: return 0; // Home
	case 0x23: return count - 1; // End
	case 0x20: // 空格、回车
	case 0x0D:
		return current >= 0 && current < count ? current : 0;
	default:
		return -1;
	}
}
}
