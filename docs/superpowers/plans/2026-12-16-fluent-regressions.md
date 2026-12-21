# Fluent UI 回归修复实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 修复 Fluent UI 已确认的 DPI、主题刷新、键盘可达和原生控件主题缺口，并为纯逻辑行为添加回归测试。

**Architecture:** 继续使用 MFC/C++17 和现有 FluentOptionPaint、ThemeTokenSnapshot。按独立源码归属拆成小任务，字体与主题分别负责自己的模块；UI integration 调用这些接口，不引入第三方依赖。

**Tech Stack:** MFC/C++17, Win32 GDI, GDI+, 现有独立 C++ 测试。

**Spec:** `docs/superpowers/specs/2026-12-16-fluent-regressions-design.md`

## Global Constraints

- 剪贴数据、DB schema、网络行为和 Windows UI 技术栈不变。
- 每个 UI 线程按窗口 DPI 和实际字体家族缓存字体，字体对象的生命周期覆盖使用它的窗口。
- Fluent 基类公开主题刷新接口；现有顶层窗口广播调用接口更新画刷并重绘。
- 侧栏成为 Tab 停靠控件，支持方向键、Home/End、Enter/Space，并显示键盘焦点；筛选行为复用现有 parent notification。
- 复用 `FluentOptionPaint` 实现现有复选框/单选框/下拉框绘制能力，避免再造控件层。
- 把 `Text.Primary` 审计阈值设为 7:1；不自动改写用户主题颜色，只让审计正确暴露不符合的主题。
- 删除“paint 时重采样缩略图”的过时计划，现实现已由后台线程预缩放并缓存。
- Windows/MFC 行为由 Windows CI 编译及人工 GUI 检查；纯逻辑回归测试使用现有独立 C++ 测试模式。
- MSBuild 不会自动发现 `src/` 文件；新增顶层源/头文件要登记 `.vcxproj` 与 `.filters`。

## Review Focus

- 混合 DPI 窗口不得因另一窗口重新布局而失去有效 HFONT；由 Task 1 的纯数据 DPI 缓存策略测试覆盖。
- 主题切换时多个已打开的 Fluent 窗口都要重建画刷；MFC 广播由 Task 2 自查调用路径，Windows GUI 验收。
- 侧栏方向键边界和 Space/Enter 当前项选择不能错位；由 Task 3 的纯逻辑按键映射测试覆盖。
- 拥有 DDX_Control 的按钮和组合框必须保留现有绑定与消息处理；Task 4 通过 Windows 构建及人工操作验收。
- 旧主题中低对比度的 Text.Primary 保持原色但需被审计报告；Task 5 测试 7:1 与普通文本 4.5:1 的分界。

---

### Task 1: DPI 隔离的字体缓存

**Files:**
- Modify: `src/Fonts.h`
- Modify: `src/Fonts.cpp`
- Create: `src/FontCachePolicy.h`
- Test: `tests/test_font_cache_policy.cpp`
- Modify: `.github/workflows/pull_request.yml`

**Interfaces:**
- `ditto::fonts::FontCache::Get` 以 DPI 和实际字体家族定位稳定的字体组。各窗口显式传入 DPI，控件持有的旧句柄保持有效。

- [x] `AppFonts::Get` 按 DPI 和字体家族选取字体组。创建失败时优先回退到正文，再使用系统字体。
- [x] `test_font_cache_policy` 验证 96 和 144 DPI 的控件借用不同 `HFONT`，改变字体家族后原句柄仍然有效。
- [x] `test_list_layout_math` 覆盖从 125% 屏幕打开设置后切至 200%、100% 和返回原缩放时的按钮位置。

### Task 2: 打开 Fluent 窗口主题刷新

**Files:**
- Create: `src/ThemeRefreshPolicy.h`
- Test: `tests/test_theme_refresh_policy.cpp`
- Modify: `src/FluentDialog.h`
- Modify: `src/FluentDialog.cpp`
- Modify: `src/MainFrm.cpp`
- Modify: `src/OptionsSheet.cpp`
- Modify: `.github/workflows/pull_request.yml`

**Interfaces:**
- Produces: `CFluentDialog::RefreshThemeColors()` 与 `CFluentPropertyPage::RefreshThemeColors()`：从当前 token 快照重建画刷并重绘窗口及子控件。

