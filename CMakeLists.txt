cmake_minimum_required(VERSION 3.16)

# The app targets macOS 10.15 (Catalina) and newer.
if(APPLE AND NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS version")
endif()

project(LiteMusic VERSION 0.6.0 LANGUAGES C)

if(APPLE)
    enable_language(OBJC)
endif()

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(LITEMUSIC_BUILD_TESTS "Build Lite-Music tests" ON)
option(LITEMUSIC_ENABLE_MPV "Build the libmpv playback backend" ON)

find_package(Threads REQUIRED)

# ---------------------------------------------------------------------------
# Warnings: applied to Lite-Music sources only, not to vendored code.
# ---------------------------------------------------------------------------
set(LITEMUSIC_WARNINGS -Wall -Wextra -Wpedantic)

# ---------------------------------------------------------------------------
# Vendored yyjson (single file JSON library, public domain / MIT).
# ---------------------------------------------------------------------------
add_library(yyjson STATIC third_party/yyjson/yyjson.c)
target_include_directories(yyjson PUBLIC third_party/yyjson)

# ---------------------------------------------------------------------------
# litemusic_core: data structs only. No networking, no audio, no UI.
# ---------------------------------------------------------------------------
add_library(litemusic_core STATIC
    src/core/status.c
    src/core/util.c
    src/core/track.c
    src/core/queue.c
    src/core/player_state.c
    src/core/innertube_config.c
    src/core/dsp.c
    src/core/os_paths.c
)
target_include_directories(litemusic_core PUBLIC include)
target_link_libraries(litemusic_core PUBLIC Threads::Threads m)
target_compile_options(litemusic_core PRIVATE ${LITEMUSIC_WARNINGS})

# ---------------------------------------------------------------------------
# litemusic_net: libcurl HTTP session + yyjson helpers. Phase 2 adds the
# InnerTube endpoint builders on top of this.
# ---------------------------------------------------------------------------
find_package(CURL REQUIRED)

# ---------------------------------------------------------------------------
# GLFW via FetchContent (built from source, no system dependency)
# ---------------------------------------------------------------------------
include(FetchContent)
FetchContent_Declare(
    glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG        3.4
    GIT_SHALLOW    TRUE
)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glfw)

# ---------------------------------------------------------------------------
# litemusic_net: libcurl HTTP session + yyjson helpers. Phase 2 adds the

add_library(litemusic_net STATIC
    src/net/http.c
    src/net/json.c
    src/net/innertube.c
    src/net/stream_resolver.c
    src/net/ytdlp.c
    src/net/search_suggest.c
    src/net/lyrics.c
    src/net/discord_rpc.c
)
target_include_directories(litemusic_net PUBLIC include)
target_link_libraries(litemusic_net PUBLIC litemusic_core yyjson CURL::libcurl)
target_compile_options(litemusic_net PRIVATE ${LITEMUSIC_WARNINGS})

# ---------------------------------------------------------------------------
# litemusic_player: queue playback controller. It only knows the resolver and
# engine interfaces; the concrete implementations come in below.
# ---------------------------------------------------------------------------
add_library(litemusic_player STATIC
    src/core/player.c
)
target_include_directories(litemusic_player PUBLIC include)
target_link_libraries(litemusic_player PUBLIC litemusic_net Threads::Threads)
target_compile_options(litemusic_player PRIVATE ${LITEMUSIC_WARNINGS})

# ---------------------------------------------------------------------------
# litemusic_audio: engine dispatch plus the optional libmpv backend. Without
# libmpv the factory returns LM_ERR_UNSUPPORTED and the rest still builds.
# ---------------------------------------------------------------------------
# libmpv can come from pkg-config (MacPorts, Homebrew) or from explicit
# LITEMUSIC_MPV_INCLUDE_DIR + LITEMUSIC_MPV_LIBRARY paths, for example a
# libmpv dylib that is bundled inside another macOS application.
set(LITEMUSIC_MPV_INCLUDE_DIR "" CACHE PATH
    "Directory that contains mpv/client.h")
set(LITEMUSIC_MPV_LIBRARY "" CACHE FILEPATH
    "Full path to libmpv.dylib / libmpv.so")

