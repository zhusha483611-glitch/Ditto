# Ditto 排序一致性修复方案与验证记录

基线：`adc1978478b30ecb000e6bd1bec9efa838b4aa3d`。目标是修复排序审计中的数据持久化、查询缓存、条目定位、交互、配置和性能问题，使一次操作看到、选中、粘贴及重新打开的条目保持一致。

当前状态（2026-12-06 复验）：首轮验收的三个阻塞项已修复，六项可用项目测试、批量移动独立探针和源码集成检查通过。Windows/MSVC/MFC 构建与实际交互尚未验收；下文保留首轮失败记录，并在末尾列出本轮修复证据与交付边界。

## 范围与影响

排序数据保存在 SQLite Main 表，主列表使用 `stickyClipOrder, bIsGroup, clipOrder`，组内使用对应的 group 字段。Windows 虚拟列表通过后台线程按页填充缓存，UI 按行号获取记录 ID。排序错误不仅影响显示，也会使粘贴或删除读取其他 ID；启动迁移还可能直接清除置顶元数据。

| 问题范围 | 根因 | 修复目标 | 主要文件 |
|---|---|---|---|
| 启动后置顶消失 | 用随后删除的旧索引作为零值迁移标记 | 旧库转换一次，现代合法零值及后续启动保持不变 | DatabaseUtilities.cpp |
| 同键定位、视图错位 | RANK 共享位置，定位与显示采用不同过滤和排序 | 完整排序包含唯一 ID，定位属于最终视图且选中目标 ID | ListQueryBuilder.h、QPasteWnd.cpp、QPasteWndThread.cpp |
| 旧查询污染缓存 | 提交后才检查取消，队列、SQL、消息没有查询代次 | 请求固定查询上下文，提交和消息应用前验证代次 | QPasteWnd.h/.cpp、QPasteWndThread.h/.cpp |
| 部分缓存重排重复/漏项 | 局部 vector 排序不保持数据库 OFFSET 位置 | 顺序变更使旧缓存失效，重新查询并按 ID 恢复选择 | QPasteWnd.cpp |
| 占位字段未初始化 | 跳页记录缺少有效排序值且参与整体排序 | 初始化字段，占位记录不参与排序 | QPasteWnd.h、QPasteWndThread.cpp |
| 上下移动无效、小数碰撞 | 邻居遗漏可见域/分区；%f 舍入中点 | 一次移动越过正确可见邻居，持久化后仍可区分顺序 | Clip.h/.cpp、相关纯逻辑 seam |
| 取消置顶/多选/组快捷键 | 保留行号、遍历方向错误、写库后不刷新 | 保留选中 ID 与相对顺序，所有入口刷新一致 | QPasteWnd.cpp |
| 组内收藏混用字段 | 收藏全局查询与残留 GroupID 冲突 | 查询、移动、置顶与粘贴使用同一上下文 | QPasteWnd.cpp |
| Ctrl-C 与刷新设置 | worker 读取恢复后的全局值；缓存漏加载/错赋值 | 操作决定固定在任务内，重启及无关设置不改变行为 | ProcessPaste.h/.cpp、Options.cpp、QPasteWnd.cpp |
| 管理窗口排序方向 | Quick Paste 列始终降序 | 列点击切换升降序 | DeleteClipData.cpp |
| 定位阻塞/额外临时排序 | UI 同步全表排名；规划器缺统计 | 定位在工作线程执行，维护已有索引的统计信息 | QPasteWndThread.cpp、DatabaseUtilities.cpp |

## 目标与约束

