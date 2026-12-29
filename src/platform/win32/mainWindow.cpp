#include "clipvault/platform/win32/mainWindow.hpp"
#include "clipvault/platform/win32/clipboardReader.hpp"
#include "clipvault/platform/win32/clipboardWriter.hpp"   // writeClipboardText：点击写回
#include "clipvault/platform/win32/config.hpp"            // loadConfig / saveConfig
#include "clipvault/platform/win32/trayIcon.hpp"         // 托盘图标 + kTrayMessage
#include "resource.h"                                    // IDI_CLIPVAULT_ICON
#include "clipvault/core/clipStore.hpp"
#include "clipvault/core/hotkey.hpp"         // parseHotkey：配置里的组合键 → MOD_* + VK
#include "clipvault/core/textPreview.hpp"   // preparePreview：显示前的去首部空白 + 截断
#include "clipvault/core/timeFormat.hpp"    // formatRelativeTime：条目角标的相对时间

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <string>
#include <utility>
#include <vector>

#include <windows.h>
#include <windowsx.h>   // GET_X_LPARAM / GET_Y_LPARAM

namespace
{
	DWORD g_lastSequence = 0;
}
namespace clipvault::platform::win32
{
	namespace
	{
		// 类名定义在头文件里（单实例检查也要用它找窗口），这里只是取个短名字
		constexpr const wchar_t* kClassName = kWindowClassName;

		// 配置文件完整路径。runMainWindow 开头设置，WM_DESTROY 里保存窗口位置时用
		std::wstring g_configPath;

		// 当前生效的热键字符串。M3-2 只读不写，退出保存时原样写回，
		// 这样不会把用户手改的热键覆盖成默认值
		std::wstring g_hotkeyMods = L"Ctrl+Alt";
		std::wstring g_hotkeyKey = L"V";
		constexpr int kWindowWidth = 280;
		constexpr int kWindowHeight = 320;

		// 外层圆角：CreateRoundRectRgn 要的是圆角椭圆的宽高（直径），16 等于半径 8
		constexpr int kCornerRadius = 16;

		// 内外两层之间的间距，四周相同
		constexpr int kMargin = 6;

		// 顶部拖动栏高度：既决定命中测试里可拖的条带（kMargin + kDragBarHeight），
		// 也决定 tab 栏和内容区从哪里开始。压小它，整页布局会跟着上移、内容区变高。
		// 它在外观上看不出任何"标题栏"的分界。
		constexpr int kDragBarHeight = 12;

		// 顶部视图切换栏：放在拖动区下面、内容区上面。
		// 按钮只包住文字加一点边距，不铺满整行；顺序必须和 View 枚举一致
		constexpr int kTabBarHeight = 24;
		constexpr int kTabCount = 3;
		constexpr int kTabPaddingX = 10;   // 按钮文字左右各留的边
		constexpr int kTabMinWidth = 40;   // 文字测量失败时的兜底宽度
		constexpr int kSettingsEntryCount = 2;
		constexpr int kSettingsAutostartRow = 3;    // 只读态第 3 行：开机自启动
		constexpr int kSettingsCheckboxSize = 16;
		constexpr int kSettingsExitWidth = 108;     // 左下角「退出 ClipVault」按钮
		constexpr int kSettingsExitHeight = 28;

		// 窗口底色：对角柔光玻璃底 —— 左上最亮（近白蓝）、向右略深、向下更深，右下最深。
		// 四角颜色用两颗三角形的线性插值铺出来，比纯竖向渐变多一点"光从左上来"的感觉。
		// 纯 GDI 没有真 alpha，"玻璃质感"靠渐变 + 浅蓝细描边 + 偏移投影模拟
		constexpr COLORREF kBgTopLeft = RGB(236, 246, 255);
		constexpr COLORREF kBgTopRight = RGB(214, 232, 250);
		constexpr COLORREF kBgBottomLeft = RGB(206, 226, 247);
		constexpr COLORREF kBgBottomRight = RGB(184, 208, 235);
		// 列表文字：比纯黑柔和的深灰，在白卡片上对比度足够
		constexpr COLORREF kTextColor = RGB(48, 52, 60);

		// 空状态提示文字：比正文浅，不抢眼
		constexpr COLORREF kHintColor = RGB(150, 158, 170);

		// 内容区相对窗口边缘内缩的量
		constexpr int kContentPadding = 8;

		// 列表 / 收藏视图的内容顶部在 tab 栏下面再留的一段，第一张卡片才不顶着切换栏。
		// 只作用于这两个卡片列表视图（绘制、命中、滚动边界共用）；设置页仍从 contentBounds 的上边界开始
		constexpr int kListTopGap = 8;

		// 相邻两条记录之间留的空隙。
		// 卡片会吃掉一部分，所以留 10，扣掉卡片上下外扩 3+3 之后还剩 4px 视觉间隙
		constexpr int kItemGap = 10;

		// 每条记录的白色圆角卡片，浮在渐变底上。
		// 卡片本体不再是一个纯色：上沿近白、下沿略微偏蓝，像薄玻璃透光后的渐变。
		constexpr COLORREF kCardColor = RGB(250, 252, 254);   // 编辑态里反白键帽的文字色也用它
		constexpr COLORREF kCardTopColor = RGB(253, 254, 255);
		constexpr COLORREF kCardBottomColor = RGB(240, 247, 254);
		constexpr int kCardRadius = 8;
		// 卡片描边与投影：浅蓝细线 + 向下偏移的深色圆角块，让白色卡片"浮"起来
		constexpr COLORREF kCardBorderColor = RGB(212, 226, 242);
		constexpr COLORREF kCardShadowColor = RGB(180, 203, 228);
		constexpr int kCardShadowOffset = 2;

		// 鼠标悬停的那条卡片：整体比普通卡片深一档、偏蓝（同样是上亮下深的一对渐变色）。
		// 这是"这条可以点"的唯一提示
		constexpr COLORREF kCardHoverTopColor = RGB(241, 248, 255);
		constexpr COLORREF kCardHoverBottomColor = RGB(228, 240, 252);

		// 鼠标按下的那条卡片：比悬停再深一档，给"已经按住了"的手感。
		// 注意不能比窗口底色更深，否则看起来像凹陷进了卡片背后的蓝底
		constexpr COLORREF kCardPressedTopColor = RGB(228, 239, 252);
		constexpr COLORREF kCardPressedBottomColor = RGB(211, 226, 245);

		// 选中的 tab 垫的浅色圆角胶囊：替代原来的下划线，像玻璃面上的一小块高光
		constexpr COLORREF kTabPillColor = RGB(244, 250, 255);
		constexpr COLORREF kTabPillBorderColor = RGB(214, 230, 246);

		// 背景块相对文字矩形每边外扩的量
		constexpr int kCardPadding = 3;

		// 没有悬停时的下标
		constexpr std::size_t kNoHover = static_cast<std::size_t>(-1);

		// 托盘右键菜单里各项的命令号。
		// 配合 TPM_RETURNCMD 使用：TrackPopupMenu 直接把命令号当作返回值给我们，
		// 不走 WM_COMMAND，所以这里只要在窗口内唯一就行
		constexpr UINT kMenuExit = 1;

		// 每条记录最多保留的字节数，传给 core::preparePreview 由它截断。
		// 单条内容允许到 2 MB，原样留着的话每次重绘都要扫一遍全串，
		// 拖动窗口会明显掉帧；文本区约 196px 宽、两行，纯汉字也就 32 个左右（约 96 字节），
		// 100 字节刚好覆盖，多截出来的部分本来也画不出来。
		// 截多少属于显示策略，所以常量留在窗口层，core 只收参数。
		constexpr std::size_t kPreviewBytes = 100;

		// 滚轮一格滚多少像素。Windows 列表一次大约滚两三行文本，60 接近这个手感；
		// 想更轻调到 40，想一屏翻过去调到 120
		constexpr int kScrollStepPx = 60;

		// 右侧滚动条：只表示位置和进度，不能拖（拖拽要额外一套命中测试和捕获逻辑）
		constexpr int kScrollBarWidth = 4;

		// 滑块最小高度。100 条时按比例算只有十几像素，太小就看不出在哪了
		constexpr int kScrollBarMinThumb = 24;

		// 滚动条两档颜色：轨道比淡蓝底深一点，滑块再深一档，都在同一个蓝色系里
		constexpr COLORREF kScrollTrackColor = RGB(198, 215, 234);
		constexpr COLORREF kScrollThumbColor = RGB(158, 181, 209);

		// 条目角标的时间文字：比正文浅，存在感弱于内容本身
		constexpr COLORREF kTimeColor = RGB(150, 158, 170);

		// 条目右侧的独立信息列：放相对时间，以后收藏 / 删除按钮也放这一列。
		// 窗口只加宽了 24，其余空间从文本区横向收窄里来
		constexpr int kTimeSlotWidth = 56;
		// 信息列的上边距。负值让文字再往上顶一点，贴住卡片右上角；
		// DrawTextW 从行顶开始画，字体自带内部 leading，留 1 反而显得低
		constexpr int kTimeAreaTop = -2;

		// 右侧信息列里的两个动作图标：星标和垃圾桶并排，纵向居中。
		// 只在鼠标悬停的那一行显示，不占平时的视觉空间
		constexpr int kActionSize = 14;
		constexpr int kActionGap = 6;        // 两个图标之间
		// 图标整体靠右：离信息列右沿（卡片内沿）只留 2px
		constexpr int kActionRightPadding = 2;
		// 图标在行内垂直居中后再往下挪一点，避开右上角的时间文字
		constexpr int kActionTopOffset = 4;
		// 星标左边缘相对 row.right 的偏移：信息列宽 56，减去右边距和两个图标的总宽
		constexpr int kActionLeftOffset =
			kTimeSlotWidth - kActionRightPadding - (kActionSize * 2 + kActionGap);
		// 已收藏填实心灰，未收藏只描一圈浅灰蓝
		constexpr COLORREF kStarFilledColor = RGB(140, 155, 175);
		constexpr COLORREF kStarOutlineColor = RGB(160, 175, 195);
		constexpr COLORREF kTrashColor = RGB(150, 165, 185);
		constexpr double kPi = 3.14159265358979323846;

		// 列表里的一条。两样东西必须一起存：
		//   id   —— 点击时要靠它回数据库取原文
		//   text —— 已经处理好的预览宽字符，直接拿去画
		// 只有预览是不够的：预览被截断过，不能拿它写回剪贴板。
		// 但每次绘制都查库也不划算，所以 id 留着，真要用原件时才回查。
		struct ClipRow
		{
			std::int64_t id = 0;
			std::wstring  text;
			// 角标上的相对时间（「刚刚」「3分钟前」…）。
			// 和 text 一样在 rebuildRows 时算好，绘制时不再取系统时间，
			// 免得每次重绘都重新格式化一遍
			std::wstring  timeText;
			// 原始最近使用时间（Unix 毫秒）。定时刷新要重新算 timeText，不能从文案反推
			std::int64_t lastUsedAt = 0;
			// 是否已收藏。决定星标画实心还是空心，点击时决定是收藏还是取消
			bool isFavorite = false;
			// 全文。写回剪贴板、取消收藏、删除都要用它（text 只是截断过的预览）。
			// 收藏视图的行 id 是 favorites.id，不能拿它去查 clips，所以全文直接留在行里
			std::string content;
		};

		// 列表内容，顺序就是显示顺序（最近的在前）。
		std::vector<ClipRow> g_rows;

		// 鼠标当前悬停在第几条，kNoHover 表示没有。
		// 纯视觉状态，不参与任何逻辑 —— 点击是直接执行的，不需要"选中"这层
		std::size_t g_hoverIndex = kNoHover;

		// 鼠标按住在第几条。也是纯视觉，动作（写剪贴板）还没接
		std::size_t g_pressedIndex = kNoHover;

		// 这次按下是不是落在星标上。松开时据此分流：
		// 星标 → 切换收藏，卡片其他区域 → 写回剪贴板
		bool g_pressedOnStar = false;

		// 这次按下是不是落在垃圾桶上。和星标互斥，判断时优先于星标
		bool g_pressedOnTrash = false;

		// 列表从内容区顶部往上卷了多少像素。0 表示最上面就是最新的一条。
		// 用像素而不是「第几条」：滚动可以停在半条卡片上，位置是连续的，
		// 触摸板的小幅滑动也不会被整数取整吞掉
		int g_scrollOffsetPx = 0;

		// 滚轮增量换算成像素后的零头。一格是 WHEEL_DELTA（120），触摸板常发 30/60，
		// 不攒零头的话这些增量会反复取整成 0，轻扫就没反应
		int g_scrollRemainderPx = 0;

		// 当前显示的视图。顺序必须和顶部 tab 一致：0=列表、1=收藏、2=设置。
		// 收藏和设置先占位，内容分别在 M3-5 / M3-4 填
		enum class View
		{
			List,
			Favorites,
			Settings,
		};
		View g_currentView = View::List;

		// 鼠标按下时落在第几个 tab 上；-1 表示没按在 tab 上
		int g_pressedTab = -1;

		// 是否已向系统登记"鼠标离开"通知。不登记的话收不到 WM_MOUSELEAVE，
		// 鼠标移出窗口后高亮会一直挂着
		bool g_mouseTracking = false;

