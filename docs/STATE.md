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
- **M2 好用** ✅ 滚动、时间小字、收藏数据层、星标、垃圾桶；关键词过滤已砍掉
- **M3 完整可发布** ✅ 已完成：M3-1 ~ M3-8 全部完成，0.1.0 于 2026-12-21 发布（GitHub Release `v0.1.0`）

M3 的验收标准：一个没装过任何开发环境的人，下载 zip → 解压 → 双击 → 不报缺 DLL → 热键唤出 → 复制内容出现在列表 → 星标收藏 → 切到收藏视图能看见 → 在设置里改热键 → 窗口位置下次不变 → 数据在 `%LOCALAPPDATA%\ClipVault\`，删掉该目录即彻底清理。

M3 分八块，按顺序做：

| # | 任务 | 依赖 | 内容 |
|---|---|---|---|
| M3-1 | 存储路径 | — | 数据库改到 `%LOCALAPPDATA%\ClipVault\clips.db`：目录创建、路径 UTF-16→UTF-8、启动写权限自检并弹框 |
| M3-2 | 配置持久化 | M3-1 | 新增 `config.ini`（窗口位置、热键），托盘菜单加「打开数据目录」「打开设置文件」 |
| M3-3 | 视图框架 | M3-2 | 主窗口内视图切换（列表 / 收藏 / 设置），绘制与鼠标命中按视图分流 |
| M3-4 | 设置面板 + 热键 | M3-3 | 4 个修饰键开关（最多两个）+ 主键网格；先注册新 id，成功才注销旧 id，失败保留旧值；含「打开数据目录」「打开设置文件」入口。**由用户实现，交互按 D U10** |
| M3-5 | 收藏视图 | M3-3 | 切换入口、`favorites()` 数据源、行来源标识、取消收藏与删除语义对齐 |
| M3-6 | 图标资源 | — | 多尺寸 `.ico` + `.rc`，窗口 / 托盘 / 任务栏图标，`VS_VERSION_INFO` |
| M3-7 | UI 微调 | M3-5、M3-6 | 时间小字与图标重叠、`kPreviewBytes` 冗余截断、同步 `UI-PARAMS.md` |
| M3-8 | 发布 | 全部 | Release preset + `/MT`、版本号、**手动**打 zip 发 GitHub Release、重写 README（已完成：`v0.1.0` 于 2026-12-21 发布，CI 通过，用户重启验证开机自启正常） |

顺序理由：M3-3 是 M3-4 / M3-5 的共同前置；M3-6 不依赖任何东西，但提前做会打乱视觉收尾，放在 UI 微调前紧挨着；M3-8 必须最后，zip 里要含最终形态。

## 模块状态

| 模块 | 位置 | 状态 |
|---|---|---|
| textNormalize | core | 完成，11 个用例 |
| textPreview | core | 完成，11 个用例（去首部空白 + UTF-8 边界截断） |
| clipRecord | core | 完成（字段定义） |
| clipStore | core | 完成，9 个用例（insert / trimTo / recent） |
| mainWindow | platform/win32 | 窗口（无边框圆角、顶部拖动条带 `kDragBarHeight=12`、可拖命中 y<18）、双缓冲绘制、仿玻璃背景与卡片、滚动完成 |
| clipboardReader | platform/win32 | 监听 + 读取 + 归一化 + 入库完成 |
| CI | `.github/workflows/ci.yml` | 构建 + 跑测试 |
| 收藏库 | core | 完成：并进 `ClipStore`，`favorite` / `unfavorite` / `favorites` / `remove`，用例在 `tests/test_favorites.cpp` |
| UI 列表显示 | platform/win32 | 完成：卡片列表、空状态、悬停/按下反馈、双缓冲 |
| 全局热键 | platform/win32 | 完成：Ctrl+Alt+V 唤出，ESC / 失焦收起 |
| 托盘图标 | platform/win32 | 完成：右键退出；挂不上时降级为窗口常显 |
| 单实例 | platform/win32 | 完成：命名互斥体，第二个实例只唤起已有窗口 |
| 滚动 | platform/win32 | 完成：像素滚动 + 右侧细滚动条（只指示、不可拖），滚轮一格 60px |
| 时间角标 | core + platform | 完成：`last_used_at` 分档（刚刚 / 分钟 / 小时 / 昨天 / 月日），右侧独立信息列 9px 浅灰；0.1.2 起列表/收藏视图可见期间由 30 秒窗口定时器只重算 timeText（不查库，不动滚动/悬停/按下状态），隐藏时与设置视图不刷新 |
| 动作图标 | platform/win32 | 完成：Segoe MDL2 Assets 字形（E734 空心星 / E735 实心星 / E74D 垃圾桶），14px、右对齐、纵向居中后下移 4px，悬停显示；点击切换收藏 / 彻底删除 |
| toUtf8 | core | 完成，8 个用例（UTF-16 码元 → 码点 → UTF-8 字节；含代理对、两种孤立代理、高代理后跟普通字符） |
| 数据目录 | platform/win32（`main.cpp`） | 完成：`%LOCALAPPDATA%\ClipVault\clips.db`，目录创建、UTF-16→UTF-8、打开失败弹 `MessageBoxW` |
| config | platform/win32 | 完成：`config.ini` 读写，缺字段回退默认；文件不存在时启动生成一份默认配置 |
| hotkey | core | 完成，11 个用例：配置字符串 ↔ `MOD_*` + VK，含大小写/空格、F1–F12、数字键、非法输入回退 |
| 窗口位置 | platform/win32 | 完成：启动从配置恢复、越界夹回主屏工作区、退出时保存 |
| 视图框架 | platform/win32 | 完成：`g_currentView`（列表 / 收藏 / 设置），顶部 tab 胶囊切换；列表与收藏共用 `g_rows`（按视图取数据源），切视图重建 |
| 设置视图 | platform/win32 | 完成：只读态卡片（当前快捷键、打开数据目录/设置文件、开机自启动复选框、左下角「退出 ClipVault」）；编辑态（修饰键最多 2 个、主键网格、实时预览）；确定（新 id 先注册成功再注销旧 id、写回 `config.ini`、占用红字提示）；恢复默认不做 |
| 收藏视图 | platform/win32 | 完成：`favorites()` 数据源、点击写回全文、星标取消收藏、垃圾桶按内容彻底删除；与列表共用绘制、滚动与命中逻辑 |
| 图标资源 | res/ | 完成：`clipvault.ico`（16~256 多尺寸）+ `clipvault.rc`（ID 101 图标、`VS_VERSION_INFO`，当前 0.1.2）；窗口类 / 窗口 / 托盘使用自有图标 |
| 开机自启动 | platform/win32 | 完成：`HKCU\...\Run` 值 `ClipVault`；启动读状态、勾选写/删值、旧路径自动校正、写失败保持界面状态 |
| 历史上限 | core | `kClipLimit = 200`（clips 上限；favorites 不设上限） |

## 下一步

M3 已全部完成，0.1.0 于 2026-12-21 发布：https://github.com/CoRadll/clipvault/releases/tag/v0.1.0

- 发布内容：`release` preset + `/MT` 静态 CRT + `project(... VERSION 0.1.0)` 对齐 rc；`README.md` 精简版（含数据位置与构建）；发布包说明 `README.txt`（UTF-8 带 BOM + CRLF）；`work\clipvault-0.1.0-win64.zip`（742,723 字节，SHA-256 `bc7c0289183b1f055f79a78b2900815cc8f7d444ff29a158ad0e178e71378d9a`）已作为 Release 附件上传，与本地 zip 一致
- 验收：Release 测试 80 用例、159 断言全绿，`dumpbin /dependents` 只见系统 DLL；CI run #19（提交 `1ad8f62`）成功；用户按发布包运行并重启验证开机自启正常
- 后续：进入日常使用；未签名导致的 SmartScreen「未知发布者」提示不影响功能，把代码签名作为可选项评估
- 2026-12-22：修复列表 / 收藏条目松手校验（补齐 R4）：松开点必须仍在按下时的目标上，否则取消。仅改 `mainWindow.cpp` 的 `WM_LBUTTONUP` 条目分支；用户实机复测通过。**0.1.1 已发布**：https://github.com/CoRadll/clipvault/releases/tag/v0.1.1
- 2026-12-29：**0.1.2 功能完成，待发布**。新增时间角标定时刷新：`ClipRow` 保存原始 `lastUsedAt`，新增 `refreshRowTimes()` 只按当前时间重算每行 `timeText`（同一 nowMs），`WM_TIMER` 每 30 秒触发、仅在窗口可见且处于列表/收藏视图时重绘；`WM_DESTROY` 里 `KillTimer`。仅改 `mainWindow.cpp`（rebuildRows 注释同步为 6 个调用点）。版本号 bump 到 0.1.2（`CMakeLists.txt`、`res/clipvault.rc`、`README.txt` 更新内容）。Debug 构建 + 测试 80 用例 / 159 断言全绿；实机截图验证：19:31:14 第一条「刚刚」→ 19:32:30 同一行变「1分钟前」，窗口与其它条目未动；Release 构建 0.1.2 通过、Release 测试同样全绿；尚未打 zip / 提交 / 发布。

### 已知风险

- `src/platform/win32/mainWindow.cpp` 现在两千多行，绘制、命中、滚动、设置、自启动全在里面，是回归最集中的地方
- M3-4 注册热键的顺序：先注册新 id，成功才注销旧 id；失败保留旧热键并提示「已占用」
- 布局量是单一来源：改 `kDragBarHeight` / `kListTopGap` 等要保证绘制、`hitTestRow`、`rowRectFor`、`maxScrollPx`、`visibleRowCount` 同步（都从 `contentBounds` 推导）
- `config.ini` 是 UTF-16 LE 带 BOM，手改别存成 UTF-8（踩坑 18）

### 收藏视图实现备忘

- 取消收藏传 content 不是 id（`unfavorite` 按内容删）；收藏视图用 `g_currentView == View::Favorites` 分派
- `ClipRow.content` 存全文（写回 / 取消收藏 / 删除都用它）；`text` 只是预览
- 删除语义「彻底删除」：`store.remove(content)` 同时删 clips 与 favorites 同内容

### 当前状态

- `build.bat test` 全绿：80 个用例、159 条断言（含 `modifierBit` / `keyVk` 映射测试，以及按内容删除的新用例）
- 2026-12-22：松手校验修复后 `build.bat test` 全绿（80 用例 / 159 断言，`mainWindow.cpp` 已重编并重新链接）—— 该行为无自动化用例，实机交互由用户复测
- Release 构建（0.1.1）：`build\release\clipvault.exe`（1,341,440 字节，`-MT` 静态 CRT，依赖仅系统 DLL，FileVersion / ProductVersion 均为 0.1.1，SHA-256 `42450c56023c13a88a9971964cff3591304561fed88f78e026a22d3f592cfd75`）；`build\release\clipvault_tests.exe` 同样 80 用例、159 断言全绿
- Release 构建（0.1.2）：`build\release\clipvault.exe`（1,341,952 字节，`-MT` 静态 CRT，依赖仅系统 DLL，FileVersion / ProductVersion 均为 0.1.2，SHA-256 `3865ec9400bf76e54f4c386f420172cc189ff47321fa404949c2b041f4496d68`）；Debug 与 Release 测试均 80 用例、159 断言全绿；定时刷新已实机截图验证（测试 Debug 实例已退出，已恢复 0.1.1 实例运行）
- 发布包（0.1.1，已发布）：工作区 `work\clipvault-0.1.1-win64.zip`（742,895 字节，SHA-256 `4cba40c580e5059230635e00e33d00cb18755af5e12e8412acf1ec12396675af`），顶层 `clipvault-0.1.1-win64/` 只含 `clipvault.exe`（MD5 `5A067DAAAFF8084DAAB30A40A1D70044`）/ `README.txt`（1,772 字节，UTF-8 带 BOM + CRLF，新增本版修复说明）/ `LICENSE`（1,064 字节）；已解压验证结构与哈希，exe 与 `build\release` 产物一致
- 已发布：GitHub Release `v0.1.0`（tag 指向提交 `1ad8f62`，非 draft、非 pre-release）；附件 `clipvault-0.1.0-win64.zip` 的 SHA-256 与本地 zip 一致；CI run #19 success
- 已发布：GitHub Release `v0.1.1`（tag 指向提交 `42d135f`，非 draft、非 pre-release，发布说明为本次松手校验修复）；附件 `clipvault-0.1.1-win64.zip` 742,895 字节，API digest `sha256:4cba40c5…75af` 与本地 zip 一致；CI run #22 success；本地 `main` 与 `origin/main` 均为 `42d135f`
- 版本号来源两处已同步：`CMakeLists.txt` 的 `project(... VERSION 0.1.2)` 与 `res/clipvault.rc` 的 `0,1,2,0` / `0.1.2`；`README.txt` 标题与更新内容同步到 0.1.2
- 数据库固定在 `%LOCALAPPDATA%\ClipVault\clips.db`；配置在同一目录的 `config.ini`
- 历史上限 `kClipLimit = 200`；列表预览截断 `kPreviewBytes = 100`
- 开机自启动写 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` 的 `ClipVault` 值（带引号 exe 路径），启动读状态、旧路径自动校正
- 热键从 `config.ini` 读，注册失败回退 `Ctrl+Alt+V`，默认也被占用时弹框提示
- 程序为 GUI 子系统，启动不弹控制台；调试时把 `main.cpp` 的 `kShowConsole` 改为 `true`
- SQLite 开了 WAL + `synchronous=NORMAL`，点击收藏 / 删除 / 写回不再因 fsync 卡顿