- 保留现有排序优先级、主/组顺序字段、非置顶哨兵与配置后端；为并列项追加唯一 ID 次序。
- 保留搜索、收藏、类型和分组的过滤语义；手动移动基于当前可见范围，不能受隐藏组或其他结果干扰。
- 不修改剪贴内容、网络协议或无关界面样式；不增加生产依赖或用户配置项。
- 新增可测试逻辑采用项目既有 MFC/CString-free header 模式；测试必须验证结果 ID 和状态转换，而不只固定 SQL 文本。
- 修改排序值须保持数据库原子性；迁移失败不得留下完成标记。只为已有 schema 的可证实旧数据运行零值转换。
- 取消查询须在提交前检查；UI 使用代次拒绝过时结果。不能用全局 SQLite interrupt 误取消其他共享数据库操作。
- 工作线程不能通过直接更新 CWnd 状态实现选择；UI 在处理当前查询结果时恢复 ID。
- 当前 Linux 环境缺少 MSVC/MFC。便携测试、真实 SQLite 和源码检查提供自动证据；Windows 构建与实际 UI 验证须明确列为剩余边界。
- Replace Top Sticky 按当前主/组范围的真正首项执行，与现有保存剪贴入口一致，不以筛选后第 0 行作为目标。

## 分阶段实施

### 第一阶段：固定数据与排序契约

修正启动迁移的幂等判断；给主/组 SQL 与比较规则增加同一 ID 决胜键。上下移动交换目标与可见邻居的排序值，替代中点算法；任一端点与完整分区中的第三行同值时，先按原完整顺序重编号，再交换。重编号包含筛选隐藏行，保持其相对顺序；保存 double 使用绑定，避免六位小数舍入。修复独立设置缓存、异步粘贴策略快照及管理窗口方向。

共享 SQLite 连接使用原生连接 mutex 保护读取、重编号、交换和提交；如果连接已经处于未知事务中，操作安全失败，不能加入或回滚其他线程的事务。现有排序索引隐含 rowid ASC，与 lID ASC 一致，先验证查询计划，不为此盲目重建索引。

验收：旧库迁移、现代零值、重复键及反复移动使用真实 SQLite 验证；既有查询测试适配新的明确排序契约。默认配置和显式“不移动”行为保持一致。

### 第二阶段：查询、缓存与交互贯通

将查询 SQL、页范围、代次、目标 ID 固定为后台任务上下文。新查询、隐藏和刷新使旧请求及消息失效；提交前验证代次。顺序修改统一刷新查询，按 ID 恢复选择，删除直接排序局部缓存的路径。定位在后台使用当前视图条件计算目标位置并交给 UI 应用。移除 SearchingEvent 和隐藏、刷新、定位的 UI 等待；窗口销毁仍停止并等待工作线程。恢复深页和多选时，在 worker 批量计算各 ID 位置并加载目标记录，不能只扫描首屏缓存或把 COUNT 完成当作目标页已加载。

同时修复收藏上下文、取消置顶选择、多选相对顺序、组快捷键刷新、Replace Top Sticky 目标，以及 Ctrl-C 的操作级策略。

验收：通过可控查询交错证明旧结果不被接受；分页拼接与完整查询的 ID 序列相同；选择恢复不依赖旧行号。审查隐藏、错误、空结果和新查询覆盖旧定位请求的行为。

### 第三阶段：回归、性能与交付

注册新增头文件与测试，补齐 CI 编译/执行入口。运行聚焦测试后，在所有修改汇合的最终状态运行一次完整可用测试；检查项目文件一致性。复测 GoToEntry 查询及“全部+组”的规划器计划；核对新增 ID 次序不会产生错误分页或异常索引退化。

交付包含修复代码、可复现自动测试、最终结果记录与 Windows 手工验收清单。阶段完成时进行本地检查点提交；不推送、不发布 Issue 或 PR。

## 验证分工与证据

