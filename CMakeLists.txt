cmake_minimum_required(VERSION 3.28)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
project(clipvault VERSION 0.1.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 静态链接 CRT（/MT）：Release 版不依赖 VC++ 运行库，zip 解压即用。
# Debug 用 /MTd 便于调试，所以按配置切换；必须在创建任何 target 之前设置。
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# SQLite 单独成一个库，core 和测试都要链接它
add_library(third_party_sqlite3 STATIC external/sqlite3/sqlite3.c)
target_include_directories(third_party_sqlite3 PUBLIC external/sqlite3)

# 核心逻辑库
add_library(clipvault_core STATIC
	src/core/textNormalize.cpp
	src/core/textPreview.cpp
	src/core/timeFormat.cpp
	src/core/toUtf8.cpp
	src/core/hotkey.cpp
	src/core/clipStore.cpp)
target_include_directories(clipvault_core PUBLIC include)
target_link_libraries(clipvault_core PUBLIC third_party_sqlite3)
if (MSVC)
	target_compile_options(clipvault_core PRIVATE /Zc:__cplusplus /permissive- /W4 /utf-8)
endif()

# 主程序
add_executable(clipvault
	src/main.cpp
	src/platform/win32/mainWindow.cpp
	src/platform/win32/config.cpp
	src/platform/win32/clipboardReader.cpp
	src/platform/win32/clipboardWriter.cpp
	src/platform/win32/trayIcon.cpp
	res/clipvault.rc)
# 资源头文件（resource.h）和 .rc 在 res/ 下，找到 IDI_CLIPVAULT_ICON 的 ID
target_include_directories(clipvault PRIVATE res)
# shell32 提供 Shell_NotifyIconW（托盘图标）；advapi32 提供令牌/完整性级别查询
target_link_libraries(clipvault PRIVATE clipvault_core shell32 advapi32 msimg32)
if (WIN32)
	# NOMINMAX 关掉 windows.h 里的 min / max 宏。
	# 不关的话 std::min(a, b) 会被宏改写成 std::((a) < (b) ? (a) : (b))，编译直接报错。
	target_compile_definitions(clipvault PRIVATE UNICODE _UNICODE NOMINMAX)

	# GUI 子系统：启动时系统不再分配控制台窗口，连闪一下都不会有。
	# ENTRY 指回 mainCRTStartup，这样入口仍然写 main()，不用改成 WinMain。
	target_link_options(clipvault PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
endif()
if (MSVC)
	target_compile_options(clipvault PRIVATE /Zc:__cplusplus /permissive- /W4 /utf-8)
endif()

# 测试
add_executable(clipvault_tests
	external/catch2/catch_amalgamated.cpp
	tests/test_textNormalize.cpp
	tests/test_textPreview.cpp
	tests/test_timeFormat.cpp
	tests/test_clipStore.cpp
	tests/test_toUtf8.cpp
	tests/test_hotkey.cpp
	tests/test_favorites.cpp)
target_include_directories(clipvault_tests PRIVATE external/catch2)
target_link_libraries(clipvault_tests PRIVATE clipvault_core)
if (MSVC)
	target_compile_options(clipvault_tests PRIVATE /Zc:__cplusplus /permissive- /W4 /utf-8)
endif()
