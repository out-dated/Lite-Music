# CMake toolchain: build the Windows files from macOS or Linux with zig.
#
#   cmake -S . -B build-win -G "Unix Makefiles" \
#     -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw-zig.cmake \
#     -DCURL_INCLUDE_DIR=<dir> -DCURL_LIBRARY=<libcurl.dll.a> \
#     -DLITEMUSIC_MPV_INCLUDE_DIR=<dir> \
#     -DLITEMUSIC_MPV_LIBRARY=<libmpv.dll.a> \
#     -DLITEMUSIC_MPV_DLL=<libmpv-2.dll> \
#     -DLITEMUSIC_BUILD_TESTS=OFF
#
# The CI build uses MSYS2 MinGW-w64 on Windows instead (scripts/build-windows.sh).
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(LM_ZIG_CROSS ON)

if(NOT DEFINED ZIG)
    set(ZIG "zig")
endif()
get_filename_component(_lm_zigcc
    "${CMAKE_CURRENT_LIST_DIR}/../scripts/zigcc-win.sh" ABSOLUTE)
set(CMAKE_C_COMPILER "${_lm_zigcc}")
get_filename_component(_lm_dir "${CMAKE_CURRENT_LIST_DIR}/../scripts" ABSOLUTE)
set(CMAKE_AR "${_lm_dir}/zigar-win.sh")
set(CMAKE_RANLIB "${_lm_dir}/zigranlib-win.sh")
set(CMAKE_CXX_COMPILER "${_lm_zigcc}")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