| 声明 | 验证方法 | 负责人 |
|---|---|---|
| 合法置顶值不被重复迁移清除 | 原 DDL、旧/现代库 fixture，连续校验 | 数据实现方向；主审复核 |
| SQL、内存、定位采用同一唯一顺序 | 实际 builder SQL + bundled SQLite，断言完整 ID 序列及 target ID | 数据方向与最终测试方向 |
| 移动一次越过正确邻居 | 组/普通交错、过滤隐藏行、相同键、连续小间距移动 | 数据实现方向 |
| 旧查询/计数/定位消息不污染当前视图 | 使用实际代次逻辑的可控交错测试 + 提交/消息调用链审查 | 查询实现方向；架构审查 |
| 部分缓存不再局部重排 | 检查全部旧排序入口；分页/选择回归 | 查询实现方向 |
| 任务不受全局设置恢复时机影响 | 任务快照测试及 Ctrl-C/普通粘贴调用链检查 | 配置与粘贴方向 |
| 设置重启行为正确 | LoadSettings/setter 回归及 Windows INI/注册表清单 | 配置方向 |
| 性能改善且顺序不变 | SQLite 计划/合成历史，结果 ID 对比 | 最终测试方向 |

避免用复制实现的模型作为唯一通过依据。每项关键逻辑尽可能调用生产 seam 或真实 SQL；不能在当前环境执行的 MFC 交互由源码审查和明确的 Windows 验收补充。

## Windows 最终验收

1. 使用数据库副本验证旧库升级、现代置顶值 `1,0,-1` 连续重启、失败迁移恢复。
2. 主列表、组内、收藏、类型搜索分别执行 GoToEntry，覆盖完整同键和跨页同键，检查目标 ID 与实际粘贴内容。
3. 深页加载期间连续切换搜索、分组、类型、收藏，隐藏并重开窗口，确认无旧条目、旧计数或错误定位。分别在恢复查询完成前、完成但 `SelectionReady` 尚未应用时隐藏；相同视图应恢复原 ID，新视图不得带入旧快照。
4. 只加载前缀、仅加载首尾、完整加载三种状态下执行所有排序命令；无重复/遗漏，选中 ID 和焦点正确。选中 A、B 并用 Ctrl 导航把焦点移到未选中的 C，延迟恢复后连续发送粘贴刷新，确认仍选中 A、B 且焦点保留在 C；再用新定位目标覆盖待恢复请求。
5. 组/普通项交错、隐藏邻居、多选、空/单项、首尾边界以及反复21次以上移动，检查保存与刷新一致。首两项上移、末两项下移应保持原序；中间连续与间隔多选移动后重新打开，确认持久化顺序一致。
6. 两个收藏入口、组快捷键、Replace Top Sticky、Quick Paste 列升降序分别验证。
7. INI 与注册表验证刷新设置缺省/true/false、重启恢复、SupportAllTypes 不串改刷新；延迟 worker 验证两种更新选项四种组合。
8. 执行 `msbuild CP_Main_10.sln /p:Configuration=Release /p:Platform=x64` 和 CI 测试；测量冷/暖缓存的首页、COUNT、深页、GoToEntry及操作中界面响应。

## 执行结果

### 2026-12-06 首轮验收结论：暂不通过

本次按主机日期 **2026-12-06，UTC+08:00** 验收 `/tmp/opencode/` 当天工作。验收开始时共有 **86 个文件、9 个非空工作目录，合计约 120.64 MiB**，全部属于 Ditto 排序审计与修复；只含空子目录的 `ditto-sort-repair-tools` 不计作交付物。当天目录之外的历史工作不在本次范围内。

修复已包含一次性排序迁移、唯一 ID 决胜键、真实 SQLite 移动事务、查询代次、异步定位与选择恢复、粘贴策略快照、设置缓存修正，以及项目和 CI 注册。**这些修改尚不能整体验收通过：多选边界移动仍会反转选中项顺序，另外两条 UI 调用链会丢失待恢复选择或独立焦点。** 六项可直接在 Linux 运行的项目测试通过，不代表 Windows 构建和交互验收通过。

