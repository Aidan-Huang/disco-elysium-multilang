cmake_minimum_required(VERSION 3.20)
project(DiscoMultiLangWin LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Static CRT so version.dll has zero VC++ Redistributable dependency on Windows & Proton
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)

# 1. MinHook (v1.3.3) - populate sources and build static lib directly with matching CRT
FetchContent_Declare(
    minhook
    GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git
    GIT_TAG        v1.3.3
    GIT_SHALLOW    TRUE
)
FetchContent_GetProperties(minhook)
if(NOT minhook_POPULATED)
    FetchContent_Populate(minhook)
endif()

add_library(minhook_lib STATIC
    ${minhook_SOURCE_DIR}/src/buffer.c
    ${minhook_SOURCE_DIR}/src/hook.c
    ${minhook_SOURCE_DIR}/src/trampoline.c
    ${minhook_SOURCE_DIR}/src/hde/hde64.c
)
target_include_directories(minhook_lib PUBLIC ${minhook_SOURCE_DIR}/include)
target_compile_definitions(minhook_lib PRIVATE WIN32_LEAN_AND_MEAN)

# 2. Dear ImGui (v1.91.5)
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.91.5
    GIT_SHALLOW    TRUE
)
FetchContent_GetProperties(imgui)
if(NOT imgui_POPULATED)
    FetchContent_Populate(imgui)
endif()

# 3. nlohmann/json (v3.11.3)
set(JSON_BuildTests OFF CACHE INTERNAL "")
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG        v3.11.3
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(nlohmann_json)

add_library(imgui_dx11 STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp
)
target_include_directories(imgui_dx11 PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
target_compile_definitions(imgui_dx11 PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)

add_library(version SHARED
    src/version_proxy.cpp
    src/disco_bridge.cpp
    src/hotkey_config.cpp
    src/gamepad_input.cpp
    src/dx11_overlay.cpp
    src/dllmain.cpp
    version.def
)

set_target_properties(version PROPERTIES
    OUTPUT_NAME "version"
    PREFIX ""
)

target_include_directories(version PRIVATE
    src
    ${minhook_SOURCE_DIR}/include
)
target_compile_definitions(version PRIVATE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    UNICODE
    _UNICODE
)

if(MSVC)
    target_compile_options(version PRIVATE /utf-8 /W3 /O2)
    target_compile_options(imgui_dx11 PRIVATE /utf-8 /O2)
else()
    target_compile_options(version PRIVATE -O2 -Wall -Wextra)
endif()

target_link_libraries(version PRIVATE
    minhook_lib
    imgui_dx11
    nlohmann_json::nlohmann_json
    d3d11
    dxgi
    shell32
    ole32
    user32
    gdi32
)
