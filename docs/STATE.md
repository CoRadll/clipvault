# ClipVault 项目状态

> 开工先读这个文件。它记录：项目是什么、做到哪了、下一步做什么。

## 项目

Windows 剪贴板历史管理器。常驻后台记录剪贴板文本，热键唤起浮层，输入过滤，点击粘回。

- 仓库：https://github.com/CoRadll/clipvault
- 本地路径：`apps/clipvault/`（在 personal-project 工作区内）

## 技术栈

| 项 | 选择 |
|---|---|
| 语言 | C++20 |
| 编译器 | MSVC 19.34（VS 2022 17.4，装在 `D:\Visual studio`） |
| 构建 | CMake 4.2 + Ninja（VS 自带） |
| 依赖 | SQLite 3.54.1 amalgamation、Catch2 3.16.1 amalgamated，都 vendor 在 `external/` |
| 平台 | 仅 Windows |

## 目录结构

```
include/clipvault/
  core/              纯逻辑，禁止 include windows.h
  platform/win32/    Win32 实现
src/
  core/              与 include 同构
  platform/win32/
tests/               单元测试
external/            vendor 的第三方源码
docs/                本目录
.github/workflows/   CI 配置
```

## 构建

```
build.bat           构建
build.bat test      构建 + 跑测试
build.bat clean     清空 build 目录重新构建
```

`build.bat` 内部会调 vcvars，所以在任何终端里执行都行。

构建目标四个：`third_party_sqlite3`、`clipvault_core`（静态库），`clipvault`、`clipvault_tests`（可执行）。

CI：每次 push 到 main 会在 `windows-latest` 上构建并跑测试。

## 里程碑

- **M0 工程基线** ✅ 能编译、能测试、CI 能跑
- **M1 能日常使用** ✅ 复制 → 热键唤出 → 列表看到 → 点一条写回 → 托盘常驻
- **M2 好用**（进行中）—— 滚动 ✅、时间小字 ✅、关键词过滤（已砍掉，见 `DECISIONS.md` U7）、收藏（数据层 ✅，视图未做）、星标 ✅、垃圾桶（图标 ✅，动作未接）
- **M3 给别人用** —— 数据库路径、配置持久化、文档、发布

M1 已经能日常用了。M2/M3 是方向，不占当前排期。

## 模块状态

| 模块 | 位置 | 状态 |
|---|---|---|
| textNormalize | core | 完成，11 个用例 |
| textPreview | core | 完成，11 个用例（去首部空白 + UTF-8 边界截断） |
| clipRecord | core | 完成（字段定义） |
| clipStore | core | 完成，9 个用例（insert / trimTo / recent） |
| mainWindow | platform/win32 | 窗口、拖动、圆角、双色背景完成 |
| clipboardReader | platform/win32 | 监听 + 读取 + 归一化 + 入库完成 |
| CI | `.github/workflows/ci.yml` | 构建 + 跑测试 |
| 收藏库 | core | 完成：并进 `ClipStore`，`favorite` / `unfavorite` / `favorites` + 6 个用例；`remove` 只有声明 |
| UI 列表显示 | platform/win32 | 完成：卡片列表、空状态、悬停/按下反馈、双缓冲 |
| 全局热键 | platform/win32 | 完成：Ctrl+Alt+V 唤出，ESC / 失焦收起 |
| 托盘图标 | platform/win32 | 完成：右键退出；挂不上时降级为窗口常显 |
| 单实例 | platform/win32 | 完成：命名互斥体，第二个实例只唤起已有窗口 |
| 滚动 | platform/win32 | 完成：像素滚动 + 右侧细滚动条（只指示、不可拖），滚轮一格 60px |
| 时间角标 | core + platform | 完成：`last_used_at` 分档（刚刚 / 分钟 / 小时 / 昨天 / 月日），右侧独立信息列 9px 浅灰 |
| 动作图标 | platform/win32 | 星标完成（悬停显示、点击切换、实心灰）；垃圾桶只有图标，点击未接线 |