		// 唤出热键的注册 id。组合键本身从 config.ini 读，见 runMainWindow
		constexpr int kHotkeyId = 1;

		// 时间角标的定时刷新。相对时间是按重建那一刻算的，列表开着不动也得能自己跨档
		// （「刚刚」→「1分钟前」）。30 秒一次：最坏晚 30 秒跨档，开销可以忽略
		constexpr UINT_PTR kTimeRefreshTimerId = 1;
		constexpr UINT kTimeRefreshIntervalMs = 30 * 1000;

		// 托盘图标是否挂成功。
		// 这个标志决定了窗口能不能隐藏：没有托盘，用户就没有任何入口把窗口叫回来，
		// 也没法退出进程，所以那种情况下窗口必须一直显示、ESC 直接退出
		bool g_trayReady = false;

		// 字体，以及从字体度量算出来的尺寸，创建窗口时算一次。
		HFONT g_font = nullptr;
		bool g_fontOwned = false;   // GetStockObject 拿到的系统字体不能删
		int g_lineHeight = 0;       // 一行文字占的高度，含字体自带行距
		int g_itemHeight = 0;       // 一条记录占的高度，固定两行
		int g_pressedSettingsRow = -1;
		bool g_settingsEditing = false;
		int g_pressedSettingsButton = -1;
		int g_pressedSettingsButtonIndex = -1;
		int g_pressedSettingsButtonKind = -1;
		int g_activeHotkeyId = 1;
		unsigned int g_editMods = clipvault::core::kDefaultMods;   // 编辑中的修饰键位掩码
		unsigned int g_editKey  = clipvault::core::kDefaultKey;    // 编辑中的主键 VK
		std::wstring g_hotkeyError;   // 编辑态里显示的注册失败原因，空串 = 没有提示
		bool g_autoStart = false;     // 开机自启动的真实状态：启动时从注册表读取，切换时写注册表
		// 角标用的小号字体。单独建而不是复用正文，是因为字号必须小一档；
		// 建失败时退回正文的字体，只是角标会显得偏大
		HFONT g_timeFont = nullptr;

		// ---------- 开机自启动（HKCU\Software\Microsoft\Windows\CurrentVersion\Run） ----------
		// 只写当前用户的 Run 键，不需要管理员权限。值名固定 ClipVault，数据是带引号的 exe 路径。
		constexpr const wchar_t* kAutoStartKeyPath = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
		constexpr const wchar_t* kAutoStartValueName = L"ClipVault";

		// 当前 exe 的完整路径；失败返回空串。缓冲区不够就翻倍再来
		std::wstring currentExePath()
		{
			std::wstring buffer(MAX_PATH, L'\0');
			for (;;)
			{
				const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
				if (length == 0)
					return {};
				if (length < buffer.size())
				{
					buffer.resize(length);
					return buffer;
				}
				buffer.resize(buffer.size() * 2);
			}
		}

		// Run 键里要写的数据："C:\...\clipvault.exe"（带引号，路径带空格时命令行才不会被拆开）
		std::wstring autoStartCommand()
		{
			const std::wstring path = currentExePath();
			if (path.empty())
				return {};
			return L"\"" + path + L"\"";
		}

		// 写 / 删 Run 键值。返回是否成功；关闭时值不存在也算成功。
		bool writeAutoStart(bool enable)
		{
			if (enable)
			{
				const std::wstring command = autoStartCommand();
				if (command.empty())
					return false;
				HKEY key = nullptr;
				if (RegCreateKeyExW(HKEY_CURRENT_USER, kAutoStartKeyPath, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
					return false;
				const LSTATUS status = RegSetValueExW(key, kAutoStartValueName, 0, REG_SZ,
					reinterpret_cast<const BYTE*>(command.c_str()),
					static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
				RegCloseKey(key);
				return status == ERROR_SUCCESS;
			}

			HKEY key = nullptr;
			const LSTATUS openStatus = RegOpenKeyExW(HKEY_CURRENT_USER, kAutoStartKeyPath, 0, KEY_SET_VALUE, &key);
			if (openStatus != ERROR_SUCCESS)
				return openStatus == ERROR_FILE_NOT_FOUND;   // 键不存在 = 本来就没启用
			const LSTATUS status = RegDeleteValueW(key, kAutoStartValueName);
			RegCloseKey(key);
			return status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND;
		}

		// 启动时读真实状态：Run 键里有 ClipVault 值就算已启用。
		// 如果值指向的不是当前 exe（程序被挪过位置），顺手校正成当前路径，免得登录时启动旧位置失败
		bool readAutoStart()
		{
			DWORD size = 0;
			const LSTATUS queryStatus = RegGetValueW(HKEY_CURRENT_USER, kAutoStartKeyPath, kAutoStartValueName,
				RRF_RT_REG_SZ, nullptr, nullptr, &size);
			if (queryStatus != ERROR_SUCCESS || size == 0)
				return false;

			std::wstring value(size / sizeof(wchar_t), L'\0');
			if (RegGetValueW(HKEY_CURRENT_USER, kAutoStartKeyPath, kAutoStartValueName,
				RRF_RT_REG_SZ, nullptr, value.data(), &size) != ERROR_SUCCESS)
				return false;
			while (!value.empty() && value.back() == L'\0')
				value.pop_back();

			if (value != autoStartCommand())
				writeAutoStart(true);   // 校正；写失败就维持原值，状态仍算已启用
			return true;
		}

		// UTF-8 → UTF-16。
		// 显式传长度而不是 -1，免得函数把结尾的 '\0' 也算进去还要额外处理。
		std::wstring toWide(const std::string& utf8)
		{
			if (utf8.empty())
				return {};

			const int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.data(),
				static_cast<int>(utf8.size()), nullptr, 0);
			if (needed <= 0)
				return {};

			std::wstring wide(static_cast<std::size_t>(needed), L'\0');
			MultiByteToWideChar(CP_UTF8, 0, utf8.data(),
				static_cast<int>(utf8.size()), wide.data(), needed);
			return wide;
		}

		// 列表内容区的上下边界（客户区坐标）。
		// 绘制、命中测试、滚动边界三处都要用，抽成一个函数免得三份算法漂移
		void contentBounds(HWND hwnd, int& top, int& bottom)
		{
			RECT client{};
			GetClientRect(hwnd, &client);
			top = kMargin + kDragBarHeight + kTabBarHeight;
			bottom = client.bottom - kMargin - kContentPadding;
		}

		// 内容区能完整放下几条。只给滚动条的滑块比例用，不参与滚动边界 ——
		// 像素滚动下边界是像素总量，跟"整几条"无关
		std::size_t visibleRowCount(HWND hwnd)
		{
			int top = 0;
			int bottom = 0;
			contentBounds(hwnd, top, bottom);
			top += kListTopGap;

			const int available = bottom - top;
			const int stride = g_itemHeight + kItemGap;
			if (available <= 0 || stride <= 0)
				return 0;
			return static_cast<std::size_t>(available / stride);
		}

		// 最多能往下卷多少像素：内容总高减去内容区高度。
		// 最后一条后面没有间隙，所以总高要先扣掉一个 kItemGap，否则永远滚不到底
		int maxScrollPx(HWND hwnd)
		{
			if (g_rows.empty())
				return 0;

			int top = 0;
			int bottom = 0;
			contentBounds(hwnd, top, bottom);
			top += kListTopGap;

			const int available = bottom - top;
			const int stride = g_itemHeight + kItemGap;
			if (available <= 0 || stride <= 0)
				return 0;

			const int contentHeight = static_cast<int>(g_rows.size()) * stride - kItemGap;
			const int overflow = contentHeight - available;
			return overflow > 0 ? overflow : 0;
		}

		// 把鼠标纵坐标换算成 g_rows 里的下标；落在列表外面返回 kNoHover。
		// 悬停和按下都要做同一件事，所以抽出来，避免两处算法不一致。
		// 偏移是像素，所以先把坐标加回偏移量，再按条纹高度除
		std::size_t hitTestRow(HWND hwnd, int y)
		{
			int top = 0;
			int bottom = 0;
			contentBounds(hwnd, top, bottom);
			top += kListTopGap;

			const int stride = g_itemHeight + kItemGap;
			if (stride <= 0 || y < top || y >= bottom)
				return kNoHover;

			const int offsetY = y - top + g_scrollOffsetPx;
			if (offsetY < 0)
				return kNoHover;

			// 卡片之间的间隙不会单独区分，落在间隙里算作上下相邻的那一条
			const std::size_t index = static_cast<std::size_t>(offsetY / stride);
			return index < g_rows.size() ? index : kNoHover;
		}

		// 滚动之后鼠标没动，但鼠标底下那条内容已经换了，高亮还挂在旧下标上。
		// 按光标当前位置重算一次，保持「高亮跟着鼠标指的那条」这个语义
		void updateHoverAtCursor(HWND hwnd)
		{
			POINT cursor{};
			if (!GetCursorPos(&cursor))
				return;
			ScreenToClient(hwnd, &cursor);
			g_hoverIndex = hitTestRow(hwnd, cursor.y);
		}

		// 列表内容区的左/右边界（客户区坐标）。
		// 和 contentBounds 一样，绘制和命中测试共用，别各算一遍
		void contentX(HWND hwnd, int& left, int& right)
		{
			RECT client{};
			GetClientRect(hwnd, &client);
			left = kMargin + kContentPadding;
			right = client.right - kMargin - kContentPadding;
		}

		// 某一行在屏幕上的文字矩形（已计入像素滚动偏移）。
		// 右边界是文本区，不含右侧信息列
		RECT rowRectFor(HWND hwnd, std::size_t index)
		{
			int top = 0;
			int bottom = 0;
			contentBounds(hwnd, top, bottom);
			top += kListTopGap;

			int left = 0;
			int right = 0;
			contentX(hwnd, left, right);

			const int stride = g_itemHeight + kItemGap;

			RECT r{};
			r.left = left;
			r.top = top + static_cast<int>(index) * stride - g_scrollOffsetPx;
			r.right = right - kTimeSlotWidth;
			r.bottom = r.top + g_itemHeight;
			return r;
		}

		// 某一行的星标矩形：信息列里偏左，纵向居中
		RECT starRectFor(HWND hwnd, std::size_t index)
		{
			const RECT row = rowRectFor(hwnd, index);

			RECT r{};
			r.left = row.right + kActionLeftOffset;
			r.right = r.left + kActionSize;
			r.top = row.top + (g_itemHeight - kActionSize) / 2 + kActionTopOffset;
			r.bottom = r.top + kActionSize;
			return r;
		}

		// 垃圾桶矩形：星标右边隔一个间距，纵向和星标对齐
		RECT trashRectFor(HWND hwnd, std::size_t index)
		{
			const RECT star = starRectFor(hwnd, index);

			RECT r{};
			r.left = star.right + kActionGap;
			r.right = r.left + kActionSize;
			r.top = star.top;
			r.bottom = star.bottom;
			return r;
		}

		// 列表右侧动作图标（星标 / 垃圾桶）用的图标字体：Segoe MDL2 Assets，Windows 10/11 自带
		HFONT g_iconFont = nullptr;

		// 用图标字体把一个字形居中画进 box。
		// 字体本身带 ClearType 抗锯齿，比 1px 的 Polygon / Rectangle 手绘边缘干净得多；
		// 进函数前把字体、颜色、背景模式都换好，回来再恢复，调用方不用操心
		void drawIconGlyph(HDC hdc, const RECT& box, wchar_t codepoint, COLORREF color)
		{
			HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, g_iconFont));
			const COLORREF oldColor = SetTextColor(hdc, color);
			const int oldMode = SetBkMode(hdc, TRANSPARENT);

			const wchar_t text[2] = { codepoint, L'\0' };
			RECT r = box;
			DrawTextW(hdc, text, -1, &r,
				DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

			SetBkMode(hdc, oldMode);
			SetTextColor(hdc, oldColor);
			SelectObject(hdc, oldFont);
		}

		// 画一个五角星。filled 为真画实心（已收藏），否则画空心描边。
		// 字形来自 Segoe MDL2 Assets：E735 = 实心星，E734 = 空心星
		void drawStar(HDC hdc, const RECT& box, bool filled)
		{
			drawIconGlyph(hdc, box,
				filled ? static_cast<wchar_t>(0xE735) : static_cast<wchar_t>(0xE734),
				filled ? kStarFilledColor : kStarOutlineColor);
		}

		// 重建列表缓存（定义在下面，这里先声明：toggleFavorite 要用到它）
		void rebuildRows(clipvault::core::ClipStore& store, HWND hwnd);

		// 画一个小垃圾桶：Segoe MDL2 Assets 的 E74D 字形（桶盖、提手、桶身、三条竖线一体）
		void drawTrash(HDC hdc, const RECT& box, COLORREF color)
		{
			drawIconGlyph(hdc, box, static_cast<wchar_t>(0xE74D), color);
		}

		// 切换某一条的收藏状态。
		// 收藏视图里点星标 = 取消收藏（行会从收藏列表消失）；列表视图里未收藏 → 收藏（按 clips.id），
		// 已收藏 → 取消收藏（按内容，因为收藏条目可能已被 trim 出 clips）
		void toggleFavorite(HWND hwnd, clipvault::core::ClipStore& store, std::size_t index)
		{
			if (index >= g_rows.size())
				return;

			try
			{
				if (g_currentView == View::Favorites || g_rows[index].isFavorite)
				{
					const std::string& content = g_rows[index].content;
					if (!content.empty())
						store.unfavorite(content.c_str());
				}
				else
				{
					store.favorite(g_rows[index].id);
				}

				// 收藏状态变了，当前视图的行缓存和星标都要跟着更新
				rebuildRows(store, hwnd);
				// rebuildRows 会清掉悬停行，这里按光标位置补回来，
				// 否则点完星标后指针还停在原地，星标却先消失了
				updateHoverAtCursor(hwnd);
				InvalidateRect(hwnd, nullptr, FALSE);
			}
			catch (const std::exception& e)
			{
				// 消息处理函数里不能让异常跑出去
				std::printf("[favorite] toggle failed: %s\n", e.what());
			}
		}

		// 删除某一条：clips 和 favorites 里同内容一起删（彻底删除）
		void removeRow(HWND hwnd, clipvault::core::ClipStore& store, std::size_t index)
		{
			if (index >= g_rows.size())
				return;

			try
			{
				// 删除按内容匹配（两表 content 都 UNIQUE），全文就在行里，不用回查
				const std::string& content = g_rows[index].content;
				if (!content.empty())
					store.remove(content);

				// 列表少了一条，缓存、滚动上限、悬停都要跟着更新
				rebuildRows(store, hwnd);
				updateHoverAtCursor(hwnd);
				InvalidateRect(hwnd, nullptr, FALSE);
			}
			catch (const std::exception& e)
			{
				// 消息处理函数里不能让异常跑出去
				std::printf("[remove] failed: %s\n", e.what());
			}
		}

		// 按像素滚动，结果夹在 [0, maxScrollPx] 里。
		// 返回是否真的动了 —— 滚到头时不用白刷一遍屏
		bool scrollByPx(HWND hwnd, int deltaPx)
		{
			const int maxPx = maxScrollPx(hwnd);
			int next = g_scrollOffsetPx + deltaPx;
			next = next < 0 ? 0 : (next > maxPx ? maxPx : next);
			if (next == g_scrollOffsetPx)
				return false;

			g_scrollOffsetPx = next;
			updateHoverAtCursor(hwnd);
			return true;
		}

		// ---------- 视图切换 ----------

		// 第 index 个按钮的标题。顺序必须和 View 枚举一致
		const wchar_t* tabTitle(int index)
		{
			static const wchar_t* const kTitles[kTabCount] = { L"列表", L"收藏", L"设置" };
			return kTitles[index];
		}

		// 第 index 个 tab 的矩形。
		// 按钮宽度 = 文字宽度 + 左右边距，不铺满整行；三个按钮在内容区里居中排列
		RECT tabRectFor(HWND hwnd, int index)
		{
			int widths[kTabCount]{};
			int totalWidth = 0;

			HDC dc = GetDC(hwnd);
			HFONT oldFont = nullptr;
			if (dc != nullptr)
				oldFont = static_cast<HFONT>(SelectObject(dc, g_font));

			for (int i = 0; i < kTabCount; ++i)
			{
				SIZE textSize{};
				if (dc != nullptr)
				{
					const wchar_t* title = tabTitle(i);
					GetTextExtentPoint32W(dc, title, lstrlenW(title), &textSize);
				}

				int width = textSize.cx + kTabPaddingX * 2;
				if (width < kTabMinWidth)
					width = kTabMinWidth;

				widths[i] = width;
				totalWidth += width;
			}

			if (dc != nullptr)
			{
				SelectObject(dc, oldFont);
				ReleaseDC(hwnd, dc);
			}

			RECT client{};
			GetClientRect(hwnd, &client);
			const int contentLeft = kMargin + kContentPadding;
			const int contentRight = client.right - kMargin - kContentPadding;
			const int left = contentLeft + (contentRight - contentLeft - totalWidth) / 2;

			int x = left;
			for (int i = 0; i < index; ++i)
				x += widths[i];

			RECT r{};
			r.left = x;
			r.right = x + widths[index];
			r.top = kMargin + kDragBarHeight;
			r.bottom = r.top + kTabBarHeight;
			return r;
		}

		RECT settingsRowRect(HWND hwnd, int index)
		{
			int top = 0, bottom = 0;
			contentBounds(hwnd, top, bottom);
			int left = 0, right = 0;
			contentX(hwnd, left, right);
			constexpr int kRowHeight = 36;   // 设置项行高（卡片化后一行 36px）
			top = top + 4;
			return RECT{ left, top + kRowHeight * index, right, top + kRowHeight * (index + 1) };
		}

		// 竖向线性渐变（GDI GradientFill，需要链接 msimg32.lib）。
		// 纯 GDI 画不出真的 alpha，玻璃感是"顶部亮 → 底部稍深"的渐变 + 描边 / 高光模拟的
		void fillVerticalGradient(HDC hdc, const RECT& rc, COLORREF topColor, COLORREF bottomColor)
		{
			TRIVERTEX verts[2]{};
			verts[0].x = rc.left;
			verts[0].y = rc.top;
			verts[0].Red = static_cast<COLOR16>(GetRValue(topColor) * 257);
			verts[0].Green = static_cast<COLOR16>(GetGValue(topColor) * 257);
			verts[0].Blue = static_cast<COLOR16>(GetBValue(topColor) * 257);
			verts[1].x = rc.right;
			verts[1].y = rc.bottom;
			verts[1].Red = static_cast<COLOR16>(GetRValue(bottomColor) * 257);
			verts[1].Green = static_cast<COLOR16>(GetGValue(bottomColor) * 257);
			verts[1].Blue = static_cast<COLOR16>(GetBValue(bottomColor) * 257);

			GRADIENT_RECT grad{ 0, 1 };
			GradientFill(hdc, verts, 2, &grad, 1, GRADIENT_FILL_RECT_V);
		}

		// 窗口底色：四角颜色 + 两个三角形线性插值，得到"左上亮、右下深"的对角柔光。
		// 两个三角形共用左上→右下这条对角线，边上的颜色连续；
		// 相比纯竖向渐变，横竖两个方向都有明暗过渡，更像玻璃面上的光
		void fillGlassBackdrop(HDC hdc, const RECT& rc)
		{
			auto makeVertex = [](TRIVERTEX& v, LONG x, LONG y, COLORREF c)
			{
				v.x = x;
				v.y = y;
				v.Red = static_cast<COLOR16>(GetRValue(c) * 257);
				v.Green = static_cast<COLOR16>(GetGValue(c) * 257);
				v.Blue = static_cast<COLOR16>(GetBValue(c) * 257);
			};

			TRIVERTEX verts[4]{};
			makeVertex(verts[0], rc.left,  rc.top,    kBgTopLeft);
			makeVertex(verts[1], rc.right, rc.top,    kBgTopRight);
			makeVertex(verts[2], rc.right, rc.bottom, kBgBottomRight);
			makeVertex(verts[3], rc.left,  rc.bottom, kBgBottomLeft);

			GRADIENT_TRIANGLE tris[2]{ {0, 1, 2}, {0, 2, 3} };
			GradientFill(hdc, verts, 4, tris, 2, GRADIENT_FILL_TRIANGLE);
		}

		// 一张"玻璃"卡片：向下投影 + 圆角内竖向渐变 + 1px 浅蓝描边。
		// 渐变靠"圆角区域裁剪 + GradientFill 填矩形"实现（GDI 的刷子画不出圆角渐变）。
		// 会临时改裁剪区和 GDI 对象，返回前都恢复好，调用方不用管
		void drawGlassCard(HDC hdc, const RECT& rect, int radius, COLORREF topColor, COLORREF bottomColor)
		{
			// 投影：同一形状往下错 kCardShadowOffset 像素，画在卡片下面
			RECT shadow = rect;
			shadow.top += kCardShadowOffset;
			shadow.bottom += kCardShadowOffset;
			HBRUSH shadowBrush = CreateSolidBrush(kCardShadowColor);
			HPEN shadowPen = CreatePen(PS_NULL, 0, RGB(0, 0, 0));
			HBRUSH oldBrush = static_cast<HBRUSH>(SelectObject(hdc, shadowBrush));
			HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, shadowPen));
			RoundRect(hdc, shadow.left, shadow.top, shadow.right, shadow.bottom, radius, radius);
			SelectObject(hdc, oldBrush);
			SelectObject(hdc, oldPen);
			DeleteObject(shadowBrush);
			DeleteObject(shadowPen);

