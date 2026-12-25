# Windows 宿主链接共享猫咪与毛线球内核，内嵌原画和音效，使用系统通用控件展示双语作者页。
cmake_minimum_required(VERSION 3.24)
project(CatCursor VERSION 0.1.0 LANGUAGES C)

if(NOT WIN32)
    message(FATAL_ERROR "Windows 请使用 Visual Studio 构建，macOS 请直接打开 CatCursor.xcodeproj。")
endif()

enable_language(RC)
add_executable(CatCursor WIN32
    Shared/CatCore.h
    Shared/Motion.c
    Shared/Drawing.h
    Shared/Drawing.c
    Shared/CatArt.c
    Shared/Sound.c
    Shared/Yarn.h
    Shared/Yarn.c
    Windows/Desktop.h
    Windows/CatCursor.c
    Windows/Surface.c
    Windows/CursorGuard.c
    Windows/Volume.c
    Windows/Tray.h
    Windows/Tray.c
    Windows/CatCursor.rc
)
set_target_properties(CatCursor PROPERTIES
    C_STANDARD 17
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
)
target_include_directories(CatCursor PRIVATE Windows Assets)
file(GLOB CAT_SOUNDS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Sounds/*.wav")
set_property(SOURCE Windows/CatCursor.rc APPEND PROPERTY OBJECT_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Cats.catpack"
    ${CAT_SOUNDS}
    "${CMAKE_CURRENT_SOURCE_DIR}/Windows/CatCursor.ico"
)
target_compile_definitions(CatCursor PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX OEMRESOURCE
    "$<$<COMPILE_LANGUAGE:C>:CAT_DESKTOP_VERSION=L\"${PROJECT_VERSION}\">"
    WINVER=0x0A00 _WIN32_WINNT=0x0A00
)
target_link_libraries(CatCursor PRIVATE user32 gdi32 advapi32 shell32 shcore winmm ole32 uuid wtsapi32 comctl32)
if(MSVC)
    # 原生任务对话框及可点击的作者链接需要启用通用控件第六版。
    target_link_options(CatCursor PRIVATE "/MANIFESTDEPENDENCY:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'")
    target_compile_options(CatCursor PRIVATE "$<$<COMPILE_LANGUAGE:C>:/utf-8>" "$<$<COMPILE_LANGUAGE:C>:/W4>")
endif()