源码仍位于隔离工作树 `/root/github_open/Ditto/.slim/worktrees/sort-consistency`，分支 `fix/sort-consistency`，基线仍为 `adc1978478b30ecb000e6bd1bec9efa838b4aa3d`。本次只补充验收记录，没有修改产品代码、提交、合并或推送；主工作树 `master` 保持干净。旧审计证据没有覆盖，新证据写入 `/tmp/opencode/ditto-sort-acceptance-20261206/`。

### 当天交付物逐目录验收

以下目录均相对于 `/tmp/opencode/`。旧缺陷探针成功复现问题，只能作为诊断证据，不能作为修复通过的证据。

| 目录 | 文件数 | 验收判断与证据边界 |
|---|---:|---|
| `ditto-sort-audit-main` | 7 | 接受为缺陷分析材料。报告、SQL 探针和日志对应；部分退出码只记在报告中，缺独立命令清单。不能据此证明现态修复正确。 |
| `ditto-sort-audit-comparators` | 24 | 接受为基线比较器和缓存缺陷证据。六条命令退出 0，日志齐全；四份源码哈希与基线匹配，两份原二进制哈希匹配。使用替代 CString 的提取探针，不替代 MFC 实测。 |
| `ditto-sort-audit-perf` | 6 | 有边界接受性能分析。保留了 SQL、计划和中位数，但缺完整命令退出码、构建日志及七次原始计时。十万条 fixture 后来已加入统计信息，不能直接把现态数据库当成最初无统计基线；本次在副本重建该条件后复测。 |
| `ditto-sort-audit-edges` | 2 | 接受为浮点中点舍入问题的补充证据。脚本与日志存在；使用宿主 SQLite 3.45.1，退出 0 缺独立进程记录。当前生产排序接口已另用 bundled SQLite 验证。 |
| `ditto-sort-audit-tests` | 15 | 接受为基线测试和定位错误证据。六条命令退出 0；目标 ID 探针退出 1，准确表示旧实现不满足目标 ID 断言，并非修复通过。 |
| `ditto-sort-repair-db` | 15 | 已覆盖范围通过。真实生产接口验证迁移幂等、失败回滚、共享连接互斥、移动精度、分页 ID、位置与索引计划。当前补充多选探针揭示的是调用方组合操作缺口，原测试没有覆盖。 |
| `ditto-sort-repair-list` | 8 | **不通过**。状态测试通过，归档 `list.diff` 与当前五个已跟踪 UI 文件差异一致；原 manifest 中未完成的通知调用链审查现已核对，发现下述三项待修问题。新增头文件和测试不在普通 diff 中，已另外核对。 |
| `ditto-sort-repair-paste` | 6 | 快照与设置的已测范围通过。当前源码检查及测试重新执行成功；连续通知与列表选择恢复的集成仍受第 3 项问题阻塞。INI/注册表及线程调度需要 Windows 实测。 |
| `ditto-sort-repair-main` | 3 | Quick Paste 升降序比较器探针重新编译、执行均退出 0，提取函数与现态源码一致；只证明比较方向，不能代替列点击交互验收。 |

完整路径、字节数、修改时间和 SHA-256 保存在 `ditto-sort-acceptance-20261206/handoff-artifacts.json`，避免后续把不同版本的日志和产物混为一组。

### 首轮验收发现的三个问题

1. **首尾边界上的多选上移／下移会反转相对顺序。**

   `src/QPasteWnd.cpp:4759-4817` 逐个对选中 ID 调用 `MoveDown/MoveUp`。`src/ClipOrder.h:165-172` 查询邻居时不知道其他选中 ID：顺序为 `A,B,C` 时，选中 `A,B` 上移，A 在边界不动，B 却与 A 交换，落库成为 `B,A,C`；选中 `B,C` 下移同理成为 `A,C,B`。

   本次 `multiselect_boundary.cpp` 采用 UI 的遍历顺序直接调用生产 `ClipOrder::Move`，链接仓库 SQLite 3.53.2，编译退出 **0**、验收断言退出 **1**：

   ```text
   top pair move up: FAIL; expected [1,2,3], actual [2,1,3]
   bottom pair move down: FAIL; expected [1,2,3], actual [1,3,2]
   ```

   修复必须让批量移动识别选中集合，使已经抵达分区边界的选中项不被后续选中项跨越，同时保持一次操作和持久化顺序一致；补充这两项边界回归。只调整遍历方向不够。

