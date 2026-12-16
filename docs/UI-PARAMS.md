# ClipVault UI 参数

> 微调 UI 时先看这里。所有可视化参数都在 `src/platform/win32/mainWindow.cpp` 开头的匿名命名空间里，
> 按常量名搜索就能定位。改完跑 `build.bat` 即可看到效果（只改 `mainWindow.cpp` 不用清构建缓存）。

## 窗口与布局

| 常量 | 当前值 | 说明 |
|---|---|---|
| `kWindowWidth` | 280 | 窗口宽。约 196 文本 + 56 信息列 + 两侧留白 |
| `kWindowHeight` | 320 | 窗口高，约放 6 条 |
| `kCornerRadius` | 16 | 窗口圆角直径（半径 8）；`SetWindowRgn` 是 1 位裁剪，边缘有锯齿 |
| `kMargin` | 6 | 内容区距窗口边缘 |
| `kDragBarHeight` | 12 | 顶部拖动栏高度：可拖条带是 `kMargin + kDragBarHeight`（6+12=18）；tab 栏和内容区也从这下面开始（`kMargin + kDragBarHeight + kTabBarHeight`） |
| `kContentPadding` | 8 | 内容区再内缩的量 |
| `kItemGap` | 10 | 相邻条目间距；卡片上下各外扩 3，实际视觉间隙 4 |
| `kCardPadding` | 3 | 卡片背景相对文字矩形的外扩 |
| `kCardRadius` | 8 | 条目卡片圆角直径 |
| `kTimeSlotWidth` | 56 | 右侧信息列宽：时间 + 星标 + 垃圾桶 |

## 顶部视图切换栏

| 常量 | 当前值 | 说明 |
|---|---|---|
| `kTabBarHeight` | 24 | 切换栏高度，位于拖动区下面 |
| `kTabPaddingX` | 10 | 按钮文字左右各留的边；按钮宽 = 文字宽 + 2×10 |
| `kTabMinWidth` | 40 | 按钮最小宽度，文字测量失败时兜底 |

三个按钮在内容区宽度内居中排列，不铺满整行；选中项垫一块浅色圆角胶囊（`kTabPillColor` 填充 + `kTabPillBorderColor` 1px 描边，上下各内缩 1px），不再画下划线。

列表 / 收藏视图的内容顶部在 tab 栏下面再多留 `kListTopGap = 8` px（第一张卡片不顶着切换栏）；绘制、命中测试、滚动边界共用这个偏移，设置页不适用。

## 设置页

| 常量 | 当前值 | 说明 |
|---|---|---|
| `kSettingsAutostartRow` | 3 | 只读态第 3 行：开机自启动（左侧文字、右侧复选框） |
| `kSettingsCheckboxSize` | 16 | 复选框边长，靠内容区右边界、在行内垂直居中 |
| `kSettingsExitWidth` / `kSettingsExitHeight` | 108 / 28 | 只读态左下角「退出 ClipVault」按钮；圆角 8、白底 + 1px 浅色描边 |
| 行高（`settingsRowRect` 内 `kRowHeight`） | 36 | 只读态 4 行设置项行高；4 行合成一张白色圆角卡片（半径 8），行间 1px 分隔线（`kScrollTrackColor`） |
| 行内边距 `kRowPadX` | 12 | 标签、右侧值 / 箭头 / 复选框距卡片左右边的距离 |

## 颜色

| 常量 | 值 | 用途 |
|---|---|---|
| `kBgTopLeft` / `kBgTopRight` | RGB(236, 246, 255) / RGB(214, 232, 250) | 窗口底色对角柔光：上排两角（`fillGlassBackdrop` 用四角颜色 + 两颗三角形铺开） |
| `kBgBottomLeft` / `kBgBottomRight` | RGB(206, 226, 247) / RGB(184, 208, 235) | 下排两角：左下中等、右下最深 |
| `kTextColor` | RGB(48, 52, 60) | 正文 |
| `kHintColor` | RGB(150, 158, 170) | 空状态「暂无记录」 |
| `kCardColor` | RGB(250, 252, 254) | 编辑态里反白键帽的文字色（不再用作卡片填充） |
| `kCardTopColor` / `kCardBottomColor` | RGB(253, 254, 255) / RGB(240, 247, 254) | 普通卡片竖向渐变：上沿近白、下沿略偏蓝 |
| `kCardHoverTopColor` / `kCardHoverBottomColor` | RGB(241, 248, 255) / RGB(228, 240, 252) | 悬停卡片渐变 |
| `kCardPressedTopColor` / `kCardPressedBottomColor` | RGB(228, 239, 252) / RGB(211, 226, 245) | 按下卡片渐变 |
| `kCardBorderColor` | RGB(212, 226, 242) | 卡片 1px 描边（条目卡片、设置卡片、退出按钮） |
| `kCardShadowColor` | RGB(180, 203, 228) | 卡片投影色 |
| `kCardShadowOffset` | 2 | 卡片投影向下偏移的像素 |
| `kTabPillColor` / `kTabPillBorderColor` | RGB(244, 250, 255) / RGB(214, 230, 246) | 选中 tab 的浅色胶囊填充 / 描边 |
| `kScrollTrackColor` | RGB(198, 215, 234) | 滚动条轨道 |
| `kScrollThumbColor` | RGB(158, 181, 209) | 滚动条滑块 |
| `kTimeColor` | RGB(150, 158, 170) | 时间小字 |
| `kStarFilledColor` | RGB(140, 155, 175) | 已收藏实心星 |
| `kStarOutlineColor` | RGB(160, 175, 195) | 未收藏空心星 |
| `kTrashColor` | RGB(150, 165, 185) | 垃圾桶 |