			// 圆角内的渐变：把圆角裁剪区与现有裁剪区求交，填完恢复
			const int saved = SaveDC(hdc);
			HRGN rgn = CreateRoundRectRgn(rect.left, rect.top, rect.right + 1, rect.bottom + 1, radius, radius);
			if (rgn != nullptr)
			{
				ExtSelectClipRgn(hdc, rgn, RGN_AND);
				fillVerticalGradient(hdc, rect, topColor, bottomColor);
				DeleteObject(rgn);
			}
			RestoreDC(hdc, saved);

			// 1px 描边：空心刷 + 实线笔；空心刷是系统库存对象，不归我们删
			HPEN borderPen = CreatePen(PS_SOLID, 1, kCardBorderColor);
			HBRUSH oldBorderBrush = static_cast<HBRUSH>(SelectObject(hdc, GetStockObject(HOLLOW_BRUSH)));
			HPEN oldBorderPen = static_cast<HPEN>(SelectObject(hdc, borderPen));
			RoundRect(hdc, rect.left, rect.top, rect.right, rect.bottom, radius, radius);
			SelectObject(hdc, oldBorderPen);
			SelectObject(hdc, oldBorderBrush);
			DeleteObject(borderPen);
		}

		// 把预览文本手工折成最多 maxLines 行（行间插 '\n'，交给 DrawTextW 按原样分行画）。
		// 为什么不用 DT_WORDBREAK 自己折：GDI 只在空格/词边界断行，遇到比一整行还宽的连续串
		// （长英文单词、路径、URL）不会拆开，超出 textRight 的部分会被裁掉，后面的内容也不显示。
		// 这里用 GetTextExtentExPointW 量出每行能放多少字符，然后按字符边界贪心填满每一行：
		//   - 不优先在空格处断行；英文单词被劈开是可接受的，信息密度优先
		//   - 原文的 '\r' / '\n' 当硬换行，吃一整行
		//   - 不把 UTF-16 代理对劈开
		std::wstring wrapPreviewText(HDC hdc, const std::wstring& text, int maxWidth, std::size_t maxLines)
		{
			if (text.empty() || maxWidth <= 0 || maxLines == 0)
				return text;

			const auto isSpace = [](wchar_t ch) { return ch == L' ' || ch == L'\t'; };
			const int limitWidth = maxWidth - 1;   // 留 1px 余量，避免字宽取整后刚好溢出
			std::wstring out;
			std::size_t pos = 0;
			std::size_t lineCount = 0;

			while (pos < text.size() && lineCount < maxLines)
			{
				if (lineCount > 0)
					out.push_back(L'\n');

				// 从 pos 到下一个硬换行之间的那一段
				std::size_t hardEnd = pos;
				while (hardEnd < text.size() && text[hardEnd] != L'\r' && text[hardEnd] != L'\n')
					++hardEnd;

				if (hardEnd == pos)
				{
					// 行首就是换行符：出一个空行（和原来 DT_WORDBREAK 的表现一致）
					if (text[pos] == L'\r' && pos + 1 < text.size() && text[pos + 1] == L'\n')
						pos += 2;
					else
						++pos;
					++lineCount;
					continue;
				}

				int fit = 0;
				SIZE extent{};
				GetTextExtentExPointW(hdc, text.c_str() + pos,
					static_cast<int>(hardEnd - pos), limitWidth, &fit, nullptr, &extent);
				if (fit < 0)
					fit = 0;
				std::size_t end = pos + static_cast<std::size_t>(fit);
				if (end > hardEnd)
					end = hardEnd;

				if (end < hardEnd)
				{
					// 按字符硬断：别切到 UTF-16 代理对
					if (end > pos && text[end] >= 0xDC00 && text[end] <= 0xDFFF)
						--end;
					if (end <= pos)
						end = pos + 1;
				}

				out.append(text, pos, end - pos);
				pos = end;

				if (pos == hardEnd)
				{
					// 这一行正好把到硬换行的内容吃完了：跳过换行符
					if (pos < text.size())
					{
						if (text[pos] == L'\r' && pos + 1 < text.size() && text[pos + 1] == L'\n')
							pos += 2;
						else
							++pos;
					}
				}
				else
				{
					// 行尾正好断在空格/制表符前：下一行别以这些空白开头（保持信息密度）
					while (pos < hardEnd && isSpace(text[pos]))
						++pos;
					if (pos >= hardEnd && pos < text.size())
					{
						// 余下全是空白被跳过了：把这个硬换行也吃掉，免得下一行多出一个空行
						if (text[pos] == L'\r' && pos + 1 < text.size() && text[pos + 1] == L'\n')
							pos += 2;
						else
							++pos;
					}
				}
				++lineCount;
			}
			return out;
		}