2. **异步选择恢复期间隐藏窗口，会丢失唯一的待恢复 ID 和焦点。**

   `src/QPasteWnd.cpp:1755-1759` 先把恢复目标存入请求，再清空控件。若隐藏发生在 `SelectionReady` 应用前，`:979` 调用 `InvalidateListQuery()`，最终由 `src/ListRequestState.h:38-47` 清除恢复 ID 和焦点，隐藏路径没有另存快照。

   在顶层深页多选、全局 `m_FocusID == -1` 时触发排序或粘贴重查，随后在上述窗口隐藏并重开，就没有选择快照可恢复。取消旧代次仍然必要；修复应在失效前保存当前视图的待恢复 ID／焦点，而不是复用过时查询结果。源码调用链已确认状态丢失；Windows 需延迟 worker 验证具体界面表现。

3. **连续逐 ID 粘贴刷新会丢失不属于选中集合的独立焦点。**

   通知链为 `src/ProcessPaste.cpp:263-267` → `src/CP_Main.cpp:719-731` → `src/QPasteWnd.cpp:1335-1367`。普通多选通过 `RestoreIds()` 延续，不会简单缩成最后一个消息 ID；但 `FillList` 在 `:1581` 只保留同时属于选中集合的 `pendingFocusId`。

   窗口保持显示并开启粘贴后刷新，选中 A、B，焦点在未选中的 C；若第二条通知先于第一次选择恢复到达，选择集合仍为 A、B，焦点 C 却被丢弃。生产状态及 `tests/test_list_request_state.cpp:51-58` 明确支持独立焦点，缺口在 UI 层。应独立传递待恢复焦点，并验证连续刷新交错；不能把它描述成已经通过的集成行为，也不能据此声称旧实现所有相关场景正确。

### 本次自动验证及精确证据

所有命令从隔离工作树执行。完整命令、工作目录、退出码、耗时和日志路径见 `/tmp/opencode/ditto-sort-acceptance-20261206/manifest.json`；测试输入哈希见同目录 `source-sha256.json`。验证期间产品源码没有变化。

从干净检出复现项目测试时，先创建仓库内的临时输出目录：

```bash
mkdir -p build/sort-checks
gcc -O0 -c src/sqlite/sqlite3mc_amalgamation.c \
  -o build/sort-checks/sqlite3mc.o -pthread
g++ -std=c++17 -Wall -Wextra -Wpedantic -I src tests/test_clip_order.cpp \
  build/sort-checks/sqlite3mc.o -pthread -ldl -lm \
  -o build/sort-checks/test_clip_order
g++ -std=c++17 -Wall -Wextra -Wpedantic -I src tests/test_clip_order_query_helpers.cpp \
  build/sort-checks/sqlite3mc.o -pthread -ldl -lm \
  -o build/sort-checks/test_clip_order_query_helpers
for name in test_list_query_builder test_list_request_state test_paste_update_decision \
    test_delete_clip_data_sort test_clip_duplicate test_clip_row_flags test_list_layout_math; do
  g++ -std=c++17 -Wall -Wextra -Wpedantic -I src "tests/${name}.cpp" \
    -o "build/sort-checks/${name}"
done
build/sort-checks/test_clip_order
build/sort-checks/test_clip_order_query_helpers
build/sort-checks/test_list_query_builder
build/sort-checks/test_list_request_state
build/sort-checks/test_paste_update_decision
build/sort-checks/test_delete_clip_data_sort
build/sort-checks/test_clip_duplicate
build/sort-checks/test_clip_row_flags
build/sort-checks/test_list_layout_math
```

