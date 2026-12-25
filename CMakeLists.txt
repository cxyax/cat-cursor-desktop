# Windows 宿主链接共享猫咪与毛线球内核，内嵌原画和音效。macOS 使用原生 Xcode 工程。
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
    WINVER=0x0A00 _WIN32_WINNT=0x0A00
)
target_link_libraries(CatCursor PRIVATE user32 gdi32 advapi32 shell32 shcore winmm ole32 uuid wtsapi32)
if(MSVC)
    target_compile_options(CatCursor PRIVATE "$<$<COMPILE_LANGUAGE:C>:/utf-8>" "$<$<COMPILE_LANGUAGE:C>:/W4>")
endif()