## 下一步

M2 收尾还剩两件事，另有一项留给最后的 UI 微调。

### 已完成（2026-12-02）

- 收藏数据层：`favorite(id)` / `unfavorite(content)` / `favorites()` 全部实现，41 个用例全绿
- 星标：悬停行显示，点击切换收藏，已收藏画实心灰
- 垃圾桶：悬停行显示，**动作还没接**（`ClipStore::remove` 尚未实现）
- 方案 B 定稿：收藏只存 `favorites`，`clips` 是纯临时区，`trimTo` 不豁免（见 `DECISIONS.md` D4）

### 待做

| # | 任务 | 依赖 / 要点 |
|---|---|---|
| 1 | 收藏视图 | 切换入口（快捷键或顶部按钮未定）；数据源在 `clips.recent()` 和 `favorites()` 之间切；行要记住来源 |
| 2 | 删除接线 | 先实现 `ClipStore::remove(id)`，再接垃圾桶的点击 |
| 3 | UI 微调 | 等整体完成再做，参数集中在 [`UI-PARAMS.md`](UI-PARAMS.md) |

### 注意

- 收藏视图里取消收藏传 content，不是 id；`unfavorite` 接口就是按内容删的
- `clips.id` 和 `favorites.id` 各自自增，列表行必须记住来源
- 删除语义已定为「彻底删除」（clips 行 + favorites 同内容）

### `ClipStore::remove` 的关键 SQL

```sql
-- 删除：先删 favorites 同内容，再删 clips。
-- 顺序不能反：clips 行删掉后，子查询就查不到内容了
DELETE FROM favorites WHERE content = (SELECT content FROM clips WHERE id = ?1);
DELETE FROM clips WHERE id = ?1;
```

```cpp
// 事务：BEGIN IMMEDIATE 一开始就拿写锁，避免和别的连接交错。
// 注意异常路径：只写 BEGIN 不写 ROLLBACK，语句抛出去时事务会一直挂着。
sqlite3_exec(db_, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr);
// ... 两条语句都成功 ...
sqlite3_exec(db_, "COMMIT", nullptr, nullptr, nullptr);
// 任何一步失败：先 ROLLBACK，再把异常抛出去
```

建议把 `COMMIT` / `ROLLBACK` 包成一个小的 RAII 对象（构造时 `BEGIN`，析构时按是否已提交决定 `COMMIT` / `ROLLBACK`），否则每个抛异常的分支都要记得回滚。

### 关键词过滤的去向

原计划在收藏之前，已决定砍掉：剪贴板是临时保管，长期保存靠收藏，100 条上限加上滚动够用。理由和触发条件见 `DECISIONS.md` U7。

M2 的验收标准：日常用起来不用回翻文档，也不会误操作。

## 工作约定

- 每次协作收尾时更新本文件的「模块状态」和「下一步」
- 出现新的架构决定时，在 `DECISIONS.md` 对应分类末尾追加一条
- **收尾时一并给出建议的提交信息**。提交由用户手动执行，agent 只负责给建议、不代提交

## 未决问题

- **数据库路径**：已定使用相对路径 `clips.db`（落在工作目录）。正式分发前要改成 exe 同目录（用 `GetModuleFileNameW`）或 `LOCALAPPDATA`
- **收藏视图**：数据源、切换入口、行来源标识都还没定，详见「下一步」
- **窗口总在最前**（`WS_EX_TOPMOST`）会挡住其他窗口，调试时不方便
- **预览截断长度**：`kPreviewBytes` 是 300，对中文约 100 字，远超两行能显示的量，多出的部分截进来又被 `DrawTextW` 裁掉
- **托盘图标还是系统默认**：现在用 `IDI_APPLICATION` 占位，要换成自己的 `.ico`
- **`SetForegroundWindow` 可能被前台锁拒绝**：实测目前可用，但没有处理失败的情况

## 踩过的坑