The `/tmp/opencode/...` logs and scripts cited below are historical evidence from the original review run. They are not required inputs for a clean-checkout reproduction.

| 检查 | 结果 | 本次日志 |
|---|---|---|
| `test_clip_order` | 编译、执行均 0；bundled SQLite 3.53.2 | `test_clip_order_compile.log`、`test_clip_order_run.log` |
| `test_clip_order_query_helpers` | 本工作树按上述命令编译、执行通过；bundled SQLite 3.53.2 | 上方仓库相对命令 |
| `test_list_query_builder` | 编译、执行均 0 | `test_list_query_builder_compile.log`、`test_list_query_builder_run.log` |
| `test_list_request_state` | 编译、执行均 0；不覆盖全部 UI 交错 | `test_list_request_state_compile.log`、`test_list_request_state_run.log` |
| `test_paste_update_decision` | 编译、执行均 0 | `test_paste_update_decision_compile.log`、`test_paste_update_decision_run.log` |
| `test_clip_row_flags`、`test_list_layout_math` | 各自编译、执行均 0 | 对应 `*_compile.log`、`*_run.log` |
| `test_theme_colors`、`test_theme_tokens` | 编译各退出 1：缺 `windows.h`；未执行 | 对应 `*_compile.log` |
| `test_xml_file_load`、`test_xml_parity` | 依赖 Win32；未编译、未执行 | 环境限制记录在 `environment.json` |
| `python3 /tmp/opencode/ditto-sort-repair-paste/verify_paste_source.py` | 0；设置、快照调用及实际 SQL 源码检查，SQL 辅助验证使用宿主 SQLite 3.45.1 | `paste_source_check.log` |
| Quick Paste 提取探针 | 编译、执行均 0 | `quickpaste_direction_compile.log`、`quickpaste_direction_run.log` |
| `python3 /tmp/opencode/ditto-sort-acceptance-20261206/verify_registration.py` | 0；143 个顶层 cpp、161 个头文件注册，3 个新头文件的 project/filters 唯一注册，10 项测试 CI 入口及资源 ID 检查 | `registration_check.log` |
| `git diff --check` | 0 | `diff_check.log` |
| 多选边界生产接口验收探针 | 编译 0，执行 **1**；属于真实待修问题 | `multiselect_boundary_compile.log`、`multiselect_boundary_run.log` |

成功编译的六项项目测试没有编译诊断。当前没有 PowerShell，因此项目／资源检查采用按仓库规则实现的 Python 等价检查；**没有声称运行过仓库的两个 `.ps1` 脚本**。

### 性能对照与证据漂移处理

本次使用旧审计的十万条合成历史库副本和 SQLite 3.53.2，每项预热后计时七次，记录中位数。先确认原库已有 `sqlite_stat1` 的 13 行统计；直接重跑旧 SQL 时已有索引扫描，不能再称为“优化前”。因此只在验收副本执行 `DELETE FROM sqlite_stat1; ANALYZE sqlite_schema` 重建无统计条件，再比较旧 SQL 与当前查询构造器生成的 SQL，并执行生产使用的 `PRAGMA optimize=0x10002`。原 fixture 的 SHA-256 保持不变。

| 场景 | 无统计旧 SQL | 有统计当前 SQL |
|---|---:|---:|
| 全部＋组，首页 50 项 | 23.403 ms | 0.039 ms |
| GoToEntry 位置查询 | 50.802 ms | 38.620 ms |
| 仅顶层，首页 50 项 | 0.041 ms | 0.049 ms |
| 仅顶层，深页 OFFSET 69950 | 4.819 ms | 4.789 ms |
| 仅顶层 COUNT | 5.202 ms | 5.149 ms |
| 当前批量恢复 3 个 ID | — | 41.726 ms |