		// 画顶部切换栏。选中的 tab 垫一块浅色圆角胶囊、文字用正文色；未选中只有浅灰文字
		void paintTabBar(HDC hdc, HWND hwnd)
		{
			HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, g_font));
			SetBkMode(hdc, TRANSPARENT);

			for (int i = 0; i < kTabCount; ++i)
			{
				RECT tab = tabRectFor(hwnd, i);
				const bool selected = (static_cast<int>(g_currentView) == i);

				if (selected)
				{
					// 浅色胶囊：比背景亮一档，加 1px 细描边，像玻璃面上的一小块高光
					RECT pill = tab;
					pill.top += 1;
					pill.bottom -= 1;
					HBRUSH pillBrush = CreateSolidBrush(kTabPillColor);
					HPEN pillPen = CreatePen(PS_SOLID, 1, kTabPillBorderColor);
					HBRUSH oldPillBrush = static_cast<HBRUSH>(SelectObject(hdc, pillBrush));
					HPEN oldPillPen = static_cast<HPEN>(SelectObject(hdc, pillPen));
					RoundRect(hdc, pill.left, pill.top, pill.right, pill.bottom,
						kTabBarHeight, kTabBarHeight);
					SelectObject(hdc, oldPillBrush);
					SelectObject(hdc, oldPillPen);
					DeleteObject(pillBrush);
					DeleteObject(pillPen);
				}

				SetTextColor(hdc, selected ? kTextColor : kHintColor);
				DrawTextW(hdc, tabTitle(i), -1, &tab,
					DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
			}

			SelectObject(hdc, oldFont);
		}

		// ---------- 编辑态布局 ----------
		// 4 个修饰键 + 48 个主键格子 + 取消按钮。
		// 绘制和命中都用下面这几个矩形函数，别各自再算一遍

		constexpr int kEditModifierCount = 4;
		constexpr int kEditModifierTop = 30;
		constexpr int kEditModifierHeight = 24;
		constexpr int kEditModifierGap = 4;

		constexpr int kEditKeyCount = 48;   // A-Z 26 + 0-9 10 + F1-F12 12
		constexpr int kEditLetterCount = 26;
		constexpr int kEditDigitCount = 10;
		constexpr int kEditFunctionCount = 12;
		constexpr int kEditKeyColumns = 10;          // 字母、数字区的列数
		constexpr int kEditFunctionColumns = 6;      // F 键两行，每行 6 个
		constexpr int kEditKeyCellWidth = 24;
		constexpr int kEditKeyCellHeight = 20;
		constexpr int kEditKeyGap = 1;

		constexpr int kEditFunctionTop = 58;   // F1-F12：修饰键下面
		constexpr int kEditLetterTop = 104;    // 字母区
		constexpr int kEditDigitTop = 171;     // 0-9：字母区下面

		constexpr int kEditButtonWidth = 64;
		constexpr int kEditButtonHeight = 28;
		constexpr int kEditButtonGap = 8;

		RECT settingsModifierRect(HWND hwnd, int index)
		{
			int top = 0, bottom = 0;
			contentBounds(hwnd, top, bottom);
			int left = 0, right = 0;
			contentX(hwnd, left, right);

			const int width = (right - left - kEditModifierGap * 3) / 4;
			const int x = left + index * (width + kEditModifierGap);
			return RECT{ x, top + kEditModifierTop, x + width, top + kEditModifierTop + kEditModifierHeight };
		}

		RECT settingsKeyRect(HWND hwnd, int index)
		{
			int top = 0, bottom = 0;
			contentBounds(hwnd, top, bottom);
			int left = 0, right = 0;
			contentX(hwnd, left, right);

			// F1-F12：修饰键下面两行，每行 6 个
			if (index >= kEditLetterCount + kEditDigitCount)
			{
				const int n = index - (kEditLetterCount + kEditDigitCount);
				const int col = n % kEditFunctionColumns;
				const int row = n / kEditFunctionColumns;
				const int cellWidth = (right - left
					- (kEditFunctionColumns - 1) * kEditKeyGap) / kEditFunctionColumns;

				const int x = left + col * (cellWidth + kEditKeyGap);
				const int y = top + kEditFunctionTop + row * (kEditKeyCellHeight + kEditKeyGap);
				return RECT{ x, y, x + cellWidth, y + kEditKeyCellHeight };
			}

			// A-Z（三行）和 0-9（单独一行）共用同一套列宽
			const bool isDigit = index >= kEditLetterCount;
			const int n = isDigit ? index - kEditLetterCount : index;
			const int col = n % kEditKeyColumns;
			const int row = n / kEditKeyColumns;
			const int totalWidth = kEditKeyColumns * kEditKeyCellWidth
				+ (kEditKeyColumns - 1) * kEditKeyGap;
			const int startX = left + (right - left - totalWidth) / 2;

			const int x = startX + col * (kEditKeyCellWidth + kEditKeyGap);
			const int y = isDigit
				? top + kEditDigitTop
				: top + kEditLetterTop + row * (kEditKeyCellHeight + kEditKeyGap);
			return RECT{ x, y, x + kEditKeyCellWidth, y + kEditKeyCellHeight };
		}

		RECT settingsConfirmRect(HWND hwnd)
		{
			int top = 0, bottom = 0;
			contentBounds(hwnd, top, bottom);
			int left = 0, right = 0;
			contentX(hwnd, left, right);

			// 两个按钮作为一个整体水平居中
			const int totalWidth = kEditButtonWidth * 2 + kEditButtonGap;
			const int startX = left + (right - left - totalWidth) / 2;
			return RECT{ startX, bottom - kEditButtonHeight, startX + kEditButtonWidth, bottom };
		}

		RECT settingsCancelRect(HWND hwnd)
		{
			int top = 0, bottom = 0;
			contentBounds(hwnd, top, bottom);
			int left = 0, right = 0;
			contentX(hwnd, left, right);

			const int totalWidth = kEditButtonWidth * 2 + kEditButtonGap;
			const int startX = left + (right - left - totalWidth) / 2;
			const int cancelLeft = startX + kEditButtonWidth + kEditButtonGap;
			return RECT{ cancelLeft, bottom - kEditButtonHeight, cancelLeft + kEditButtonWidth, bottom };
		}

		// 设置页左下角的「退出 ClipVault」按钮（只在只读态显示）
		RECT settingsExitRect(HWND hwnd)
		{
			int top = 0, bottom = 0;
			contentBounds(hwnd, top, bottom);
			int left = 0, right = 0;
			contentX(hwnd, left, right);

			return RECT{ left, bottom - kSettingsExitHeight, left + kSettingsExitWidth, bottom };
		}

		const wchar_t* settingsModifierLabel(int index)
		{
			static const wchar_t* const kLabels[kEditModifierCount] = { L"Ctrl", L"Shift", L"Alt", L"Win" };
			return kLabels[index];
		}

		std::wstring settingsKeyLabel(int index)
		{
			if (index < 26)
				return std::wstring(1, static_cast<wchar_t>(L'A' + index));
			if (index < 36)
				return std::wstring(1, static_cast<wchar_t>(L'0' + (index - 26)));
			return L"F" + std::to_wstring(index - 36 + 1);
		}

		void paintSettingsEditing(HDC hdc, HWND hwnd)
		{
			HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, g_font));
			SetBkMode(hdc, TRANSPARENT);
			SetTextColor(hdc, kTextColor);

			// 当前组合：第 3 步会改成实时预览，现在先显示已生效的组合
			std::wstring text = L"当前快捷键：";
			if(g_editMods != 0)
				text = text + clipvault::core::formatModifiers(g_editMods) + L" + ";
			text = text + clipvault::core::formatKey(g_editKey);
			RECT row = settingsRowRect(hwnd, 0);
			DrawTextW(hdc, text.c_str(), -1, &row,
				DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);

			HBRUSH brush = CreateSolidBrush(kTextColor);

			// 修饰键：4 个框，文字居中
			int count = (g_editMods & clipvault::core::kModControl ? 1 : 0)
				+ (g_editMods & clipvault::core::kModShift   ? 1 : 0)
				+ (g_editMods & clipvault::core::kModAlt     ? 1 : 0)
				+ (g_editMods & clipvault::core::kModWin     ? 1 : 0);

			for (int i = 0; i < kEditModifierCount; ++i)
			{
				bool select = (g_editMods & clipvault::core::modifierBit(i)) != 0;
				bool disabled = !select && count >= 2;
				RECT r = settingsModifierRect(hwnd, i);
				if(select == true)
				{
					HBRUSH keyBrush = CreateSolidBrush(kTextColor);
					FillRect(hdc, &r, keyBrush);
					SetTextColor(hdc, kCardColor);
				}
				else if(disabled == true)
					SetTextColor(hdc, kHintColor);
				else
					SetTextColor(hdc, kTextColor);
				
				FrameRect(hdc, &r, brush);
				DrawTextW(hdc, settingsModifierLabel(i), -1, &r,
					DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
			}

			// 主键网格：A-Z、0-9、F1-F12 共 48 格
			for (int i = 0; i < kEditKeyCount; ++i)
			{
				RECT r = settingsKeyRect(hwnd, i);
				if(g_editKey == clipvault::core::keyVk(i))
				{
					HBRUSH keyBrush = CreateSolidBrush(kTextColor);
					FillRect(hdc, &r, keyBrush);
					SetTextColor(hdc, kCardColor);
				}	
				else
					SetTextColor(hdc, kTextColor);
				FrameRect(hdc, &r, brush);
				const std::wstring label = settingsKeyLabel(i);
				DrawTextW(hdc, label.c_str(), -1, &r,
					DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
			}

			// 确定 / 取消按钮
			RECT confirm = settingsConfirmRect(hwnd);
			FrameRect(hdc, &confirm, brush);
			SetTextColor(hdc, g_editMods == 0 ? kHintColor : kTextColor);
			DrawTextW(hdc, L"确定", -1, &confirm,
				DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

			// 注册失败提示：红字一行，放在按钮上方
			if (!g_hotkeyError.empty())
			{
				int left = 0, right = 0;
				contentX(hwnd, left, right);
				RECT errorRect{ left, confirm.top - 24, right, confirm.top - 4 };
				SetTextColor(hdc, RGB(200, 60, 60));
				DrawTextW(hdc, g_hotkeyError.c_str(), -1, &errorRect,
					DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
			}

			RECT cancel = settingsCancelRect(hwnd);
			FrameRect(hdc, &cancel, brush);
			SetTextColor(hdc, kTextColor);
			DrawTextW(hdc, L"取消", -1, &cancel,
				DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

			DeleteObject(brush);
			SelectObject(hdc, oldFont);
		}

		void paintSettingsView(HDC hdc, HWND hwnd)
		{
			if(g_settingsEditing)
			{
				paintSettingsEditing(hdc, hwnd);
				return;
			}

			int top = 0, bottom = 0;
			contentBounds(hwnd, top, bottom);
			int left = 0, right = 0;
			contentX(hwnd, left, right);
			HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, g_font));
			SetBkMode(hdc, TRANSPARENT);

			// ---------- 白色卡片容器（4 行设置项） ----------
			const RECT firstRow = settingsRowRect(hwnd, 0);
			const RECT lastRow = settingsRowRect(hwnd, kSettingsAutostartRow);
			RECT card{ firstRow.left, firstRow.top, lastRow.right, lastRow.bottom };

			// 玻璃卡片：投影 + 圆角内竖向渐变（上近白、下略蓝）+ 1px 浅蓝描边
			drawGlassCard(hdc, card, 8, kCardTopColor, kCardBottomColor);

			// 行间分隔线：浅色 1px，左右各缩进 12
			HBRUSH dividerBrush = CreateSolidBrush(kScrollTrackColor);
			for (int i = 1; i <= kSettingsAutostartRow; ++i)
			{
				RECT row = settingsRowRect(hwnd, i);
				RECT line{ left + 12, row.top, right - 12, row.top + 1 };
				FillRect(hdc, &line, dividerBrush);
			}
			DeleteObject(dividerBrush);

			// 文本行的左右内边距
			constexpr int kRowPadX = 12;

			// ---------- 第 0 行：当前快捷键（左标签，右值） ----------
			RECT row = settingsRowRect(hwnd, 0);
			RECT label = row;
			label.left += kRowPadX;
			label.right -= kRowPadX;
			SetTextColor(hdc, kTextColor);
			DrawTextW(hdc, L"当前快捷键", -1, &label,
				DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

			const std::wstring value = g_hotkeyMods + L" + " + g_hotkeyKey;
			SetTextColor(hdc, kHintColor);
			DrawTextW(hdc, value.c_str(), -1, &label,
				DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

			// ---------- 第 1、2 行：数据入口（右侧小箭头） ----------
			const wchar_t* entryLabels[2] = { L"打开数据目录", L"打开设置文件" };
			for (int i = 0; i < 2; ++i)
			{
				RECT r = settingsRowRect(hwnd, i + 1);
				r.left += kRowPadX;
				r.right -= kRowPadX;

				SetTextColor(hdc, kTextColor);
				DrawTextW(hdc, entryLabels[i], -1, &r,
					DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

				SetTextColor(hdc, kHintColor);
				DrawTextW(hdc, L"›", -1, &r,
					DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
			}

			// ---------- 第 3 行：开机自启动 ----------
			row = settingsRowRect(hwnd, kSettingsAutostartRow);
			RECT autoLabel = row;
			autoLabel.left += kRowPadX;
			autoLabel.right -= kRowPadX;
			SetTextColor(hdc, kTextColor);
			DrawTextW(hdc, L"开机自启动", -1, &autoLabel,
				DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

			const int boxSize = kSettingsCheckboxSize;
			RECT box{};
			box.right = row.right - kRowPadX;
			box.left = box.right - boxSize;
			box.top = (row.top + row.bottom - boxSize) / 2;
			box.bottom = box.top + boxSize;

			HBRUSH boxBrush = CreateSolidBrush(kTextColor);
			FrameRect(hdc, &box, boxBrush);
			DeleteObject(boxBrush);

			if (g_autoStart)
			{
				// 勾选态：画一个两段折线的勾，2px 的笔
				HPEN tickPen = CreatePen(PS_SOLID, 2, kTextColor);
				HPEN oldTickPen = static_cast<HPEN>(SelectObject(hdc, tickPen));
				MoveToEx(hdc, box.left + 3, box.top + 8, nullptr);
				LineTo(hdc, box.left + 7, box.top + 12);
				LineTo(hdc, box.left + 13, box.top + 4);
				SelectObject(hdc, oldTickPen);
				DeleteObject(tickPen);
			}

			// ---------- 左下角「退出 ClipVault」：玻璃圆角按钮 ----------
			RECT exitRect = settingsExitRect(hwnd);
			drawGlassCard(hdc, exitRect, 8, kCardTopColor, kCardBottomColor);
			SetTextColor(hdc, kTextColor);
			DrawTextW(hdc, L"退出 ClipVault", -1, &exitRect,
				DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

			SelectObject(hdc, oldFont);
		}

		void openSettingsEntry(int index)
		{
			const std::size_t pos = g_configPath.rfind(L'\\');
    		const std::wstring dir = (pos == std::wstring::npos)
        		? g_configPath : g_configPath.substr(0, pos);

			const HINSTANCE result = (index == 0)
        		? ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL)
        		: ShellExecuteW(nullptr, L"open", L"notepad.exe", g_configPath.c_str(), nullptr, SW_SHOWNORMAL);

    		if (reinterpret_cast<std::intptr_t>(result) <= 32)
        		std::printf("[settings] open failed: %d\n", index);
		}

		// 切换视图。滚动和悬停一律重置 —— 三个视图共用一份滚动偏移，
		// 各记各的收益不大，重置实现简单、行为好预期
		void switchView(HWND hwnd, View view)
		{
			if (g_currentView == view)
				return;

			g_currentView = view;
			g_scrollOffsetPx = 0;
			g_scrollRemainderPx = 0;
			g_hoverIndex = kNoHover;
			g_pressedIndex = kNoHover;
			g_pressedOnStar = false;
			g_pressedOnTrash = false;
			g_settingsEditing = false;
			g_pressedSettingsRow = -1;
			g_pressedSettingsButtonIndex = -1;
			g_pressedSettingsButtonKind = -1;
			g_pressedSettingsButton = -1;
			g_hotkeyError.clear();

			// 列表和收藏共用 g_rows：切换后立刻按当前视图重新查一次
			if (view == View::List || view == View::Favorites)
			{
				auto* store = reinterpret_cast<clipvault::core::ClipStore*>(
					GetWindowLongPtrW(hwnd, GWLP_USERDATA));
				if (store != nullptr)
					rebuildRows(*store, hwnd);
			}

			InvalidateRect(hwnd, nullptr, FALSE);
		}

		// 重建列表缓存：重新查库，生成预览与时间文案。调用点：窗口创建、热键唤出、
		// 切到列表/收藏视图、剪贴板入库、收藏/取消收藏、删除条目。
		// hwnd 只用来量客户区高度（滚动上限依赖窗口尺寸）
		void rebuildRows(clipvault::core::ClipStore& store, HWND hwnd)
		{
			g_rows.clear();
			// 列表换了就不再有"悬停的那条"，否则下标会指向一条已经不存在的内容
			g_hoverIndex = kNoHover;
			g_pressedIndex = kNoHover;
			try
			{
				// 数据源按当前视图选：列表视图查 clips，收藏视图查 favorites。
				// 收藏视图的行 id 是 favorites.id，和 clips.id 是两套自增编号
				const auto records = (g_currentView == View::Favorites)
					? store.favorites()
					: store.recent(clipvault::core::kClipLimit);

				// 所有条目共用同一个「现在」，否则同一屏里相邻两条可能差出几毫秒，
				// 分档边界上会出现「刚刚」和「1分钟前」并排的怪象
				const std::int64_t nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
					std::chrono::system_clock::now().time_since_epoch()).count();

				g_rows.reserve(records.size());
				for (const auto& record : records)
				{
					ClipRow row;
					row.id = record.id;
					row.content = record.content;
					row.text = toWide(
						clipvault::core::preparePreview(record.content, kPreviewBytes));
					row.lastUsedAt = record.lastUsedAt;
					row.timeText = toWide(clipvault::core::formatRelativeTime(
						record.lastUsedAt, nowMs));
					row.isFavorite = record.isFavorite;
					g_rows.push_back(std::move(row));
				}
			}
			catch (const std::exception& e)
			{
				// 消息处理函数里不能让异常跑出去，穿过消息循环会直接终止进程
				std::printf("[list] rebuild failed: %s\n", e.what());
			}

			// 列表可能变短（换了库、条数被 trim 掉），像素偏移要夹到新上限，
			// 否则会滚出一片空白
			const int maxPx = maxScrollPx(hwnd);
			if (g_scrollOffsetPx > maxPx)
				g_scrollOffsetPx = maxPx;
		}

		// 定时刷新相对时间角标：只按当前时间重算每条 timeText，不查库，
		// 也不动滚动、悬停、按下状态。同一屏仍共用一个 nowMs。
		void refreshRowTimes()
		{
			const std::int64_t nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
				std::chrono::system_clock::now().time_since_epoch()).count();
			for (auto& row : g_rows)
			{
				row.timeText = toWide(clipvault::core::formatRelativeTime(
					row.lastUsedAt, nowMs));
			}
		}

		LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
		{
			switch (msg)
			{
			case WM_DESTROY:
				KillTimer(hwnd, kTimeRefreshTimerId);
				RemoveClipboardFormatListener(hwnd);
				// 注销热键。不注销的话这个组合键会被一个已经不存在的窗口占着，
				// 直到进程完全退出
				UnregisterHotKey(hwnd, g_activeHotkeyId);
				// 先把托盘图标摘掉，否则进程退出后任务栏会留一个点不动的残影
				removeTrayIcon(hwnd);
				// 兜底：万一是在按住鼠标的状态下窗口被关掉，
				// 这里把捕获解掉，否则这份捕获会一直留着，别的窗口收不到鼠标
				ReleaseCapture();
				// 角标字体可能是自建的，也可能退回到了正文那份 —— 别把同一份删两次
				if (g_timeFont != nullptr && g_timeFont != g_font)
				{
					DeleteObject(g_timeFont);
				}
				g_timeFont = nullptr;
				// 图标字体同理：可能是自建的，也可能退回到了正文字体
				if (g_iconFont != nullptr && g_iconFont != g_font)
				{
					DeleteObject(g_iconFont);
				}
				g_iconFont = nullptr;

				// 字体此时没被任何 DC 选着（绘制时换回过旧字体），可以安全删除。
				// GetStockObject 拿到的系统字体不归我们管，g_fontOwned 用来区分。
				if (g_fontOwned && g_font != nullptr)
				{
					DeleteObject(g_font);
				}
				g_font = nullptr;
				g_fontOwned = false;

				// 保存窗口位置。GetWindowRect 拿到的是屏幕坐标，
				// 和启动时 CreateWindowExW 的 x / y 语义一致
				if (!g_configPath.empty())
				{
					RECT rect{};
					GetWindowRect(hwnd, &rect);

					AppConfig saved;
					saved.windowX = rect.left;
					saved.windowY = rect.top;
					saved.hotkeyMods = g_hotkeyMods;
					saved.hotkeyKey = g_hotkeyKey;
					if (!saveConfig(g_configPath, saved))
						std::printf("[config] save failed\n");
				}

				PostQuitMessage(0);
				return 0;

			case kTrayMessage:
			{
				// 托盘图标的回调。lParam 的低字是鼠标动作
				switch (LOWORD(lParam))
				{
				// 左键单击：第 3 版协议发 WM_LBUTTONUP，第 4 版发 NIN_SELECT。
				// 两个都认，免得因为协议版本不同丢事件
				case WM_LBUTTONUP:
				case NIN_SELECT:
				case WM_LBUTTONDBLCLK:
					// 点图标 = 把窗口叫出来并放到最前
					ShowWindow(hwnd, SW_SHOW);
					SetForegroundWindow(hwnd);
					return 0;

				// 右键：第 3 版发 WM_RBUTTONUP，第 4 版发 WM_CONTEXTMENU
				case WM_RBUTTONUP:
				case WM_CONTEXTMENU:
				{
					// 弹菜单之前必须先把窗口设成前台窗口。
					// 这是托盘菜单的老坑：不设的话，点菜单外面菜单不会消失，
					// 得随便点一下别处才收起来
					SetForegroundWindow(hwnd);

					HMENU menu = CreatePopupMenu();
					if (menu == nullptr)
						return 0;
					AppendMenuW(menu, MF_STRING, kMenuExit, L"退出");

					POINT cursor{};
					GetCursorPos(&cursor);

					// TPM_RETURNCMD：把用户选的项直接当返回值给我们，不发 WM_COMMAND。
					// 返回 0 表示用户点了菜单外面，等于取消
					const UINT chosen = static_cast<UINT>(TrackPopupMenu(menu,
						TPM_RETURNCMD | TPM_RIGHTBUTTON,
						cursor.x, cursor.y, 0, hwnd, nullptr));

					DestroyMenu(menu);

					if (chosen == kMenuExit)
						DestroyWindow(hwnd);
					return 0;
				}

				default:
					return 0;
				}
			}

			case WM_HOTKEY:
				// 热键唤出。这里的 wParam 是注册时给的 id，不是虚拟键
				if (wParam == g_activeHotkeyId)
				{
					// 隐藏期间列表可能已经变了（隐藏时照样收剪贴板通知，
					// 但 WM_PAINT 不会触发），所以唤出前重建一次，保证看到的是最新的
					auto* store = reinterpret_cast<clipvault::core::ClipStore*>(
						GetWindowLongPtrW(hwnd, GWLP_USERDATA));
					if (store != nullptr)
						rebuildRows(*store, hwnd);

					// 唤出是"找东西"，总是回到列表，不保留上次停留的视图
					switchView(hwnd, View::List);

					ShowWindow(hwnd, SW_SHOW);
					// 只是 ShowWindow 的话，窗口可能出现在别的窗口下面
					// 或者拿不到输入焦点，热键唤出的窗口必须能被直接操作
					SetForegroundWindow(hwnd);
					return 0;
				}
				break;

			case WM_ACTIVATE:
				// 失去激活就收起来，像启动器一样
				if (LOWORD(wParam) == WA_INACTIVE && g_trayReady)
				{
					ShowWindow(hwnd, SW_HIDE);
					return 0;
				}
				break;

			case WM_TIMER:
				if (wParam == kTimeRefreshTimerId)
				{
					// 隐藏时没人看，且热键唤出本来就会重建；只有列表/收藏视图显示时间角标
					if (IsWindowVisible(hwnd) &&
						(g_currentView == View::List || g_currentView == View::Favorites))
					{
						refreshRowTimes();
						InvalidateRect(hwnd, nullptr, FALSE);
					}
					return 0;
				}
				break;

			case WM_KEYDOWN:
				if (wParam == VK_ESCAPE)
				{
					// 有托盘：收起窗口，进程继续在后台记剪贴板。
					// 没有托盘：隐藏之后叫不回来也没法退出，只能直接结束
					if (g_trayReady)
						ShowWindow(hwnd, SW_HIDE);
					else
						DestroyWindow(hwnd);
					return 0;
				}
				break;

			case WM_ERASEBKGND:
				// 背景在 WM_PAINT 里一次性画完，这里返回 1 告诉系统"别再擦一遍"，
				// 否则系统先刷一遍再画，中间会闪
				return 1;

			case WM_PAINT:
			{
				PAINTSTRUCT ps{};
				HDC screenDc = BeginPaint(hwnd, &ps);

				RECT clientRect{};
				GetClientRect(hwnd, &clientRect);

				// 双缓冲：所有绘制先画到内存位图，最后一次贴到屏幕上。
				// 单缓冲时每条卡片都是"先被淡蓝盖住、再重新画上去"，
				// 点击触发重绘的那一瞬间能看见卡片消失又出现，也就是"闪一下"
				HDC hdc = CreateCompatibleDC(screenDc);
				HBITMAP backBuffer = CreateCompatibleBitmap(screenDc,
					clientRect.right, clientRect.bottom);
				HBITMAP oldBackBuffer = static_cast<HBITMAP>(SelectObject(hdc, backBuffer));

				// 整片铺竖向渐变：顶部亮、底部略深，这就是窗口底色。
				// 白色交给每条记录的卡片，露出来的渐变蓝就是卡片之间的间隙和四周留边
				fillGlassBackdrop(hdc, clientRect);

				// ---------- 顶部切换栏 ----------
				paintTabBar(hdc, hwnd);

				// 设置视图直接画自己的页面；列表和收藏视图共用下面的卡片列表绘制
				if (g_currentView == View::Settings)
				{
					paintSettingsView(hdc, hwnd);

					BitBlt(screenDc, 0, 0, clientRect.right, clientRect.bottom, hdc, 0, 0, SRCCOPY);
					SelectObject(hdc, oldBackBuffer);
					DeleteObject(backBuffer);
					DeleteDC(hdc);
					EndPaint(hwnd, &ps);
					return 0;
				}

				// ---------- 列表 ----------
				// 文字背景设为透明，否则每行会带一块矩形背景色，
				// 把卡片和圆角处露出的淡蓝盖成方块
				SetBkMode(hdc, TRANSPARENT);
				SetTextColor(hdc, kTextColor);
				HFONT previousFont = static_cast<HFONT>(SelectObject(hdc, g_font));

				const int contentLeft = kMargin + kContentPadding;
				const int contentRight = clientRect.right - kMargin - kContentPadding;

				// 上下边界和命中测试共用 contentBounds，别在这里另算一份 ——
				// 否则 tab 栏高度一改，绘制就从 tab 下面开始，把 tab 盖掉
				int contentTop = 0;
				int contentBottom = 0;
				contentBounds(hwnd, contentTop, contentBottom);
				contentTop += kListTopGap;   // 第一张卡片和 tab 栏之间留一点空隙

				// 文本只在左侧这一段里折行，右侧 kTimeSlotWidth 是信息列。
				// 窗口加宽了，文本区宽度保持和加宽前一致
				const int textRight = contentRight - kTimeSlotWidth;

				// 只画能完整放下的条数，其余的靠像素滚动翻
				const int available = contentBottom - contentTop;
				const int stride = g_itemHeight + kItemGap;

				// 偏移是像素，先夹一次上限：rows 变短后可能还停在旧值上
				const int maxPx = maxScrollPx(hwnd);
				if (g_scrollOffsetPx > maxPx)
					g_scrollOffsetPx = maxPx;
				const int offsetPx = g_scrollOffsetPx;

				// 从被遮住的最上面那条开始画，并多画一条兜底 ——
				// 像素偏移可能让边界那条正好落在裁剪线之外
				std::size_t firstRow = 0;
				std::size_t count = 0;
				if (stride > 0 && available > 0 && !g_rows.empty())
				{
					firstRow = static_cast<std::size_t>(offsetPx / stride);
					if (firstRow >= g_rows.size())
						firstRow = g_rows.size() - 1;
					const std::size_t visibleRows =
						static_cast<std::size_t>(available / stride) + 2;
					count = std::min(visibleRows, g_rows.size() - firstRow);
				}

				// 一条都放不下（库是空的，或窗口小到连一条都容不下）：
				// 在内容区正中画一行灰字，否则整片淡蓝分不清"没数据"和"程序坏了"
				if (count == 0)
				{
					SetTextColor(hdc, kHintColor);

					RECT area{};
					area.left = contentLeft;
					area.top = contentTop;
					area.right = contentRight;
					area.bottom = contentBottom;
					const wchar_t* emptyText = (g_currentView == View::Favorites)
						? L"暂无收藏" : L"暂无记录";
					DrawTextW(hdc, emptyText, -1, &area,
						DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

					SelectObject(hdc, previousFont);

					// 一次性贴到屏幕，然后释放后备位图
					BitBlt(screenDc, 0, 0, clientRect.right, clientRect.bottom, hdc, 0, 0, SRCCOPY);
					SelectObject(hdc, oldBackBuffer);
					DeleteObject(backBuffer);
					DeleteDC(hdc);
					EndPaint(hwnd, &ps);
					return 0;
				}

				// 像素滚动会让最上面那条只露出下半截，它的矩形 top 会跑到
				// 内容区上方 —— 不裁剪就会画进顶部拖动区。
				// 滚动条在右侧、不受这次裁剪影响。SaveDC 记住当前选中对象和裁剪区，
				// RestoreDC 一并还原，省掉手工换回 previousBrush 那一步
				const int savedDc = SaveDC(hdc);
				IntersectClipRect(hdc,
					contentLeft - kCardPadding, contentTop,
					contentRight + kCardPadding, contentBottom);

				for (std::size_t i = 0; i < count; ++i)
				{
					// 屏幕上的第 i 条对应 g_rows 里的 firstRow + i。
					// top 已经减掉像素偏移，最上面那条可能是负值，交给裁剪
					const std::size_t index = firstRow + i;

					// DrawTextW 第 4 个参数是非 const 的 LPRECT，
					// 必须传一个能取地址的局部变量（对临时对象取地址不合法）
					RECT row{};
					row.left = contentLeft;
					row.top = contentTop + static_cast<int>(index) * stride - offsetPx;
					row.right = textRight;
					row.bottom = row.top + g_itemHeight;

					// 先铺卡片，再画文字。顺序反了卡片会盖住刚画好的字。
					// 卡片比文字矩形四周各外扩 kCardPadding，文字才有内边距感。
					// 卡片横跨整行（含右侧信息列），而文本矩形只占左边那一段，
					// 所以卡片边界取 contentRight，不能用 row.right
					RECT block{};
					block.left = contentLeft - kCardPadding;
					block.top = row.top - kCardPadding;
					block.right = contentRight + kCardPadding;
					block.bottom = row.bottom + kCardPadding;

					// 按下优先于悬停：按住时鼠标一定停在这一条上，该显示更深的那档。
					// 三档状态各是一对"上亮下略蓝"的渐变色，画成玻璃卡片（投影 + 渐变 + 描边）
					COLORREF topColor = kCardTopColor;
					COLORREF bottomColor = kCardBottomColor;
					if (index == g_pressedIndex)
					{
						topColor = kCardPressedTopColor;
						bottomColor = kCardPressedBottomColor;
					}
					else if (index == g_hoverIndex)
					{
						topColor = kCardHoverTopColor;
						bottomColor = kCardHoverBottomColor;
					}
					drawGlassCard(hdc, block, kCardRadius, topColor, bottomColor);

					// 手工折行（最多两行，见 wrapPreviewText）。折好后不能再给 DrawTextW 传
					// DT_WORDBREAK：那样它会把折好的长串行再按词边界重排，把超长单词又推走。
					// 这里只保留 DT_NOPREFIX（'&' 不当加速键前缀）让 DrawTextW 按我们插的 '\n' 画
					const std::wstring wrapped = wrapPreviewText(hdc, g_rows[index].text, textRight - contentLeft, 2);
					DrawTextW(hdc, wrapped.c_str(), -1, &row,
						DT_LEFT | DT_TOP | DT_NOPREFIX);

					// 角标：右上角的相对时间。只换字体和颜色，不影响正文
					SelectObject(hdc, g_timeFont);
					SetTextColor(hdc, kTimeColor);

					// 时间独占右侧信息列，右对齐到卡片内沿（卡片外扩 3，这里收到 +1）
					RECT timeRect{};
					timeRect.left = textRight;
					timeRect.top = row.top + kTimeAreaTop;
					timeRect.right = contentRight + 1;
					timeRect.bottom = row.bottom;
					DrawTextW(hdc, g_rows[index].timeText.c_str(), -1, &timeRect,
						DT_RIGHT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);

					// 换回正文字体，下一轮的正文 DrawTextW 还要用
					SelectObject(hdc, g_font);
					SetTextColor(hdc, kTextColor);

					// 动作图标：只在鼠标悬停的那一行出现，平时不干扰阅读。
					// 星标和垃圾桶并排在信息列里、纵向居中
					if (index == g_hoverIndex)
					{
						const int iconTop = row.top + (g_itemHeight - kActionSize) / 2 + kActionTopOffset;

						RECT star{};
						star.left = row.right + kActionLeftOffset;
						star.top = iconTop;
						star.right = star.left + kActionSize;
						star.bottom = star.top + kActionSize;
						drawStar(hdc, star, g_rows[index].isFavorite);

						RECT trash{};
						trash.left = star.right + kActionGap;
						trash.top = iconTop;
						trash.right = trash.left + kActionSize;
						trash.bottom = trash.top + kActionSize;
						drawTrash(hdc, trash, kTrashColor);
					}
				}

				// 恢复选中对象和裁剪区
				RestoreDC(hdc, savedDc);

				// ---------- 滚动条 ----------
				// 只在内容放不下时显示。滑块位置按像素比例算，和条目序号无关，
				// 所以滚动看起来是连续的
				const std::size_t totalRows = g_rows.size();
				const std::size_t visibleRows = visibleRowCount(hwnd);
				if (totalRows > visibleRows && maxPx > 0)
				{
					const int trackHeight = contentBottom - contentTop;
					const int barLeft = clientRect.right - kMargin - kScrollBarWidth;
					const int barRight = barLeft + kScrollBarWidth;

					HBRUSH trackBrush = CreateSolidBrush(kScrollTrackColor);
					HBRUSH thumbBrush = CreateSolidBrush(kScrollThumbColor);
					HPEN nullPen = CreatePen(PS_NULL, 0, RGB(0, 0, 0));
					HBRUSH oldBrush = static_cast<HBRUSH>(SelectObject(hdc, trackBrush));
					HPEN oldPen = static_cast<HPEN>(SelectObject(hdc, nullPen));

					RoundRect(hdc, barLeft, contentTop, barRight, contentBottom,
						kScrollBarWidth, kScrollBarWidth);

					int thumbHeight = trackHeight * static_cast<int>(visibleRows)
						/ static_cast<int>(totalRows);
					if (thumbHeight < kScrollBarMinThumb)
						thumbHeight = kScrollBarMinThumb;
					if (thumbHeight > trackHeight)
						thumbHeight = trackHeight;

					const int travel = trackHeight - thumbHeight;
					const int thumbTop = contentTop
						+ (travel > 0 ? travel * offsetPx / maxPx : 0);

					SelectObject(hdc, thumbBrush);
					RoundRect(hdc, barLeft, thumbTop, barRight, thumbTop + thumbHeight,
						kScrollBarWidth, kScrollBarWidth);

					SelectObject(hdc, oldBrush);
					SelectObject(hdc, oldPen);
					DeleteObject(trackBrush);
					DeleteObject(thumbBrush);
					DeleteObject(nullPen);
				}

				SelectObject(hdc, previousFont);

				// 一次性贴到屏幕，然后释放后备位图。
				// 必须先换回原来的位图再 DeleteObject，否则位图还选在 DC 里删不掉
				BitBlt(screenDc, 0, 0, clientRect.right, clientRect.bottom, hdc, 0, 0, SRCCOPY);
				SelectObject(hdc, oldBackBuffer);
				DeleteObject(backBuffer);
				DeleteDC(hdc);

				EndPaint(hwnd, &ps);
				return 0;
			}

			case WM_MOUSEWHEEL:
			{
				// 列表和收藏都走卡片列表，可滚动；设置视图没有可滚动内容
				if (g_currentView == View::Settings)
					return 0;

				// wParam 高字是有符号增量，一格滚轮是 WHEEL_DELTA（120）。
				// 触摸板会发 30/60 这种零碎值，换算成像素不足 1 的部分留到下次，
				// 否则轻扫会被反复取整成 0，完全没有反应
				g_scrollRemainderPx += GET_WHEEL_DELTA_WPARAM(wParam) * kScrollStepPx;
				const int deltaPx = g_scrollRemainderPx / WHEEL_DELTA;
				if (deltaPx != 0)
					g_scrollRemainderPx -= deltaPx * WHEEL_DELTA;

				// 滚轮往前推（增量正）是想看更新的内容，列表往上卷，偏移减小
				if (deltaPx != 0 && scrollByPx(hwnd, -deltaPx))
					InvalidateRect(hwnd, nullptr, FALSE);
				return 0;
			}

			case WM_MOUSEMOVE:
			{
				// 列表和收藏视图都有可悬停的条目
				if (g_currentView == View::Settings)
					return 0;

				// 鼠标按着时不更新悬停。这种状态有两种来源：
				//   1. 正在拖窗口 —— 按住顶部 HTCAPTION 区，系统进入自己的移动循环，
				//      期间照样往窗口送 WM_MOUSEMOVE。窗口在跟着鼠标跑，
				//      鼠标相对窗口的位置一直在变，不挡住的话高亮会跟着乱跳
				//   2. 在卡片上按住拖动 —— 那时该显示的是按下态，不需要悬停
				if (wParam & MK_LBUTTON)
					return 0;

				// 第一次移动时向系统登记"鼠标离开"通知。
				// 不登记就收不到 WM_MOUSELEAVE，鼠标移出窗口后高亮会一直挂着。
				// 登记是一次性的，触发 WM_MOUSELEAVE 之后要重新登记
				if (!g_mouseTracking)
				{
					TRACKMOUSEEVENT track{};
					track.cbSize = sizeof(track);
					track.dwFlags = TME_LEAVE;
					track.hwndTrack = hwnd;
					TrackMouseEvent(&track);
					g_mouseTracking = true;
				}

				// 把鼠标纵坐标换算成第几条。
				// 卡片之间的 4px 间隙也算进上下相邻的那条，肉眼分辨不出来
				const std::size_t index = hitTestRow(hwnd, GET_Y_LPARAM(lParam));

				// 只在真的换了条目时重绘，鼠标每动一像素都刷屏没必要
				if (index != g_hoverIndex)
				{
					g_hoverIndex = index;
					InvalidateRect(hwnd, nullptr, FALSE);
				}
				return 0;
			}

			case WM_MOUSELEAVE:
				g_mouseTracking = false;
				g_pressedTab = -1;
				g_pressedSettingsRow = -1;
				g_pressedSettingsButton = -1;
				g_pressedSettingsButtonKind = -1;
				g_pressedSettingsButtonIndex = -1;
				if (g_hoverIndex != kNoHover)
				{
					g_hoverIndex = kNoHover;
					InvalidateRect(hwnd, nullptr, FALSE);
				}
				return 0;

			case WM_LBUTTONDOWN:
			{
				// tab 栏优先：按在 tab 上只记录下标，切换放在松开时做（和 R4 一致）
				const POINT tabPoint{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
				for (int i = 0; i < kTabCount; ++i)
				{
					RECT tab = tabRectFor(hwnd, i);
					if (PtInRect(&tab, tabPoint))
					{
						g_pressedTab = i;
						SetCapture(hwnd);
						InvalidateRect(hwnd, nullptr, FALSE);
						return 0;
					}
				}

				if(g_currentView == View::Settings)
				{
					const POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
					if(g_settingsEditing)
					{
						RECT cancel = settingsCancelRect(hwnd);
						RECT confirm = settingsConfirmRect(hwnd);
						if(PtInRect(&confirm, pt))
						{
							if(g_editMods == 0)
								return 0;
							g_pressedSettingsButton = 0;
							SetCapture(hwnd);
							return 0;
						}
						else if (PtInRect(&cancel, pt))
						{
							g_pressedSettingsButton = 1;
							SetCapture(hwnd);
							return 0;
						}
						else
						{
							RECT r;
							for(int index = 0; index < 4; index++)
							{
								r = settingsModifierRect(hwnd, index);
								if (PtInRect(&r, pt))
								{
									g_pressedSettingsButtonKind = 0;
									g_pressedSettingsButtonIndex = index;
									SetCapture(hwnd);
									return 0;
								}
							}
							for(int index = 0; index < 48; index++)
							{
								r = settingsKeyRect(hwnd, index);
								if (PtInRect(&r, pt))
								{
									g_pressedSettingsButtonKind = 1;
									g_pressedSettingsButtonIndex = index;
									SetCapture(hwnd);
									return 0;
								}
							}
							return 0;
						}
					}
					// 设置页左下角「退出 ClipVault」按钮
					RECT exitRect = settingsExitRect(hwnd);
					if (PtInRect(&exitRect, pt))
					{
						g_pressedSettingsButton = 2;
						SetCapture(hwnd);
						return 0;
					}
					for(int i = 0; i <= kSettingsAutostartRow; i++)
					{
						RECT r = settingsRowRect(hwnd, i);
						    if (PtInRect(&r, pt))
							{
								g_pressedSettingsRow = i;
								SetCapture(hwnd);
								return 0;
							}
					}
					return 0;
				}

				// 设置视图在前面已经单独处理；列表和收藏共用下面的条目命中
				if (g_currentView == View::Settings)
					return 0;

				// 按下时只判断落点、改视觉，动作一律放松开时执行（R4）。
				// 这里要区分按的是星标还是卡片，松开时才知道该收藏还是该写回
				const std::size_t index = hitTestRow(hwnd, GET_Y_LPARAM(lParam));

				g_pressedOnStar = false;
				g_pressedOnTrash = false;
				if (index != kNoHover && index < g_rows.size())
				{
					POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
					RECT star = starRectFor(hwnd, index);
					RECT trash = trashRectFor(hwnd, index);

					// 垃圾桶优先：两个矩形不重叠，但顺序写死更不容易出意外
					if (PtInRect(&trash, pt))
						g_pressedOnTrash = true;
					else if (PtInRect(&star, pt))
						g_pressedOnStar = true;
				}

				if (index != g_pressedIndex)
				{
					g_pressedIndex = index;
					InvalidateRect(hwnd, nullptr, FALSE);
				}

				// 跟系统说"我要按住东西了"：从此不管鼠标跑到哪，
				// 消息都送回这个窗口。不这么做的话，按下后把鼠标拖出窗口再松开，
				// 窗口收不到"松开"，那条卡片会一直显示成按下的样子
				SetCapture(hwnd);
				return 0;
			}

			case WM_LBUTTONUP:
			{
				// 松开在 tab 上：切换视图。枚举顺位和 tab 下标一致，可以直接转
				if (g_pressedTab >= 0)
				{
					const int pressedTab = g_pressedTab;
					g_pressedTab = -1;

					// 松开时还在同一个 tab 上才切换；拖出去等于取消
					const POINT tabPoint{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
					RECT tab = tabRectFor(hwnd, pressedTab);
					if (PtInRect(&tab, tabPoint))
						switchView(hwnd, static_cast<View>(pressedTab));

					ReleaseCapture();
					InvalidateRect(hwnd, nullptr, FALSE);
					return 0;
				}

				if(g_pressedSettingsRow > 0 && g_pressedSettingsRow <= 2)
				{
					const int pressed = g_pressedSettingsRow;
					g_pressedSettingsRow = -1;

					const POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
					RECT r = settingsRowRect(hwnd, pressed);
					if (PtInRect(&r, pt))
						openSettingsEntry(pressed - 1);

					ReleaseCapture();
					return 0;
				}
				else if(g_pressedSettingsRow == 0)
				{
					g_pressedSettingsRow = -1;
					const POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
					RECT r = settingsRowRect(hwnd, 0);
					if (PtInRect(&r, pt))
					{
						g_settingsEditing = true;
						g_hotkeyError.clear();
						const clipvault::core::Hotkey hk =
    						clipvault::core::parseHotkey(g_hotkeyMods, g_hotkeyKey);
						g_editMods = hk.mods;
						g_editKey = hk.key;
						InvalidateRect(hwnd, nullptr, FALSE);
					}			
					ReleaseCapture();
					return 0;
				}
				else if(g_pressedSettingsRow == kSettingsAutostartRow)
				{
					g_pressedSettingsRow = -1;
					const POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
					RECT r = settingsRowRect(hwnd, kSettingsAutostartRow);
					if (PtInRect(&r, pt))
					{
						// 切换真实的开机自启动：写 / 删 HKCU\...\Run 下的 ClipVault 值。
						// 写失败就保持界面状态不变，免得显示成已启用其实没写进去
						const bool want = !g_autoStart;
						if (writeAutoStart(want))
							g_autoStart = want;
						else
							std::printf("[autostart] write failed\n");
						InvalidateRect(hwnd, nullptr, FALSE);
					}
					ReleaseCapture();
					return 0;
				}
				else if(g_pressedSettingsButton != -1)
				{
					const int pressed = g_pressedSettingsButton;
    				g_pressedSettingsButton = -1;
					const POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
					RECT r = settingsCancelRect(hwnd);
					if (pressed == 0)
						r = settingsConfirmRect(hwnd);
					else if (pressed == 2)
						r = settingsExitRect(hwnd);
					if (PtInRect(&r, pt))
					{
						if (pressed == 2)
						{
							// 退出程序：DestroyWindow 触发 WM_DESTROY（注销热键、摘托盘、保存窗口位置），
							// 随后 PostQuitMessage 让消息循环结束、进程退出
							DestroyWindow(hwnd);
							return 0;
						}
						else if(pressed == 1)
						{
							g_settingsEditing = false;
							g_hotkeyError.clear();
        					InvalidateRect(hwnd, nullptr, FALSE);
						}
						else
						{
							const int newId = (g_activeHotkeyId == 1) ? 2 : 1;
							const clipvault::core::Hotkey current =
								clipvault::core::parseHotkey(g_hotkeyMods, g_hotkeyKey);

							if (current.key == g_editKey && current.mods == g_editMods)
							{
								// 组合没变：不重新注册，直接回到只读态
								g_settingsEditing = false;
								g_hotkeyError.clear();
								InvalidateRect(hwnd, nullptr, FALSE);
							}
							else if (RegisterHotKey(hwnd, newId, g_editMods, g_editKey))
							{
								// 新组合先注册成功，再注销旧的，避免两头落空
								UnregisterHotKey(hwnd, g_activeHotkeyId);
								g_activeHotkeyId = newId;
								g_hotkeyKey = clipvault::core::formatKey(g_editKey);
								g_hotkeyMods = clipvault::core::formatModifiers(g_editMods);

								// 立刻写回 config.ini：新的热键 + 当前窗口位置
								RECT windowRect{};
								GetWindowRect(hwnd, &windowRect);
								clipvault::platform::win32::AppConfig saved;
								saved.windowX = windowRect.left;
								saved.windowY = windowRect.top;
								saved.hotkeyMods = g_hotkeyMods;
								saved.hotkeyKey = g_hotkeyKey;
								if (!clipvault::platform::win32::saveConfig(g_configPath, saved))
									std::printf("[config] save failed\n");

								g_settingsEditing = false;
								g_hotkeyError.clear();
								InvalidateRect(hwnd, nullptr, FALSE);
							}
							else
							{
								// 注册失败：旧热键原样保留，留在编辑态给出提示
								const DWORD error = GetLastError();
								g_hotkeyError = (error == ERROR_HOTKEY_ALREADY_REGISTERED)
									? L"该组合已被占用"
									: L"热键注册失败";
								InvalidateRect(hwnd, nullptr, FALSE);
							}
						}
					}
					ReleaseCapture();
					return 0;
				}
				else if(g_pressedSettingsButtonKind != -1)
				{
					int kind = g_pressedSettingsButtonKind;
					int index = g_pressedSettingsButtonIndex;
					g_pressedSettingsButtonKind = -1;
					g_pressedSettingsButtonIndex = -1;
					RECT r = (kind == 0)?
						settingsModifierRect(hwnd,index):
						settingsKeyRect(hwnd,index);
					const POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
					
					if (PtInRect(&r, pt))
					{
						if(kind == 0)
						{
							int count = (g_editMods & clipvault::core::kModControl ? 1 : 0)
								+ (g_editMods & clipvault::core::kModShift   ? 1 : 0)
								+ (g_editMods & clipvault::core::kModAlt     ? 1 : 0)
								+ (g_editMods & clipvault::core::kModWin     ? 1 : 0);
							unsigned int bit = clipvault::core::modifierBit(index);

							if((g_editMods & bit) != 0)
								g_editMods = g_editMods & (~bit);
							else if((g_editMods & bit) == 0 && count < 2)
								g_editMods = g_editMods | bit;
							else;
						}
						else
							g_editKey = clipvault::core::keyVk(index);
						
						// 改了草稿，之前的「占用」提示就过期了
						g_hotkeyError.clear();
						InvalidateRect(hwnd, nullptr, FALSE);
						ReleaseCapture();
						return 0;
					}
				}

				if (g_currentView == View::Settings)
				{
					ReleaseCapture();
					return 0;
				}

				// 松开时执行动作，按 R4：按下只改视觉，动作放这里。
				// 松开点必须仍在按下时的目标上，否则等于放弃（与 tab、设置视图同一语义）：
				// 星标 / 垃圾桶看是否仍落在那个图标内；正文要求 hitTestRow 仍命中同一行，
				// 且没滑到该行的星标 / 垃圾桶上（否则按正文会误触发收藏或删除）
				const bool hasTarget = g_pressedIndex != kNoHover
					&& g_pressedIndex < g_rows.size();

				bool releaseOnTarget = false;
				if (hasTarget)
				{
					const POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
					if (g_pressedOnTrash)
					{
						RECT trash = trashRectFor(hwnd, g_pressedIndex);
						releaseOnTarget = PtInRect(&trash, pt) != 0;
					}
					else if (g_pressedOnStar)
					{
						RECT star = starRectFor(hwnd, g_pressedIndex);
						releaseOnTarget = PtInRect(&star, pt) != 0;
					}
					else
					{
						RECT star = starRectFor(hwnd, g_pressedIndex);
						RECT trash = trashRectFor(hwnd, g_pressedIndex);
						releaseOnTarget = hitTestRow(hwnd, pt.y) == g_pressedIndex
							&& !PtInRect(&star, pt) && !PtInRect(&trash, pt);
					}
				}

				if (releaseOnTarget)
				{
					auto* store = reinterpret_cast<clipvault::core::ClipStore*>(
						GetWindowLongPtrW(hwnd, GWLP_USERDATA));

					if (store != nullptr)
					{
						if (g_pressedOnTrash)
						{
							// 点在垃圾桶上：彻底删除，不写剪贴板
							removeRow(hwnd, *store, g_pressedIndex);
						}
						else if (g_pressedOnStar)
						{
							// 点在星标上：只切换收藏，不写剪贴板
							toggleFavorite(hwnd, *store, g_pressedIndex);
						}
						else
						{
							// 行里存着全文；text 只是截断过的预览，不能写回
							try
							{
								const std::string& original = g_rows[g_pressedIndex].content;
								if (!original.empty())
									writeClipboardText(original);
							}
							catch (const std::exception& e)
							{
								// 消息处理函数里不能让异常跑出去
								std::printf("[click] write back failed: %s\n", e.what());
							}
						}
					}
				}

				g_pressedOnStar = false;
				g_pressedOnTrash = false;
				if (g_pressedIndex != kNoHover)
				{
					g_pressedIndex = kNoHover;
					InvalidateRect(hwnd, nullptr, FALSE);
				}
				// 和上面的 SetCapture 配对。没有捕获时调用也无害
				ReleaseCapture();
				return 0;
			}

			case WM_NCHITTEST:
			{
				// 无边框窗口没有边框可以拖，所以不需要问 DefWindowProc 的默认答案。
				// 而且它对设置了 region 的窗口有可能返回 HTNOWHERE，
				// 那样整个窗口都收不到鼠标消息，表现就是"点不动"。
				POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
				ScreenToClient(hwnd, &pt);

				// 顶部一段返回 HTCAPTION，等于告诉系统"这里是标题栏"，
				// 按住拖动、光标变化全部由系统接管。这段在外观上没有痕迹。
				// 范围是 kMargin + kDragBarHeight（6+12=18），拖动栏压小后布局也跟着上移了
				if (pt.y >= 0 && pt.y < kMargin + kDragBarHeight)
				{
					return HTCAPTION;
				}
				return HTCLIENT;
			}

			case WM_NCLBUTTONDBLCLK:
				// 双击标题栏默认会最大化，浮层不需要，直接吞掉
				if (wParam == HTCAPTION)
				{
					return 0;
				}
				break;

			case WM_CLIPBOARDUPDATE:
			{
				auto* store = reinterpret_cast<clipvault::core::ClipStore*>(
    				GetWindowLongPtrW(hwnd, GWLP_USERDATA));
				if(store == nullptr)
					return 0;
				const DWORD seq = GetClipboardSequenceNumber();
				if (seq == g_lastSequence)
					return 0;
				g_lastSequence = seq;
				if (const auto text = readClipboardText())
				{
					// 入库这一步可能抛异常（数据库被占用、磁盘满、库损坏……）。
					// 消息处理函数里跑出去的话会穿过消息循环直接终止进程，
					// 整个常驻程序就这么没了，所以必须就地接住
					try
					{
						handleClipboardUpdate(*text, *store);
						// 入库后重建缓存再请求重绘。
						// InvalidateRect 第三参传 FALSE：背景自己画，
						// 让系统先擦一遍的话中间会闪一下
						rebuildRows(*store, hwnd);
						InvalidateRect(hwnd, nullptr, FALSE);
					}
					catch (const std::exception& e)
					{
						std::printf("[clipboard] update failed: %s\n", e.what());
					}
				}
				else
				{
					std::printf("[notify] no text\n");
				}
				return 0; //剪切板变化时的动作
			}
				
			default:
				break;
			}

			return DefWindowProcW(hwnd, msg, wParam, lParam);
		}
	}

	void runMainWindow(clipvault::core::ClipStore& store, const std::wstring& configPath)
	{
		g_configPath = configPath;

		// 读配置：窗口位置和热键都在这里取，后面创建窗口、注册热键都用它
		const AppConfig config = loadConfig(configPath);
		g_hotkeyMods = config.hotkeyMods;
		g_hotkeyKey = config.hotkeyKey;

		// 开机自启动的真实状态以注册表为准；值指向旧路径时顺手校正
		g_autoStart = readAutoStart();

		// 取当前进程实例句柄，注册窗口类和创建窗口都要它
		HINSTANCE instance = GetModuleHandleW(nullptr);

		// ---------- 第一步：注册窗口类 ----------
		// 这一步不创建任何窗口，只是向系统声明"我要一种叫这个名字、长这样的窗口"
		WNDCLASSEXW wc{};
		wc.cbSize = sizeof(wc);                           // EX 版必须填结构体大小
		wc.lpfnWndProc = windowProc;                      // 消息送到哪个函数
		wc.hInstance = instance;
		wc.lpszClassName = kClassName;                    // 类名，创建窗口时按它查找
		wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
		// 窗口图标：大图标给 Alt+Tab / 任务栏，小图标按系统小图标尺寸单独加载（取 .ico 里的 16px）
		wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_CLIPVAULT_ICON));
		wc.hIconSm = static_cast<HICON>(LoadImageW(instance,
			MAKEINTRESOURCEW(IDI_CLIPVAULT_ICON), IMAGE_ICON,
			GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
			LR_DEFAULTCOLOR | LR_SHARED));
		// 留空：背景由 WM_PAINT 里的 FillRect 自己画，不用系统的刷子
		wc.hbrBackground = nullptr;

		if (RegisterClassExW(&wc) == 0)
		{
			// 注册失败没有异常可捕，只能查返回值；最常见原因是类名已经被注册过
			return;
		}

		// ---------- 第二步：创建窗口 ----------
		// 有保存过的位置就用它，没有就居中
		int x = (GetSystemMetrics(SM_CXSCREEN) - kWindowWidth) / 2;
		int y = (GetSystemMetrics(SM_CYSCREEN) - kWindowHeight) / 2;
		if (config.windowX >= 0 && config.windowY >= 0)
		{
			x = config.windowX;
			y = config.windowY;

			// 显示器拔插后保存的坐标可能落在屏幕外，夹回主屏工作区
			RECT work{};
			SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
			if (x < work.left) x = work.left;
			if (y < work.top) y = work.top;
			if (x + kWindowWidth > work.right) x = work.right - kWindowWidth;
			if (y + kWindowHeight > work.bottom) y = work.bottom - kWindowHeight;
		}

		HWND hwnd = CreateWindowExW(
			WS_EX_TOPMOST,      // 扩展样式：总在最前
			kClassName,         // 按上面注册的类名创建
			L"clipvault",       // 标题（外观上看不见，任务栏和调试工具里能读到）
			WS_POPUP,           // 基础样式：不要标题栏和边框，这就是"无边框"的来源
			x, y, kWindowWidth, kWindowHeight,
			nullptr, nullptr, instance, nullptr);

		if (hwnd == nullptr)
		{
			UnregisterClassW(kClassName, instance);
			return;
		}
		SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&store));
		AddClipboardFormatListener(hwnd); //登记，剪贴板有变化则进行通知

		// 显式给窗口设图标（类图标之外再走一次 WM_SETICON）：
		// 任务栏 / Alt+Tab 直接取窗口图标，不依赖类注册时的默认值
		SendMessageW(hwnd, WM_SETICON, ICON_BIG,
			reinterpret_cast<LPARAM>(wc.hIcon));
		SendMessageW(hwnd, WM_SETICON, ICON_SMALL,
			reinterpret_cast<LPARAM>(wc.hIconSm));

		// ---------- 第三步：建字体，量行高 ----------
		// 整个进程建一次，绝不放在 WM_PAINT 里：
		// 拖动窗口时每秒几十次重绘，GDI 句柄会迅速耗尽。
		g_font = CreateFontW(
			-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
			DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
			CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
			L"Microsoft YaHei UI");
		if (g_font == nullptr)
		{
			// 字体名找不到时 CreateFontW 一般会给替代字体，真失败了就退回系统字体
			g_font = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
			g_fontOwned = false;
		}
		else
		{
			g_fontOwned = true;
		}

		// 行高不能拍脑袋：DrawTextW 多行模式的行距由字体自身的度量决定，
		// 外部改不了。所以先量出单行高度，再按"一条记录两行"算出条目高度。
		{
			HDC screen = GetDC(nullptr);
			HFONT oldFont = static_cast<HFONT>(SelectObject(screen, g_font));
			TEXTMETRICW metrics{};
			GetTextMetricsW(screen, &metrics);
			SelectObject(screen, oldFont);
			ReleaseDC(nullptr, screen);

			g_lineHeight = metrics.tmHeight + metrics.tmExternalLeading;
			g_itemHeight = g_lineHeight * 2;
		}

		// 角标的小号字体，-9 比正文的 -12 小两档。建失败就退回正文字体，
		// 角标会偏大但不至于画不出来
		g_timeFont = CreateFontW(
			-9, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
			DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
			CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
			L"Microsoft YaHei UI");
		if (g_timeFont == nullptr)
			g_timeFont = g_font;

		// 动作图标字体：Segoe MDL2 Assets（Windows 10/11 自带的图标字体），字号跟图标矩形一样；
		// 建失败就退回正文字体，至少不拿空句柄
		g_iconFont = CreateFontW(
			-kActionSize, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
			DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
			CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
			L"Segoe MDL2 Assets");
		if (g_iconFont == nullptr)
			g_iconFont = g_font;

		// 先把库里已有的记录读进来。必须在 UpdateWindow 之前：
		// UpdateWindow 会立刻发一次 WM_PAINT，缓存没准备好首帧就是空的
		rebuildRows(store, hwnd);

		// ---------- 第四步：把窗口裁成圆角矩形 ----------
		// 前四个参数是外接矩形；右边界和下边界是"排他"的，
		// 传 kWindowWidth 只能得到 kWindowWidth-1 宽，所以都要 +1 才是完整尺寸。
		// 后两个是圆角椭圆的宽高（直径），不是半径。
		HRGN region = CreateRoundRectRgn(
			0, 0, kWindowWidth + 1, kWindowHeight + 1, kCornerRadius, kCornerRadius);
		if (region != nullptr)
		{
			// 成功后这个 HRGN 归窗口系统管理，绝对不能再 DeleteObject，
			// 否则系统之后用到已释放的句柄会出错。只有失败时才自己释放。
			if (SetWindowRgn(hwnd, region, TRUE) == 0)
			{
				DeleteObject(region);
			}
		}

		// ---------- 挂托盘图标 ----------
		// 用项目自己的多尺寸 .ico，按系统小图标尺寸加载（托盘是 16px 左右，直接拿大图会被缩糊）
		HICON trayIcon = static_cast<HICON>(LoadImageW(instance,
			MAKEINTRESOURCEW(IDI_CLIPVAULT_ICON), IMAGE_ICON,
			GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON),
			LR_DEFAULTCOLOR | LR_SHARED));
		g_trayReady = addTrayIcon(hwnd, trayIcon, L"clipvault");
		if (!g_trayReady)
			std::printf("[tray] add icon failed\n");

		// ---------- 注册全局热键 ----------
		// 失败通常是这个组合键已经被别的程序占了，值得提示一句。
		// 失败也不致命：窗口这时仍然是显示状态，靠托盘也能操作
		const clipvault::core::Hotkey hotkey =
			clipvault::core::parseHotkey(g_hotkeyMods, g_hotkeyKey);
		if (!RegisterHotKey(hwnd, kHotkeyId, hotkey.mods, hotkey.key))
		{
			// 配置里的组合被占了就退回默认 Ctrl+Alt+V；默认也被占才提示用户
			const bool fallbackOk =
				(hotkey.mods != clipvault::core::kDefaultMods ||
				 hotkey.key != clipvault::core::kDefaultKey) &&
				RegisterHotKey(hwnd, kHotkeyId,
					clipvault::core::kDefaultMods, clipvault::core::kDefaultKey) != 0;

			if (fallbackOk)
			{
				std::printf("[hotkey] fallback to Ctrl+Alt+V\n");
			}
			else
			{
				// 没有别的入口让用户知道，只能弹框
				MessageBoxW(hwnd,
					L"热键注册失败，可能已被其他程序占用。\n请修改 config.ini 后重启。",
					L"ClipVault", MB_ICONWARNING | MB_OK);
			}
		}

		// ---------- 显示窗口 ----------
		// 有托盘才敢一开始就藏起来：用户按热键或者点托盘图标都能叫出来。
		// 没托盘的话藏起来就彻底失联，所以那种情况保持显示
		ShowWindow(hwnd, g_trayReady ? SW_HIDE : SW_SHOW);
		UpdateWindow(hwnd);         // 触发一次 WM_PAINT，避免首帧空白

		// 常驻定时器：窗口可见时每 30 秒重算一次相对时间。设置失败也只是没有自动刷新
		// （热键唤出 / 切换视图时仍会重建），不影响其它功能
		if (SetTimer(hwnd, kTimeRefreshTimerId, kTimeRefreshIntervalMs, nullptr) == 0)
			std::printf("[timer] SetTimer failed: %lu\n", GetLastError());

		// ---------- 第五步：消息循环 ----------
		MSG msg{};
		while (GetMessageW(&msg, nullptr, 0, 0) > 0)
		{
			TranslateMessage(&msg);     // 把按键消息翻译成字符消息
			DispatchMessageW(&msg);     // 把消息分发给对应窗口的 windowProc
		}
	}
}