1. 没调 vcvars 就构建 → `LNK1104 无法打开 kernel32.lib`
2. CMake 缓存被污染（`CMAKE_MAKE_PROGRAM-NOTFOUND`）→ 必须删掉整个 `build/` 重新配置
3. MSVC 默认不定义 `UNICODE` 宏 → `IDC_ARROW` 展开成 ANSI 版，与 `LoadCursorW` 类型不匹配
4. `switch` 的某个 `case` 里声明变量，必须用大括号包住，否则报 C2361
5. 构造函数抛异常时析构函数不执行，已获取的资源必须手动释放
6. VS Code 的 IntelliSense 会误报（`starts_with` 找不到、函数重载冲突），以 `cl` 编译结果为准
7. `std::min` / `std::max` 撞上 windows.h 的 `min`/`max` 宏 → C2589，`CMakeLists.txt` 给 target 加 `NOMINMAX`
8. 改了源文件但 ninja 不重编 → 现象是「改完代码、构建显示成功、跑起来还是旧行为」。原因是编辑工具改了内容却没更新 mtime，ninja 只看 mtime，认为 `.obj` 比源文件新就跳过。处理：删掉对应的 `.obj` 再构建（实测比 `build.bat clean` 快得多），确认时看构建日志里有没有 `Building CXX object ...` 那一行
9. 点击条目时卡片「闪一下」→ 单缓冲直接往窗口 DC 上画，顺序是「整片铺底色 → 再画卡片」，两步之间卡片处于消失状态。处理：`WM_PAINT` 里建内存 DC + 兼容位图，全部画完再 `BitBlt` 一次性贴屏。注意 `DeleteObject(位图)` 之前必须先 `SelectObject` 换回原位图
10. 鼠标拖出窗口再松开，按下态会一直挂着 → 没有捕获时窗口收不到 `WM_LBUTTONUP`。想用 `WM_MOUSEMOVE` 里查 `MK_LBUTTON` 打补丁没用，因为鼠标在窗口外时根本收不到移动消息。正确做法是按下时 `SetCapture`、松开时 `ReleaseCapture`，`WM_DESTROY` 里再兜底释放一次
11. 拖动窗口时列表高亮乱跳 → 按住顶部拖窗口是系统自己的移动循环，但期间**照样往窗口送 `WM_MOUSEMOVE`**；窗口跟着鼠标跑，鼠标相对窗口的位置一直在变，换算出来的条目也跟着变。处理：`WM_MOUSEMOVE` 开头加 `if (wParam & MK_LBUTTON) return 0;`，按住时不更新悬停。代价是松手后要再移动一次鼠标，高亮才跟上来
12. 托盘静默失败，`Shell_NotifyIcon(NIM_ADD)` 返回 0 → 用 `icacls <exe>` 看到 `Mandatory Label\Low Mandatory Level`。exe 被打上 Low 完整性标签后，进程也被降级成 Low，UIPI 不允许低完整性进程向 Medium 的任务栏发消息。根因是祖先目录带这个标签并 `(OI)(CI)` 继承下来。修法：`icacls <目录> /setintegritylevel (OI)(CI)Medium /T`，**需要管理员权限**（普通令牌只有 `SeChangeNotifyPrivilege`，没有 `SeRelabelPrivilege`）
13. 双击后什么都没出现，事件日志里是 `ucrtbased.dll` + 异常 `0x80000003` → 两个实例同时写同一个 `clips.db`，其中一方拿到 `SQLITE_BUSY`，`insert()` 抛的异常在 `WM_CLIPBOARDUPDATE` 里没接住，穿过消息循环直接 `abort()`（Debug CRT 下表现为断点）。修法：命名互斥体限制单实例 + 剪贴板通知的处理链套 try/catch
14. Windows 11 上托盘 `NIM_ADD` 成功但图标不显示 → 需要在 `NIM_ADD` 之后补 `NIM_SETVERSION`（值 `NOTIFYICON_VERSION_4`）。声明版本后右键消息从 `WM_RBUTTONUP` 变成 `WM_CONTEXTMENU`，两个都要处理