旧审计中的 `default_*` 实际指“仅顶层”，不是程序默认设置。这里只把大幅消除临时排序作为性能证据，不对小幅计时波动宣称改善。全部＋组的计划由 `MULTI-INDEX OR` 加 `TEMP B-TREE FOR ORDER BY` 改为 `SCAN Main USING INDEX Main_TopLevel`，未新增索引；首页、深页、COUNT、GoToEntry 和恢复位置的 ID／结果断言均通过。

可复查命令为 `python3 /tmp/opencode/ditto-sort-acceptance-20261206/verify_performance.py`，退出 **0**。最终结果见 `performance.json`、`performance-controlled-statistics.log`；第一次带已有统计的测量另存为 `performance-with-existing-statistics.json`，不用于上述优化前后比较。

### 通过条件与未验证边界

修复上述三个问题后，应重新验证受影响的批量移动、隐藏重开和连续刷新路径，再执行前文 Windows 清单。当前没有执行 MSVC/MFC 构建、Windows 实际 UI、INI／注册表持久化、冷磁盘或真实用户数据库测试；源码审查没有发现确定的新 API／消息签名编译错误，但不能替代编译结果。

首轮验收结论为 **暂不通过，不建议合并**。首轮验收没有安装依赖、删除旧证据、修改用户数据库或改动产品代码；当时所有原修复保持未提交。

### 2026-12-06 继续修复：验证范围

本轮针对上述三个阻塞项修改产品代码，原审计和首轮验收记录保留。新命令、日志和结果统一保存至 `/tmp/opencode/ditto-sort-followup-20261206/`；开始修改前已保存工作树差异、源码副本及旧证据 SHA-256，以区分本轮增量与此前修复。

批量移动在一个 SQLite 事务内处理选中集合，验证首尾边界、连续及不连续多选、过滤与分区、同值重编号，以及中途失败后的整体回滚。选择恢复验证隐藏前后的请求代次、尚未应用的恢复结果、连续刷新中的独立焦点，以及新选择覆盖旧快照。状态测试之外还需核对 UI 调用是否采用同一生产逻辑。

所有修改汇合后运行六项可用项目测试、项目／资源注册等价检查及差异检查。未变的排序查询、比较器和性能结果经输入哈希核对后沿用；不把 Linux 检查计作 MSVC/MFC 构建或 Windows 交互验收。最终结果见本节末尾。

批量移动已改为 `CClip::MoveSelection` → `ClipOrder::MoveSelection`：事务先按当前视图顺序整理选中 ID，随后上移正序、下移逆序处理。相邻项同属选中集合时停止该项移动，防止越过已到边界的选中项；正常交换和必要的同值重编号共用原实现。单项 `ClipOrder::Move` 保留接口并转入相同事务路径。

`test_clip_order` 已补充 32 个场景，涵盖无序／重复输入、边界不写库、连续和间隔选择、主／组字段、置顶与普通分区、筛选隐藏行、同值重编号，以及后续移动失败时回滚此前交换。另有批量操作拒绝加入其他调用方事务的检查。聚焦编译、执行及差异检查均退出 0，证据见 `ditto-sort-followup-20261206/movement/manifest.json`；最终汇合状态再次执行了该项目测试。

独立验收探针复用首轮的 `A,B,C` 数据，改为调用新的生产批量接口，而不是继续模拟已移除的逐项 UI 循环。首两项上移、末两项下移均保持 `[1,2,3]`，返回未移动，编译及执行均退出 0。另一探针为四项列表的全部 16 种选中集合列出独立期望序列，组合两个方向、主／组字段、置顶／普通、同值／不同值，并传入逆序重复 ID；**256 个组合全部通过**。证据见 `probe-manifest.json`、`multiselect_boundary_run.log` 和 `multiselect_all_subsets_run.log`。首轮失败探针和日志未覆盖。