# Default to the small audio-only libmpv that ships with the project.
if(NOT LITEMUSIC_MPV_LIBRARY AND
   EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mpv/lib/libmpv.2.dylib")
    set(LITEMUSIC_MPV_LIBRARY
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mpv/lib/libmpv.2.dylib")
endif()
if(NOT LITEMUSIC_MPV_INCLUDE_DIR AND
   EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mpv/include/mpv/client.h")
    set(LITEMUSIC_MPV_INCLUDE_DIR
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/mpv/include")
endif()
# Windows: the DLL that must sit next to litemusic-server.exe.
set(LITEMUSIC_MPV_DLL "" CACHE FILEPATH
    "Full path to libmpv-2.dll (Windows)")

find_package(PkgConfig QUIET)
if(WIN32 AND LITEMUSIC_ENABLE_MPV AND LITEMUSIC_MPV_LIBRARY AND LITEMUSIC_MPV_INCLUDE_DIR)
    add_library(mpv_external SHARED IMPORTED)
    if(NOT LITEMUSIC_MPV_DLL)
        get_filename_component(_mpv_dir "${LITEMUSIC_MPV_LIBRARY}" DIRECTORY)
        set(LITEMUSIC_MPV_DLL "${_mpv_dir}/libmpv-2.dll")
    endif()
    set_target_properties(mpv_external PROPERTIES
        IMPORTED_LOCATION "${LITEMUSIC_MPV_DLL}"
        IMPORTED_IMPLIB "${LITEMUSIC_MPV_LIBRARY}"
        INTERFACE_INCLUDE_DIRECTORIES "${LITEMUSIC_MPV_INCLUDE_DIR}")
    set(MPV_TARGET mpv_external)
    set(MPV_VERSION "external ${LITEMUSIC_MPV_LIBRARY}")
elseif(LITEMUSIC_ENABLE_MPV AND LITEMUSIC_MPV_LIBRARY AND LITEMUSIC_MPV_INCLUDE_DIR)
    add_library(mpv_external SHARED IMPORTED)
    set_target_properties(mpv_external PROPERTIES
        IMPORTED_LOCATION "${LITEMUSIC_MPV_LIBRARY}"
        INTERFACE_INCLUDE_DIRECTORIES "${LITEMUSIC_MPV_INCLUDE_DIR}")
    get_filename_component(MPV_LIB_DIR "${LITEMUSIC_MPV_LIBRARY}" DIRECTORY)
    # The library and its helper frameworks use @rpath, so add both folders.
    target_link_options(mpv_external INTERFACE
        "-Wl,-rpath,${MPV_LIB_DIR}"
        "-Wl,-rpath,${MPV_LIB_DIR}/../Frameworks")
    set(MPV_TARGET mpv_external)
    set(MPV_VERSION "external ${LITEMUSIC_MPV_LIBRARY}")
elseif(LITEMUSIC_ENABLE_MPV AND PkgConfig_FOUND)
    pkg_check_modules(MPV IMPORTED_TARGET mpv)
    if(MPV_FOUND)
        set(MPV_TARGET PkgConfig::MPV)
    endif()
endif()

add_library(litemusic_audio STATIC
    src/audio/player_engine.c
    src/audio/mpv_engine.c
)
if(APPLE)
    target_sources(litemusic_audio PRIVATE src/audio/mpv_swift_stub.m)
    target_link_libraries(litemusic_audio PUBLIC "-framework Foundation")
    target_link_options(litemusic_audio INTERFACE
        "-Wl,-u,_OBJC_CLASS_$__TtC5swift11Application"
        "-Wl,-u,_OBJC_CLASS_$__TtC5swift6AppHub")
endif()
target_include_directories(litemusic_audio PUBLIC include)
target_link_libraries(litemusic_audio PUBLIC litemusic_core Threads::Threads)
target_compile_options(litemusic_audio PRIVATE ${LITEMUSIC_WARNINGS})
if(MPV_TARGET)
    target_compile_definitions(litemusic_audio PRIVATE LITEMUSIC_HAVE_MPV=1)
    target_link_libraries(litemusic_audio PUBLIC ${MPV_TARGET})
    message(STATUS "Lite-Music: libmpv backend enabled (${MPV_VERSION})")
else()
    target_compile_definitions(litemusic_audio PRIVATE LITEMUSIC_HAVE_MPV=0)
    message(STATUS "Lite-Music: libmpv not found, playback backend disabled")
endif()

# ---------------------------------------------------------------------------
# litemusic-cli: headless search / browse / queue / stream tool.
# ---------------------------------------------------------------------------
add_executable(litemusic-cli src/cli/main.c)
target_link_libraries(litemusic-cli PRIVATE litemusic_net)
target_compile_options(litemusic-cli PRIVATE ${LITEMUSIC_WARNINGS})

# ---------------------------------------------------------------------------
# litemusic-server: local JSON server on 127.0.0.1:52023. Search, metadata,
# stream resolving and playback live here; the GUI only asks and streams.
# litemusic-daemon stays as an alias for older launchers.
# ---------------------------------------------------------------------------
add_executable(litemusic-server src/desktop/daemon.c)
target_link_libraries(litemusic-server PRIVATE litemusic_audio litemusic_player)
target_compile_options(litemusic-server PRIVATE ${LITEMUSIC_WARNINGS})

add_executable(litemusic-daemon src/desktop/daemon.c)
target_link_libraries(litemusic-daemon PRIVATE litemusic_audio litemusic_player)
target_compile_options(litemusic-daemon PRIVATE ${LITEMUSIC_WARNINGS})

if(WIN32)
    target_link_libraries(litemusic_net PUBLIC ws2_32)
    target_link_libraries(litemusic-server PRIVATE ws2_32)
    target_link_libraries(litemusic-daemon PRIVATE ws2_32)
endif()

# ---------------------------------------------------------------------------
# litemusic-ui: ncurses terminal player. Built when curses is available; it
# needs the mpv backend to make sound and reports that at run time otherwise.
# ---------------------------------------------------------------------------
find_package(Curses QUIET)
if(CURSES_FOUND)
    add_executable(litemusic-ui src/ui/main.c)
    target_link_libraries(litemusic-ui PRIVATE litemusic_audio litemusic_player
                          ${CURSES_LIBRARIES})
    target_include_directories(litemusic-ui PRIVATE ${CURSES_INCLUDE_DIRS})
    target_compile_options(litemusic-ui PRIVATE ${LITEMUSIC_WARNINGS})
    message(STATUS "Lite-Music: ncurses UI enabled")
    if(APPLE)
        # Build "Lite Music.app" (icon, launcher, bundled libmpv):
        #   cmake --build build --target litemusic-app
        add_custom_target(litemusic-app
            COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/packaging/make-app.sh
                    ${CMAKE_BINARY_DIR}
            DEPENDS litemusic-ui
            COMMENT "Building Lite Music.app")
    endif()
else()
    message(STATUS "Lite-Music: ncurses not found, UI disabled")
endif()

if(LITEMUSIC_BUILD_TESTS AND NOT WIN32)
    enable_testing()
    add_subdirectory(tests)
endif()

# ---------------------------------------------------------------------------
# litemusic-c: the native C GUI (GLFW + OpenGL 3.2) for Windows.
# macOS builds this target with scripts/build-c-gui.sh.
# ---------------------------------------------------------------------------
if(WIN32)
    set(THIRDPARTY "${CMAKE_CURRENT_SOURCE_DIR}/third_party")
    set(CGUI_SOURCES
        src/cgui/main.c
        src/cgui/app.h
        src/cgui/background.c
        src/cgui/font.c
        src/cgui/gfx.c
        src/cgui/icons.c
        src/cgui/ipc.c
        src/cgui/model.c
        src/cgui/plugins.c
        src/cgui/theme.c
        src/cgui/thumbs.c
        src/cgui/ui.c
        src/cgui/util.c
        src/cgui/view_common.c
        src/cgui/view_home.c
        src/cgui/view_library.c
        src/cgui/view_palette.c
        src/cgui/view_player.c
        src/cgui/view_plugin_panel.c
        src/cgui/view_queue.c
        src/cgui/view_search.c
        src/cgui/view_settings.c
        src/cgui/view_shell.c
        src/cgui/platform_win.c
        src/cgui/img.c
        src/core/os_paths.c
        ${THIRDPARTY}/yyjson/yyjson.c
    )
    add_executable(litemusic-c WIN32 ${CGUI_SOURCES})
    target_include_directories(litemusic-c PRIVATE
        include
        ${THIRDPARTY}
        ${THIRDPARTY}/yyjson
        ${THIRDPARTY}/stb
        src/cgui
    )
    target_compile_definitions(litemusic-c PRIVATE
        _WIN32_WINNT=0x0601 WINVER=0x0601
        UNICODE _UNICODE
        GLFW_INCLUDE_NONE
    )
    target_link_libraries(litemusic-c PRIVATE
        glfw
        CURL::libcurl
        opengl32 gdi32 user32 shell32 ole32 uuid comdlg32 dwmapi winmm ws2_32
        ${CMAKE_THREAD_LIBS_INIT}
    )
    if(MPV_TARGET)
        target_link_libraries(litemusic-c PRIVATE ${MPV_TARGET})
    endif()
    # The window uses the Windows GUI subsystem, so main() is still main().
    target_link_options(litemusic-c PRIVATE -static
        -Wl,--subsystem,windows)
    target_link_options(litemusic-server PRIVATE -static)
    if(NOT LM_ZIG_CROSS)
        # Icon and version info in the .exe (windres on MSYS2).
        enable_language(RC)
        target_sources(litemusic-c PRIVATE packaging/win/litemusic.rc)
        set_source_files_properties(packaging/win/litemusic.rc PROPERTIES
            COMPILE_FLAGS "-I${CMAKE_CURRENT_SOURCE_DIR}/packaging/win")
    endif()
    set_target_properties(litemusic-c PROPERTIES OUTPUT_NAME "litemusic-c")
endif()

# ---------------------------------------------------------------------------
# litemusic-gui: native C GUI using GLFW + Nuklear (immediate mode).
# ---------------------------------------------------------------------------
option(LITEMUSIC_ENABLE_GUI "Build the native C GUI (GLFW + Nuklear)" ON)
if(WIN32)
    # The old Nuklear GUI is not part of the Windows build; litemusic-c is.
    set(LITEMUSIC_ENABLE_GUI OFF CACHE BOOL
        "Build the native C GUI (GLFW + Nuklear)" FORCE)
endif()

if(LITEMUSIC_ENABLE_GUI)
    # Nuklear single-header
    set(NUKLEAR_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/nuklear")
    # stb_truetype for font baking
    set(STB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb")

    add_executable(litemusic-gui
        src/gui/gui.c
        src/gui/gui_theme.c
        src/gui/gui_panels.c
        src/gui/gui_bindings.c
        src/gui/gui_daemon.c
        src/gui/gui_font.c
        src/gui/gui_state.c
        src/gui/main.c
    )
    target_include_directories(litemusic-gui PRIVATE
        include
        ${NUKLEAR_DIR}
        ${STB_DIR}
        src/gui
    )
    target_link_libraries(litemusic-gui PRIVATE
        litemusic_audio
        litemusic_player
        glfw
        ${OPENGL_LIBRARIES}
    )
    target_compile_options(litemusic-gui PRIVATE ${LITEMUSIC_WARNINGS})
    target_compile_definitions(litemusic-gui PRIVATE
        NK_INCLUDE_FIXED_TYPES
        NK_INCLUDE_STANDARD_IO
        NK_INCLUDE_STANDARD_VARARGS
        NK_INCLUDE_DEFAULT_ALLOCATOR
        NK_INCLUDE_VERTEX_BUFFER_OUTPUT
        NK_INCLUDE_FONT_BAKING
        NK_INCLUDE_DEFAULT_FONT
        NK_KEYSTATE_BASED_INPUT
    )
    if(APPLE)
        target_link_libraries(litemusic-gui PRIVATE "-framework Cocoa" "-framework OpenGL" "-framework IOKit")
    endif()
    message(STATUS "Lite-Music: native C GUI enabled (GLFW + Nuklear)")
else()
    message(STATUS "Lite-Music: native C GUI disabled")
endif()