### 关键词过滤的去向

原计划在收藏之前，已决定砍掉：剪贴板是临时保管，长期保存靠收藏，200 条上限加上滚动够用。理由和触发条件见 `DECISIONS.md` U7。

M2 的验收标准：日常用起来不用回翻文档，也不会误操作。

## 工作约定

- 每次协作收尾时更新本文件的「模块状态」和「下一步」
- 出现新的架构决定时，在 `DECISIONS.md` 对应分类末尾追加一条
- **收尾时一并给出建议的提交信息**。提交由用户手动执行，agent 只负责给建议、不代提交

## 未决问题

- **窗口总在最前**（`WS_EX_TOPMOST`）会挡住其他窗口，调试时不方便 —— 保留，未列入 M3
- **`SetForegroundWindow` 可能被前台锁拒绝**：实测目前可用，但没有处理失败的情况 —— 保留，未列入 M3
- **已解决（M3-6 / M3-7）**：托盘图标已换自有图标；`kPreviewBytes` 已改 100；时间与图标重叠已通过图标改小、右对齐、下移解决
- **M3-8 已发布（2026-12-21）**：GitHub Release `v0.1.0` 对应提交 `1ad8f62`，附件与本地 zip 的 SHA-256 一致；用户重启验证开机自启正常
- **exe 未做代码签名（0.1.0）**：从 Release 下载的 zip/exe 带 Mark-of-the-Web，双击会弹 SmartScreen「未知发布者」；忽略后可正常运行，不影响开机自启（manifest 为 `asInvoker`，自启走 HKCU Run，不经过 SmartScreen 交互）。要消除提示需代码签名证书；临时可对文件「解除锁定」
- **系统要求 Win10 未实测**：`README.txt` 写 Windows 10 / 11（64 位），实机验收在 Win11
- **`config.ini` 编码**：程序写出的是 UTF-16 LE 带 BOM。Win32 profile API 不认 UTF-8 BOM，用户用会转成 UTF-8 的编辑器手改后，配置会全部读不到、回退默认 —— 见踩坑 18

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
15. SQLite 的错误大多是静默的（影响 0 行、类型不匹配都不报错）→ 写收藏数据层时反复踩了六个点：`prepare_v2` 返回值判断成 `SQLITE_DONE`（恒真，每次都进错误分支，应为 `SQLITE_OK`）；两条 SQL 拼进一个字符串，只编译第一条；`finalize` 放在 `step` 之前（顺序应为 `bind → step 存 rc → finalize → 判断 rc`）；漏 `bind` 让参数变 NULL，`WHERE id = NULL` 不匹配任何行但仍返回 `SQLITE_DONE`；`WHERE id = ?1` 却绑了文本，转整数失败当 0；多行字符串拼接漏逗号。**结论：测试是唯一可靠的验证手段**
16. 删除原先按 `clips.id` 查内容再删（必须先删 favorites 再删 clips）→ 后来 `remove` 重构为**按 content 删除**（两表 content 都 UNIQUE），两条 `DELETE ... WHERE content = ?1` 无先后依赖，这个顺序坑不再存在；现在调用方必须传全文，不能传预览文本
17. 去掉控制台窗口不能只靠 `ShowWindow(SW_HIDE)` → 那只能隐藏已创建的窗口，启动瞬间仍会闪。要从链接子系统上就不分配：`CMakeLists` 加 `/SUBSYSTEM:WINDOWS`，**同时必须加 `/ENTRY:mainCRTStartup`**，否则链接器期望 `WinMain` 而找不到入口
18. 手改 `config.ini` 后配置不生效 → 编辑器把文件存成了 UTF-8 with BOM（`EF BB BF`）。Win32 profile API 不认 BOM，把 BOM 当成段名的第一个字符，`[window]` 匹配不上，所有字段静默回退默认。**现象是「改了配置、重启、毫无变化」，不报错**。验证方法：`[System.IO.File]::ReadAllBytes($cfg)[0..2]` 看是否 `EF BB BF`。规避：用程序自己生成的文件（UTF-16 LE），用手写 UTF-8 的编辑器（VS Code 等）编辑时选「另存为 UTF-16 LE」
19. 列表分支自己算 `contentTop` 把 tab 栏盖住 → 加顶部 tab 栏后 `contentBounds` 下移了，但 `WM_PAINT` 的列表分支里还有一份本地 `contentTop = kMargin + kDragBarHeight`，卡片从 y=38 开始画，正好盖住 38–62 的 tab 栏。空库时看不出来，一有数据 tab 整条消失。**布局量只留一个来源**——重复算的副本不会跟着工具函数改；测试全绿也看不出 UI 坑，只能靠截图
20. `WNDCLASSW` 没有 `hIconSm` 字段 → 要用小图标只能换成 `WNDCLASSEXW` + `RegisterClassExW`（记得填 `wc.cbSize = sizeof(wc)`）；创建窗口后再 `WM_SETICON` 设一遍大/小图标
21. `.rc` 里 `IDI_CLIPVAULT_ICON ICON "clipvault.ico"` 的宏没有展开，资源名被存成了字符串，`FindResource` 按数字 101 找不到 → `.rc` 里直接写数字 `101 ICON "clipvault.ico"`（C++ 侧仍用 `resource.h` 的 `IDI_CLIPVAULT_ICON`），改完用 `FindResource` / `WM_GETICON` 验证
22. 圆角卡片画渐变不能直接 `GradientFill` 矩形 → 先 `CreateRoundRectRgn` + `ExtSelectClipRgn(hdc, rgn, RGN_AND)` 裁剪，`SaveDC`/`RestoreDC` 包住；`GradientFill` 需要链接 `msimg32`
23. `kListTopGap` 只加在 `WM_PAINT` 会让点击命中、滚动边界错位 → 必须同时加在 `hitTestRow`、`rowRectFor`、`maxScrollPx`、`visibleRowCount`，都从同一个 `contentBounds` + 偏移推出来