选择恢复使用 `ListRequest::RestoreSnapshot` 独立保存待恢复 ID、焦点和焦点意图。隐藏以及隐藏期间的刷新保留快照，但仍清除旧请求、位置结果并递增代次；重新显示只要存在待恢复快照就重查。`FillList` 仅在没有新指定选择／焦点、控件尚无有效选择／焦点且完整查询 SQL 相同时采用快照，避免新视图或显式定位沿用旧目标。连续粘贴消息不再把待恢复 ID 伪装成新指定选择，因此未选中的独立焦点和焦点意图一起保留。

恢复应用后清空快照中的 ID、焦点和意图，同时保留本代已处理恢复的标记，避免稍后的 COUNT 又默认选中首行。新测试覆盖查询完成前隐藏、结果就绪但应用前隐藏、连续三次刷新、独立／仅焦点、新目标覆盖、重复或过时完成、空结果和消费后的清理。UI 两个上下移动入口已统一调用批量接口；旧 `CClip::MoveUp/MoveDown` 与 `RestoreFocusId` 调用已移除。

### 本轮最终复验结果与交付边界

历史复验曾由 `/tmp/opencode/ditto-sort-followup-20261206/run_final_checks.py` 执行并退出 **0**。该脚本和其探针输入不在仓库中，因此维护者不能从干净检出直接重跑这条命令。下表中的 `/tmp` 日志属于历史证据，项目测试应使用上面的仓库相对命令。

| 检查 | 最终结果 | 证据（相对于 `/tmp/opencode/ditto-sort-followup-20261206/`） |
|---|---|---|
| `test_clip_order`、`test_list_request_state`、`test_list_query_builder`、`test_paste_update_decision`、`test_clip_row_flags`、`test_list_layout_math` | 六项各自编译、执行均 0 | `manifest.json`、对应 `*_compile.log` 与 `*_run.log` |
| 首两项上移／末两项下移 | 两项均保持 `[1,2,3]`，编译及执行均 0 | `probe-manifest.json`、`multiselect_boundary_run.log` |
| 全部选中子集组合 | 256 个组合通过，编译及执行均 0；最终检查核对输入未变后沿用 | `probe-input-sha256.json`、`multiselect_all_subsets_run.log` |
| 恢复状态与 UI 调用链 | 聚焦生产状态测试、源码检查均 0；人工核对所有失效与恢复入口 | `restoration/state-validation.json`、`restoration/source-validation.json`、`source-review.json` |
| 项目／资源注册等价检查 | 0；143 个 cpp、161 个头文件、三个新头文件及 10 个 CI 测试入口完整 | `registration_check.log` |
| 粘贴快照与设置源码检查 | 0；保持既有策略和通知顺序 | `paste_source_check.log` |
| `git diff --check` | 0 | `diff_check.log` |

`test-input-sha256.json` 记录最终测试输入；`reused-evidence.json` 记录沿用的比较器、设置、查询和性能证据。`ClipOrder::UpgradeSortSchema` 与 `Optimize` 的实现同首轮逐字一致，本轮没有重测性能，也没有对批量移动的端到端耗时作出新声明。`prior-evidence-sha256.json` 核对原审计及首轮验收合计 **134 个文件**，全部保持原字节内容。

本轮只增量修改八个产品／测试文件及本文档，其他既有修复保持原内容。完整修复代码、项目／CI 注册和记录以 `fix/sort-consistency` 的本地检查点交付；原 `.gitignore` 中工作树工具目录规则保留为独立的未提交改动。没有合并、推送或发布。

**当前结论：三个已知阻塞项完成修复，可用自动验证通过；Windows 最终验收待完成。** 两项主题测试和两项 XML 测试仍受 Windows 环境限制，本轮没有重复尝试；也没有执行 MSVC/MFC 构建、实际隐藏／重开／连续粘贴交互、INI／注册表持久化、冷磁盘或真实用户数据库测试。源码和生产状态测试支持修复结论，但不替代前述 Windows 清单，因此不将本轮记录标记为整体验收通过。
