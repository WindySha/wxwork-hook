cmake_minimum_required(VERSION 3.20)
project(wxwork_hook LANGUAGES C CXX)  # C 用于编译 MinHook 源码

# 企业微信 PC 是 32 位进程 —— 必须编成 x86。
#   MSVC  : cmake -B build -A Win32
#   MinGW : cmake -B build -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(WARNING "Target must be 32-bit (WXWork.exe is x86). See comments above.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/utf-8 /EHsc /W3)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

if(MINGW)
    # 静态链接 libgcc/libstdc++/winpthread，产物不依赖 MinGW 运行库 DLL。
    add_compile_options(-O2)
    add_link_options(-static -static-libgcc -static-libstdc++)
    add_compile_definitions(_WIN32_WINNT=0x0601 WINVER=0x0601)
endif()

include(FetchContent)

# 加速/规避三方库的额外构建
set(JSON_BuildTests OFF CACHE INTERNAL "")
set(HTTPLIB_COMPILE OFF CACHE INTERNAL "")
# 关键：交叉编译时禁止 httplib 探测并链接【主机】上的 brotli/zlib/openssl，
# 否则会把 macOS 的 .a 混进 Windows 链接导致 "file format not recognized"。
set(HTTPLIB_USE_BROTLI_IF_AVAILABLE  OFF CACHE INTERNAL "")
set(HTTPLIB_USE_ZLIB_IF_AVAILABLE    OFF CACHE INTERNAL "")
set(HTTPLIB_USE_OPENSSL_IF_AVAILABLE OFF CACHE INTERNAL "")

FetchContent_Declare(httplib
    GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git
    GIT_TAG v0.18.1)
FetchContent_Declare(json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3)
FetchContent_Declare(minhook
    GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git
    GIT_TAG v1.3.3)
FetchContent_MakeAvailable(httplib json minhook)

# ---- 注入器（inject_tool.exe）------------------------------------------
add_executable(inject_tool
    injector/main.cpp
    injector/injector.cpp)
target_link_libraries(inject_tool PRIVATE advapi32)
# 入口是 wmain(宽字符)：MinGW 需 -municode（编译+链接都要）。
if(MINGW)
    target_compile_options(inject_tool PRIVATE -municode)
    target_link_options(inject_tool PRIVATE -municode)
endif()

# MinHook v1.3.3 无可用的根 CMakeLists，直接内联其 C 源码（hde32/hde64 各自带架构守卫，
# 两个都加也安全——非本架构的那个会编译成空）。
set(MINHOOK_SOURCES
    ${minhook_SOURCE_DIR}/src/buffer.c
    ${minhook_SOURCE_DIR}/src/hook.c
    ${minhook_SOURCE_DIR}/src/trampoline.c
    ${minhook_SOURCE_DIR}/src/hde/hde32.c
    ${minhook_SOURCE_DIR}/src/hde/hde64.c)

# ---- 核心 DLL（wxwork_hook.dll）----------------------------------------
add_library(wxwork_hook SHARED
    core/dllmain.cpp
    core/config.cpp
    core/hook_engine.cpp
    core/http_server.cpp
    core/msg_push.cpp
    core/api/dispatch.cpp
    core/wechat/pattern_scan.cpp
    core/wechat/offsets.cpp
    core/wechat/wx_api.cpp
    core/wechat/wx_hooks.cpp
    ${MINHOOK_SOURCES})
target_include_directories(wxwork_hook PRIVATE core ${minhook_SOURCE_DIR}/include)
target_link_libraries(wxwork_hook PRIVATE
    httplib::httplib
    nlohmann_json::nlohmann_json
    ws2_32
    psapi)
# 注入靠 DllMain，不需要导出任何符号：去掉 MinGW 的自动全导出并 strip，大幅缩小体积、不泄露内部符号。
if(MINGW)
    target_link_options(wxwork_hook PRIVATE -Wl,--exclude-all-symbols -s)
endif()

# 产物固定为 wxwork_hook.dll（MinGW 默认会加 lib 前缀）
set_target_properties(wxwork_hook PROPERTIES PREFIX "" OUTPUT_NAME "wxwork_hook")
