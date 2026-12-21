#include "SidebarKeyboard.h"
#include <cassert>

void test_starred_sidebar_selection()
{
    using ditto::ui::ActiveSidebarView;
    using ditto::ui::MoveSidebarSelection;

    // 点击星标后取消或隐藏重置，下一次方向键应从“全部”出发。
    assert(ActiveSidebarView(VIEW_ALL, true) == VIEW_STARRED);
    const int reset = ActiveSidebarView(VIEW_ALL, false);
    assert(reset == VIEW_ALL);
    assert(MoveSidebarSelection(reset, 0x28, VIEW_COUNT) == VIEW_TEXT);

    // 菜单允许叠加类型筛选，取消星标后应恢复仍在生效的类型。
    assert(ActiveSidebarView(VIEW_IMAGE, true) == VIEW_STARRED);
    assert(ActiveSidebarView(VIEW_IMAGE, false) == VIEW_IMAGE);
    assert(ActiveSidebarView(VIEW_LINK, false) == VIEW_LINK);
    assert(ActiveSidebarView(-1, false) == -1);
    assert(ActiveSidebarView(VIEW_STARRED, false) == -1);
}

int main()
{
    test_starred_sidebar_selection();
    using ditto::ui::MoveSidebarSelection;
    using ditto::ui::ShouldTypeToSearch;
    assert(ShouldTypeToSearch('A', false));
    assert(ShouldTypeToSearch('?', false));
    assert(!ShouldTypeToSearch('\t', false));
    assert(!ShouldTypeToSearch('\b', false));
    assert(!ShouldTypeToSearch('\r', false));
    assert(!ShouldTypeToSearch(0x1B, false));
    assert(!ShouldTypeToSearch(0x7F, false));
    assert(!ShouldTypeToSearch(0x85, false));
    assert(!ShouldTypeToSearch('A', true));
    assert(MoveSidebarSelection(0, 0x28, 6) == 1);
    assert(MoveSidebarSelection(5, 0x28, 6) == 0);
    assert(MoveSidebarSelection(0, 0x26, 6) == 5);
    assert(MoveSidebarSelection(5, 0x26, 6) == 4);
    assert(MoveSidebarSelection(0, 0x27, 6) == 1);
    assert(MoveSidebarSelection(0, 0x25, 6) == 5);
    assert(MoveSidebarSelection(2, 0x24, 6) == 0);
    assert(MoveSidebarSelection(2, 0x23, 6) == 5);
    assert(MoveSidebarSelection(2, 0x20, 6) == 2);
    assert(MoveSidebarSelection(2, 0x0D, 6) == 2);
    assert(MoveSidebarSelection(-1, 0x28, 6) == 0);
    assert(MoveSidebarSelection(6, 0x26, 6) == 5);
    assert(MoveSidebarSelection(0, 0x28, 0) == -1);
    assert(MoveSidebarSelection(2, 0x09, 6) == -1);
    assert(MoveSidebarSelection(-1, 'A', 6) == -1);
    assert(MoveSidebarSelection(-1, 0x23, 6) == 5);
    assert(MoveSidebarSelection(2, 0x0D, 6, true) == -1);
    assert(MoveSidebarSelection(2, 0x24, 6, true) == -1);
}
