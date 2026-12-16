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
| `kDragBarHeight` | 24 | 顶部可拖动区高度（外观无痕迹，只在命中测试里） |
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

三个按钮在内容区宽度内居中排列，不铺满整行；选中项下方短横线宽 18。

## 设置页

| 常量 | 当前值 | 说明 |
|---|---|---|
| `kSettingsAutostartRow` | 3 | 只读态第 3 行：开机自启动（左侧文字、右侧复选框） |
| `kSettingsCheckboxSize` | 16 | 复选框边长，靠内容区右边界、在行内垂直居中 |
| `kSettingsExitWidth` / `kSettingsExitHeight` | 108 / 28 | 只读态左下角「退出 ClipVault」按钮 |

## 颜色

| 常量 | 值 | 用途 |
|---|---|---|
| `kOuterColor` | RGB(208, 228, 246) | 窗口底色淡蓝 |
| `kTextColor` | RGB(48, 52, 60) | 正文 |
| `kHintColor` | RGB(150, 158, 170) | 空状态「暂无记录」 |
| `kCardColor` | RGB(250, 252, 254) | 普通卡片 |
| `kCardHoverColor` | RGB(234, 241, 251) | 悬停卡片 |
| `kCardPressedColor` | RGB(216, 229, 246) | 按下卡片 |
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
| `kActionSize` | 18 | 星标、垃圾桶图标边长 |
| `kActionGap` | 8 | 两个图标之间的间距 |
| `kActionCenterOffset` | 自动算（当前 6） | 两个图标整体在信息列里居中的左偏移 |

## 预览

| 常量 | 当前值 | 说明 |
|---|---|---|
| `kPreviewBytes` | 300 | 每条预览最多保留的字节数，由 `core::preparePreview` 截断 |

## 微调时要注意

1. **文本区宽度不是独立常量**：`文本区 = kWindowWidth - 2×(kMargin + kContentPadding) - kTimeSlotWidth`。只改窗口宽度会同时改变文本区。
2. **图标超出信息列**：`kActionSize × 2 + kActionGap` 超过 `kTimeSlotWidth` 时，`kActionCenterOffset` 会变成负数，图标会压到正文上。
3. **改字号会改变条目高度**，进而改变窗口能容纳的条数，滚动条比例也跟着变。
4. **卡片色是等效色**：`kCardColor` 是「白色 90% 不透明」叠在淡蓝上的计算结果。底色若改成渐变或图片，必须改用 `AlphaBlend`，不能再直接填实色。
5. **时间小字和图标重叠**：时间右对齐在信息列，图标居中，两者在列内会重叠。目前是「无视时间」的布局，微调时如果觉得碍眼，得先把时间挪出这一列。