- [x] `RefreshOpenWindowsTheme` 通知顶层窗口，设置窗口刷新所有已创建的属性页，包括隐藏页。
- [x] `test_theme_refresh_policy` 覆盖画刷刷新决策、已创建 Fluent 页面的刷新筛选、预览时重新显示粘贴窗口和关闭设置后的主题选择；实际画刷重建与之后创建的页面不由此策略单测覆盖。

### Task 3: 侧栏键盘导航

**Files:**
- Create: `src/SidebarKeyboard.h`
- Modify: `src/Sidebar.h`
- Modify: `src/Sidebar.cpp`
- Test: `tests/test_sidebar_keyboard.cpp`

**Interfaces:**
- Produces: `ditto::ui::MoveSidebarSelection(int current, int key, int count)`；方向键循环移动，Home/End 跳首尾，Space/Enter 保持当前选择并触发通知。

- [x] `CSidebar::PreTranslateMessage` 在主窗口快捷键之前处理侧栏导航，复用 `NM_SIDEBAR_VIEW_CLICKED`。
- [x] `test_sidebar_keyboard` 验证方向键环绕、首尾跳转、确认、组合键放行、越界和取消星标后恢复类型筛选。

### Task 4: 安装现有 Fluent 原生控件绘制

**Files:**
- Create: `src/FluentOptionSubclass.h`
- Create: `src/FluentOptionSubclass.cpp`
- Create: `src/FluentOptionKind.h`
- Test: `tests/test_fluent_option_kind.cpp`
- Modify: `src/FluentOptionPaint.cpp`
- Modify: `src/FluentOptionPaint.h`
- Modify: `src/FluentDialog.cpp`
- Modify: `src/FluentDialog.h`
- Modify: `CP_Main.vcxproj`
- Modify: `CP_Main.vcxproj.filters`
- Modify: `CP_Main.rc`
- Create: `src/FluentOptionKind.cpp`
- Modify: `.github/workflows/pull_request.yml`

**Interfaces:**
- `FluentOptionSubclass::Install(HWND parent)` 按 `FluentOptionKind::Classify` 的结果安装绘制回调。标准控件仍保留 DDX 绑定和原有输入处理，已有自绘按钮沿用原绘制路径。独立测试链接 `FluentOptionKind.cpp` 和 `FluentOptionSubclass.cpp`。

- [x] 复用原生控件的消息处理和 DDX 绑定，安装和移除绘制回调。8 个使用中的下拉框启用固定高度自绘并保留字符串。
- [x] `test_fluent_option_kind` 用 Win32 窗口检查重复安装、点击、移除、销毁、Unicode 文本、关联数据、树和列表颜色，以及下拉行与选中字段各自的高度。测试记录绘制调用，像素效果需在应用中检查。

### Task 5: 对比度审计 7:1

**Files:**
- Modify: `src/Theme.h`
- Modify: `src/ThemeColorMath.h`
- Modify: `src/Theme.cpp`
- Test: `tests/test_theme_tokens.cpp`

**Interfaces:**
- 保持现有颜色不被自动改写；`AuditContrast` 报告 `Text.Primary / Surface.Base` 低于 7:1。

- [x] `AuditContrast` 采用 7:1 主文本审计阈值，保留主题原色。
- [x] `test_theme_tokens` 验证白底 `#666666` 通过 4.5:1 但低于 7:1，默认深浅色主文本均达到 7:1。

### Task 6: 设计文档过期事项修订

**Files:**
- Modify: `docs/design/ui-fluent-redesign-plan.md`
- Modify: `docs/superpowers/specs/2026-12-16-fluent-regressions-design.md`
- Modify: `.github/workflows/pull_request.yml`

- [x] 将新增测试加入 `.github/workflows/pull_request.yml`。
- [x] §4.5、§5.3、§8 和附录统一引用现有后台预缩放缓存，并补充实机验收场景。

## 收尾验证

- [x] 用 PowerShell 运行 `scripts/check-vcxproj-consistency.ps1` 和 `scripts/check-resource-ids.ps1`。
- [x] 用 MinGW-w64 编译独立测试，在 Wine 下运行。字体、控件测试使用虚拟显示器，XML 对照覆盖 30 个语言文件和 14 个主题。
- [ ] 在 Windows 上运行 `msbuild CP_Main_10.sln /p:Configuration=Release /p:Platform=x64`。
- [ ] 按重设计方案 §8 实机验证混合 DPI、明暗切换、主题预览、侧栏键盘操作及原生控件绘制。
