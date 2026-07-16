cmake_minimum_required(VERSION 3.20)

# ---------------------------------------------------------------------------
# CreativeWaves - MinGW-w64 / CMake / Ninja build (no Visual Studio required).
#
# Mirrors the "Release|x64" configuration of CreativeWaves.vcxproj:
#   * ConfigurationType = DynamicLibrary  -> produces CreativeWaves.dll
#   * C++20 / C17, Unicode, exceptions enabled
#   * Links the MSVC-built static libs in ./lib (lua5.1, libcurl, zlib) by
#     way of the MinGW shims in ./mingw (see msvc_compat.c, chkstk.S).
#
# Build with:  pwsh tools/build.ps1     (recommended, wires up the toolchain)
# ---------------------------------------------------------------------------

project(CreativeWaves LANGUAGES CXX C ASM)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 17)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# ImGui assets etc. live one level up in ../fonts.
set(FONTS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../fonts")

# --- Sources (mirrors the ClCompile list of the .vcxproj) ------------------
set(SOURCES
    # bundled fonts (binary_to_compressed_c output, file-scope `static const`)
    "${FONTS_DIR}/JBMono.cpp"
    "${FONTS_DIR}/Logotypes.cpp"
    "${FONTS_DIR}/PlayRegular.cpp"

    # csys console
    ext/csys/csys.cpp
    ext/imgui_console/imgui_console.cpp

    # Dear ImGui + Win32/DX11 backend
    ext/imgui_win32_dx11/imgui.cpp
    ext/imgui_win32_dx11/imgui_demo.cpp
    ext/imgui_win32_dx11/imgui_draw.cpp
    ext/imgui_win32_dx11/imgui_tables.cpp
    ext/imgui_win32_dx11/imgui_widgets.cpp
    ext/imgui_win32_dx11/imgui_impl_dx11.cpp
    ext/imgui_win32_dx11/imgui_impl_win32.cpp

    # MinHook
    ext/minhook/buffer.c
    ext/minhook/hook.c
    ext/minhook/trampoline.c
    ext/minhook/hde/hde32.c
    ext/minhook/hde/hde64.c

    # application
    src/core/xocore.cpp
    src/libcurl-xxl.cpp
    src/main.cpp
    src/netkot/assets/invisible_mdf.cpp
    src/netkot/assets/invisible_texture_tfh.cpp
    src/netkot/assets/invisible_texture_tfd.cpp
    src/netkot/assets/invis_tfh.cpp
    src/netkot/assets/logo_tfd.cpp
    src/netkot/assets/logo_tfh.cpp
    src/netkot/curlik.cpp
    src/netkot/entity.cpp
    src/netkot/gameloopwork.cpp
    src/netkot/memoryController.cpp
    src/netkot/micro.cpp
    src/netkot/ncmd.cpp
    src/netkot/networksysController.cpp
    src/netkot/stickers.cpp
    src/netkot/unlimitEditor.cpp
    src/util/console.cpp
    src/util/Drawing.cpp
    src/util/font/Logotypes.cpp
    src/util/font/SCPro.cpp
    src/util/gui/ImGuizmo.cpp
    src/util/gui/WorldEditor.cpp
    src/util/memory.cpp
    src/util/wavesdiag.cpp
    src/util/OverlayManager.cpp
    src/util/localGameReplay.cpp

    # MinGW <-> MSVC compatibility shims (replaces legacy_stdio_definitions.lib
    # and the MSVC /GS + __chkstk helpers the static .libs reference)
    mingw/msvc_compat.c
    mingw/chkstk.S
)

add_library(CreativeWaves SHARED ${SOURCES})

# Output exactly "CreativeWaves.dll" (no "lib" prefix that MinGW adds by default).
set_target_properties(CreativeWaves PROPERTIES
    PREFIX ""
    OUTPUT_NAME "CreativeWaves"
    SUFFIX ".dll"
)

# --- Preprocessor defines (from Release|x64 ItemDefinitionGroup) -----------
target_compile_definitions(CreativeWaves PRIVATE
    NDEBUG
    CSYS_COMPILED_LIB
    _WINDLL
    _CONSOLE
    _CRT_SECURE_NO_WARNINGS
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
)

# --- Compile options -------------------------------------------------------
target_compile_options(CreativeWaves PRIVATE
    $<$<COMPILE_LANGUAGE:CXX>:-O2>
    $<$<COMPILE_LANGUAGE:C>:-O2>
    # Quiet the noise from MSVC-flavoured third-party code; these are not errors.
    -Wno-unknown-pragmas        # #pragma comment(lib, ...), #pragma warning(...)
    -Wno-attributes
    -Wno-unused-variable
    -Wno-unused-but-set-variable
    -Wno-deprecated-declarations
    # MSVC is far more permissive about narrowing / implicit conversions; keep
    # GCC from turning legitimate MSVC-isms into hard errors.
    -fms-extensions
    -fpermissive
)

# All third-party headers are pulled in via relative paths, matching the
# vcxproj (which had an empty AdditionalIncludeDirectories for Release|x64).
target_include_directories(CreativeWaves PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

# --- Link: MSVC-built static libraries -------------------------------------
set(LIBDIR "${CMAKE_CURRENT_SOURCE_DIR}/lib")
target_link_libraries(CreativeWaves PRIVATE
    "${LIBDIR}/lua5.1.lib"
    "${LIBDIR}/libcurl.lib"
    "${LIBDIR}/zlib.lib"
)

# --- Link: Windows system libraries (the #pragma comment(lib,...) set, plus
# the curl/ws dependencies that were in AdditionalDependencies) -------------
target_link_libraries(CreativeWaves PRIVATE
    d3d11 d3dcompiler dxgi
    comdlg32   # GetOpenFileNameA/GetSaveFileNameA (WorldEditor save/load)
    dwmapi gdi32 user32 kernel32 shell32 imm32
    ole32 oleaut32 uuid
    version
    ws2_32 crypt32 wldap32 normaliz iphlpapi secur32
    winmm
)

# --- Link: produce a self-contained DLL (no libgcc/libstdc++ runtime dep) --
target_link_options(CreativeWaves PRIVATE
    -static
    -static-libgcc
    -static-libstdc++
    # The MSVC .libs and the shims cross-reference each other; resolve cycles.
    -Wl,--allow-multiple-definition
)

# --- Resources (VERSIONINFO) ----------------------------------------------
# Use the windres-friendly .rc (no winres.h / MFC dependency).
enable_language(RC)
set(CMAKE_RC_COMPILE_OBJECT
    "<CMAKE_RC_COMPILER> <DEFINES> <INCLUDES> <FLAGS> -O coff -i <SOURCE> -o <OBJECT>")
target_sources(CreativeWaves PRIVATE CreativeWaves.mingw.rc)
