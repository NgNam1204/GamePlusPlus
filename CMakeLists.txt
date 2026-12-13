cmake_minimum_required(VERSION 3.20)
project(GamePlusPlus VERSION 4.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# P2.1: Liên kết động với UCRT có sẵn trên Windows 10/11 khi build bằng MSVC / Clang-CL (/MD)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

find_package(Python3 COMPONENTS Interpreter REQUIRED)

set(GPP_UI_HTML "${CMAKE_CURRENT_SOURCE_DIR}/ui/settings.html")
set(GPP_UI_PACKER "${CMAKE_CURRENT_SOURCE_DIR}/scripts/pack_ui_resource.py")
set(GPP_UI_MSZIP "${CMAKE_BINARY_DIR}/settings_ui.mszip")

add_custom_command(
    OUTPUT "${GPP_UI_MSZIP}"
    COMMAND "${Python3_EXECUTABLE}" "${GPP_UI_PACKER}" "${GPP_UI_HTML}" "${GPP_UI_MSZIP}"
    DEPENDS "${GPP_UI_HTML}" "${GPP_UI_PACKER}"
    COMMENT "Minifying & compressing Settings UI into MSZIP RCDATA..."
    VERBATIM
)
add_custom_target(PackSettingsUi DEPENDS "${GPP_UI_MSZIP}")

# Đảm bảo trình biên dịch Resource (rc.exe / llvm-rc / windres.exe) tìm thấy settings_ui.mszip
set_source_files_properties(cpp/app_icon.rc PROPERTIES OBJECT_DEPENDS "${GPP_UI_MSZIP}")

add_executable(GamePlusPlus WIN32
    cpp/main.cpp
    cpp/app_icon.rc
)
add_dependencies(GamePlusPlus PackSettingsUi)

set_target_properties(GamePlusPlus PROPERTIES
    OUTPUT_NAME "Game++"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out"
)

target_include_directories(GamePlusPlus PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/cpp"
    "${CMAKE_BINARY_DIR}"
)

target_compile_definitions(GamePlusPlus PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _WIN32_WINNT=0x0A00
    NTDDI_VERSION=0x0A000000
)

# P0.4 + P2.1: Binary Hardening + Size/LTO Optimization (/GR-, /GL, /LTCG, /OPT:REF, /OPT:ICF, --gc-sections)
if(MSVC)
    target_compile_options(GamePlusPlus PRIVATE
        /utf-8
        /W3
        /EHsc
        /GR-
        /GS
        /Gy
        /Gw
        /guard:cf
        $<$<CONFIG:Release>:/O2>
        $<$<AND:$<CONFIG:Release>,$<CXX_COMPILER_ID:MSVC>>:/GL>
    )
    target_link_options(GamePlusPlus PRIVATE
        /NXCOMPAT
        /DYNAMICBASE
        /HIGHENTROPYVA
        /GUARD:CF
        $<$<CONFIG:Release>:/OPT:REF /OPT:ICF>
        $<$<AND:$<CONFIG:Release>,$<CXX_COMPILER_ID:MSVC>>:/LTCG>
    )
elseif(MINGW)
    set(CMAKE_CXX_FLAGS_RELEASE "-DNDEBUG")
    target_compile_options(GamePlusPlus PRIVATE
        -Wall
        -Wextra
        -Wno-unused-parameter
        -Wno-unknown-pragmas
        -Wno-cast-function-type
        -municode
        -fno-rtti
        -fno-exceptions
        -fno-unwind-tables
        -fno-asynchronous-unwind-tables
        -ffunction-sections
        -fdata-sections
        -fstack-protector-strong
        $<$<CONFIG:Release>:-O2>
    )
    target_link_options(GamePlusPlus PRIVATE
        -mwindows
        -municode
        -static
        -static-libgcc
        -static-libstdc++
        -Wl,--gc-sections
        -Wl,--nxcompat
        -Wl,--dynamicbase
        -Wl,--high-entropy-va
        $<$<CONFIG:Release>:-s>
    )
endif()

target_link_libraries(GamePlusPlus PRIVATE
    gdi32
    gdiplus
    user32
    shell32
    ole32
    oleaut32
    uuid
    dwmapi
    shlwapi
    pdh
    winhttp
    advapi32
    comdlg32
    version
    psapi
    bcrypt
    cabinet
)