## 字体

在 `runMainWindow` 里用 `CreateFontW` 创建，不在常量区：

| 字体 | 参数 | 用途 |
|---|---|---|
| `g_font` | 高 `-12`，`Microsoft YaHei UI` | 正文。行高由 `GetTextMetrics` 量出，`g_itemHeight = 行高 × 2` |
| `g_timeFont` | 高 `-9` | 时间角标 |
| `g_iconFont` | 高 `-kActionSize`（14），`Segoe MDL2 Assets` | 星标 / 垃圾桶图标字形；建失败退回 `g_font` |

注意：条目高度 = 字体行高 × 2，不是设计值。改字号会连带改变窗口能放几条。

## 滚动

| 常量 | 当前值 | 说明 |
|---|---|---|
| `kScrollStepPx` | 60 | 滚轮一格滚多少像素（想更轻 40，想一屏 120） |
| `kScrollBarWidth` | 4 | 滚动条宽 |
| `kScrollBarMinThumb` | 24 | 滑块最小高度 |

## 右侧信息列（时间 / 星标 / 垃圾桶）

| 常量 | 当前值 | 说明 |
|---|---|---|
| `kTimeAreaTop` | -2 | 时间相对行顶的上偏移，负值让字更贴顶 |
| `kActionSize` | 14 | 星标、垃圾桶图标边长（图标字体大小也用 `-kActionSize`） |
| `kActionGap` | 6 | 两个图标之间的间距 |
| `kActionRightPadding` | 2 | 图标组右边缘离信息列右沿（卡片内沿）的距离 |
| `kActionTopOffset` | 4 | 图标在行内垂直居中后再下移的像素，避开右上角的时间 |
| `kActionLeftOffset` | 自动算（当前 20） | 星标左边缘相对 `row.right` 的偏移 = `kTimeSlotWidth - kActionRightPadding - (kActionSize*2 + kActionGap)` |

图标用 `Segoe MDL2 Assets` 字形绘制（启动时按 `-kActionSize` 建字体，失败退回正文字体）：
`E734` 空心星（未收藏）、`E735` 实心星（已收藏）、`E74D` 垃圾桶；都经 `drawIconGlyph` 居中画进图标矩形。

## 预览

| 常量 | 当前值 | 说明 |
|---|---|---|
| `kPreviewBytes` | 100 | 每条预览最多保留的字节数，由 `core::preparePreview` 截断 |

## 微调时要注意

1. **文本区宽度不是独立常量**：`文本区 = kWindowWidth - 2×(kMargin + kContentPadding) - kTimeSlotWidth`。只改窗口宽度会同时改变文本区。
2. **图标超出信息列**：`kActionSize × 2 + kActionGap` 超过 `kTimeSlotWidth - kActionRightPadding` 时，`kActionLeftOffset` 会变成负数，图标会压到正文上。
3. **改字号会改变条目高度**，进而改变窗口能容纳的条数，滚动条比例也跟着变。
4. **卡片色是等效色**：`kCardColor` 是「白色 90% 不透明」叠在淡蓝上的计算结果。底色若改成渐变或图片，必须改用 `AlphaBlend`，不能再直接填实色。
5. **时间小字和图标都在右侧信息列**：时间贴右上角，图标在行内居中后再下移 `kActionTopOffset`；当前 14px 图标 + 4px 下移与时间上下相邻不重叠。若调大 `kActionSize` 或下移偏移，注意别压回时间文字。
