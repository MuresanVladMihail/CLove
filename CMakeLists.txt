#
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
#

cmake_minimum_required(VERSION 3.16)

# SDL3's macOS backends are Objective-C, so OBJC has to be one of the project's
# languages or CMake cannot generate rules for them.
if(APPLE)
    project(clove C CXX OBJC)
else()
    project(clove C CXX)
endif()

# ----------------------------------------------------------------------------
# Options
# ----------------------------------------------------------------------------
# Source exports can pass -DCLOVE_ENGINE_COMMIT=<sha>. Do not pick up a
# parent game's revision when CLove is unpacked inside another repository.
set(CLOVE_ENGINE_COMMIT "" CACHE STRING "Engine revision for local diagnostics")
if(NOT CLOVE_ENGINE_COMMIT AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git")
    # Reconfigure on checkout and on commits in a linked worktree too.
    execute_process(COMMAND git symbolic-ref -q HEAD
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE engine_branch OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    foreach(ref HEAD ${engine_branch})
        execute_process(COMMAND git rev-parse --git-path ${ref}
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            OUTPUT_VARIABLE head_file OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        # Relative to the source folder, while EXISTS would look from the build.
        get_filename_component(head_file "${head_file}" ABSOLUTE
            BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
        if(EXISTS "${head_file}" AND NOT IS_DIRECTORY "${head_file}")
            set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${head_file}")
        endif()
    endforeach()
    execute_process(COMMAND git rev-parse --verify HEAD
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE CLOVE_ENGINE_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
endif()
if(CLOVE_ENGINE_COMMIT MATCHES "^[0-9a-fA-F]+$")
    set_property(SOURCE src/error/script_log.c APPEND PROPERTY COMPILE_DEFINITIONS
        CLOVE_ENGINE_COMMIT="${CLOVE_ENGINE_COMMIT}")
endif()

option(USE_FH      "Build CLove with FH as the scripting language"  ON)
option(USE_LUA     "Build CLove with Lua as the scripting language" OFF)
option(STATIC_LIB  "Also build CLove as a static library"           ON)
option(DYNAMIC_LIB "Also build CLove as a shared library"           OFF)

# iOS (CMAKE_SYSTEM_NAME=iOS): the engine becomes an .app with one game inside.
# See docs/IOS_PORT.md and platform/ios/build_ios.sh.
if(IOS)
    set(CLOVE_IOS_GAME_DIR "${CMAKE_CURRENT_SOURCE_DIR}/platform/ios/demo"
        CACHE PATH "Game directory (main.fh, config.fh, assets) bundled into the iOS app")
    set(CLOVE_IOS_APP_NAME "CLove" CACHE STRING
        "iOS app name: bundle and executable, letters/digits/._- only (CFBundleName)")
    set(CLOVE_IOS_DISPLAY_NAME "" CACHE STRING
        "Name under the icon on the home screen, may contain spaces (CFBundleDisplayName); empty: CLOVE_IOS_APP_NAME")
    set(CLOVE_IOS_BUNDLE_ID "org.clove.app" CACHE STRING "iOS bundle identifier")
    set(CLOVE_IOS_VERSION "1.0" CACHE STRING "iOS CFBundleShortVersionString")
    set(CLOVE_IOS_BUILD "1" CACHE STRING "iOS CFBundleVersion")
    set(CLOVE_IOS_ICON "" CACHE FILEPATH
        "App icon image, any size (pixel art is scaled up nearest-neighbour); empty: <game>/icon.png, else platform/ios/icon.png")
    set(CLOVE_IOS_ICON_BACKGROUND "000000" CACHE STRING
        "RRGGBB behind the icon's transparent pixels (an app icon has no alpha)")
    set(CLOVE_IOS_LAUNCH_COLOR "000000" CACHE STRING
        "RRGGBB of the launch screen iOS shows until the first frame")
    set(CLOVE_IOS_TEAM_ID "" CACHE STRING
        "Apple developer team ID (DEVELOPMENT_TEAM). Empty: no code signing (simulator, or a device build that only has to compile)")
    set(CLOVE_IOS_CODE_SIGN_IDENTITY "Apple Development" CACHE STRING
        "Code signing identity, used only with CLOVE_IOS_TEAM_ID")
    option(CLOVE_IOS_FILES "Show the app's Documents folder in the Files app (UIFileSharingEnabled)" OFF)
    set(CLOVE_IOS_PHOTOS_TEXT "" CACHE STRING
        "Why the app adds to the player's photos (NSPhotoLibraryAddUsageDescription), for \"Save Image\" in the share sheet; empty: no such entry")

    set(CLOVE_IOS_ORIENTATION "landscape" CACHE STRING
        "The ways the app's picture may stand: landscape, portrait or any")
    if(NOT CLOVE_IOS_ORIENTATION MATCHES "^(landscape|portrait|any)$")
        message(FATAL_ERROR "CLOVE_IOS_ORIENTATION '${CLOVE_IOS_ORIENTATION}' must be landscape, portrait or any")
    endif()

    if(NOT CLOVE_IOS_APP_NAME MATCHES "^[A-Za-z0-9._-]+$")
        message(FATAL_ERROR "CLOVE_IOS_APP_NAME '${CLOVE_IOS_APP_NAME}' must be letters, digits, '.', '_' or '-' "
                            "(it names the executable); put a name with spaces in CLOVE_IOS_DISPLAY_NAME")
    endif()
    if(NOT CLOVE_IOS_BUNDLE_ID MATCHES "^[A-Za-z0-9.-]+$")
        message(FATAL_ERROR "CLOVE_IOS_BUNDLE_ID '${CLOVE_IOS_BUNDLE_ID}' may only hold letters, digits, '.' and '-'")
    endif()
    foreach(_clove_color CLOVE_IOS_ICON_BACKGROUND CLOVE_IOS_LAUNCH_COLOR)
        string(REGEX REPLACE "^#" "" ${_clove_color} "${${_clove_color}}")
        if(NOT ${_clove_color} MATCHES "^[0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f]$")
            message(FATAL_ERROR "${_clove_color} '${${_clove_color}}' is not a colour: use RRGGBB, e.g. 000000")
        endif()
    endforeach()

    # Device builds, archives and TestFlight need the app target installed
    # into the archive and everything else (SDL, freetype, box2d: static
    # libraries) left out of it. Set before the vendored libraries are added.
    # `xcodebuild archive` also needs a scheme to name.
    set(CMAKE_XCODE_ATTRIBUTE_SKIP_INSTALL YES)
    set(CMAKE_XCODE_GENERATE_SCHEME ON)

    # SDL3's ~180 configure checks are one Xcode build each (~4 minutes); on
    # iOS their answers are fixed by Apple's SDK, so they are recorded once
    # (platform/ios/update_sdl_preseed.sh) and loaded here.
    option(CLOVE_IOS_SDL_PRESEED "Load SDL3's iOS configure-check answers from platform/ios/sdl_preseed.cmake" ON)
    if(CLOVE_IOS_SDL_PRESEED)
        include(platform/ios/sdl_preseed.cmake)
    endif()

    # SDL3 subsystems CLove never uses on iOS. Fewer sources to build and less
    # linked in; the engine needs video (OpenGL ES), audio, events, joystick/
    # gamepad, haptic, sensor and power, which all stay on.
    set(SDL_CAMERA        OFF CACHE BOOL "" FORCE)
    set(SDL_GPU           OFF CACHE BOOL "" FORCE)
    set(SDL_RENDER        OFF CACHE BOOL "" FORCE)
    set(SDL_VULKAN        OFF CACHE BOOL "" FORCE)
    set(SDL_DIALOG        OFF CACHE BOOL "" FORCE)
    set(SDL_TRAY          OFF CACHE BOOL "" FORCE)
    # HIDAPI on iOS is SDL's own Bluetooth driver for Steam Controllers, behind
    # a hint CLove never sets; every other gamepad comes through Apple's
    # GameController. Linked in, it makes App Store Connect ask why the app
    # wants Bluetooth (ITMS-90683). The input fixture keeps it, because SDL's
    # virtual joystick depends on it.
    if(CLOVE_TEST_INPUT)
        set(SDL_HIDAPI    ON  CACHE BOOL "" FORCE)
    else()
        set(SDL_HIDAPI    OFF CACHE BOOL "" FORCE)
    endif()
endif()

if(USE_FH)
    message(STATUS "CLove scripting language: FH")
endif()
if(USE_LUA)
    message(STATUS "CLove scripting language: Lua")
    message(WARNING "The Lua backend (USE_LUA) is deprecated: it still builds and CI checks that it does, but it gets no new work. FH is CLove's scripting language.")
endif()

# Defines consumed by the engine sources (e.g. main.c: #ifdef USE_FH).
# Applied directory-wide so every CLove target (executable + libraries) agrees.
if(USE_FH)
    add_compile_definitions(USE_FH=ON)
endif()
if(USE_LUA)
    add_compile_definitions(USE_LUA=ON)
endif()
add_compile_definitions(SDL3 FT2_BUILD_LIBRARY)

# ----------------------------------------------------------------------------
# Platform-specific compiler / linker setup
#
# OS_SPECIFIC_LIBRARIES: extra system libs linked into the clove executable.
# SOURCE_PHYSFS_FILES:   PhysFS sources (its platform set differs per OS).
# ----------------------------------------------------------------------------
if(WIN32)
    find_package(OpenGL REQUIRED)

    if(MSVC)
        set(CMAKE_C_FLAGS_DEBUG     "${CMAKE_C_FLAGS_DEBUG} /Z7 /W4 /Od /MDd /D_DEBUG /D__Debug__")
        set(CMAKE_C_FLAGS_RELEASE   "${CMAKE_C_FLAGS_RELEASE} /W1 /Ox /Ot /MD /DNDEBUG")
        set(CMAKE_CXX_FLAGS         "${CMAKE_CXX_FLAGS} /EHsc /GR /FC /DWIN32 /D_MBCS")
        set(CMAKE_CXX_FLAGS_DEBUG   "${CMAKE_CXX_FLAGS_DEBUG} /Z7 /W4 /Od /MDd /D_DEBUG /D__Debug__")
        set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /W1 /Ox /Ot /MD /DNDEBUG")
    else()
        # MinGW-w64: gcc natively (MSYS2) or cross-compiling from Linux with
        # mingw-w64.toolchain.cmake. The MSVC flags above would reach gcc as
        # file names. -O2 in the base flags, as macOS does with -O3, so that
        # a plain `cmake ..` with no build type is optimised too.
        set(CMAKE_C_FLAGS         "${CMAKE_C_FLAGS} -O2")
        set(CMAKE_C_FLAGS_DEBUG   "${CMAKE_C_FLAGS_DEBUG} -D__Debug__")
        set(CMAKE_CXX_FLAGS       "${CMAKE_CXX_FLAGS} -O2")
        set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -D__Debug__")
    endif()

    # mojoAL is compiled into clove.exe. Without AL_LIBTYPE_STATIC, AL/al.h
    # declares every al*/alc* function __declspec(dllimport) and the link
    # looks for __imp_alcOpenDevice and the rest in an OpenAL DLL.
    add_compile_definitions(AL_LIBTYPE_STATIC)

    # ws2_32 and winmm: Winsock and timeGetTime(), for FH's networking (ENet).
    set(OS_SPECIFIC_LIBRARIES ws2_32 winmm)

    file(GLOB SOURCE_PHYSFS_FILES CONFIGURE_DEPENDS
        src/3rdparty/physfs/*.c
        src/3rdparty/physfs/*.h)

elseif(IOS)
    # iPhone / iPad (device or Simulator). OpenGL ES 3.0 through SDL3's UIKit
    # backend: no GLEW, no desktop GL. SDL3-static brings its own frameworks
    # (UIKit, AVFoundation, GameController, ...) through its link interface.
    find_library(OPENGLES_LIB   OpenGLES   REQUIRED)
    find_library(UIKIT_LIB      UIKit      REQUIRED)
    find_library(FOUNDATION_LIB Foundation REQUIRED)
    find_library(QUARTZCORE_LIB QuartzCore REQUIRED)

    set(CMAKE_C_FLAGS         "${CMAKE_C_FLAGS} -Wall -Wvla -O3")
    set(CMAKE_C_FLAGS_DEBUG   "${CMAKE_C_FLAGS_DEBUG} -D__Debug__ -g3")
    set(CMAKE_CXX_FLAGS       "${CMAKE_CXX_FLAGS} -O3")
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -D__Debug__")

    set(OS_SPECIFIC_LIBRARIES ${OPENGLES_LIB} ${UIKIT_LIB} ${FOUNDATION_LIB} ${QUARTZCORE_LIB})

    file(GLOB SOURCE_PHYSFS_FILES CONFIGURE_DEPENDS
        src/3rdparty/physfs/*.c
        src/3rdparty/physfs/*.h
        src/3rdparty/physfs/*.m)

elseif(APPLE)
    find_package(OpenGL REQUIRED)
    find_library(COCOA_LIB         Cocoa)
    find_library(CORE_SERVICES_LIB CoreServices)
    find_library(FOUNDATION_LIB    Foundation)
    find_library(IOKIT_LIB         IOKit)

    # macOS 10.15 or later. SDL3 needs at least 10.13, and Box2D needs 10.15:
    # its core.c allocates with aligned_alloc(), which macOS only has from
    # 10.15, so on 10.13 and 10.14 the first Box2D allocation would call a
    # function the OS does not have.
    set(MTCL_BUILD_FLAGS "-mmacosx-version-min=10.15")
    set(CMAKE_C_FLAGS         "${CMAKE_C_FLAGS} ${MTCL_BUILD_FLAGS} -Wall -Wvla -O3 -DOSX")
    set(CMAKE_C_FLAGS_DEBUG   "${CMAKE_C_FLAGS_DEBUG} ${MTCL_BUILD_FLAGS} -D__Debug__ -g3")
    set(CMAKE_CXX_FLAGS       "${CMAKE_CXX_FLAGS} ${MTCL_BUILD_FLAGS} -O3 -DOSX")
    set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} ${MTCL_BUILD_FLAGS} -D__Debug__")

    set(OS_SPECIFIC_LIBRARIES ${COCOA_LIB} ${CORE_SERVICES_LIB} ${FOUNDATION_LIB} ${IOKIT_LIB})
    set(CMAKE_INSTALL_RPATH_USE_LINK_PATH TRUE)
    set(CMAKE_INSTALL_RPATH "install")

    file(GLOB SOURCE_PHYSFS_FILES CONFIGURE_DEPENDS
        src/3rdparty/physfs/*.c
        src/3rdparty/physfs/*.h
        src/3rdparty/physfs/*.m)

elseif(UNIX)
    # Link libGL.so.1, not GLVND's libOpenGL.so.0 + libGLX.so.0, which CMake
    # prefers where they are installed (policy CMP0072). libGL.so.1 is on every
    # desktop Linux with OpenGL (Debian/Ubuntu: libgl1); libOpenGL.so.0 is a
    # package of its own (libopengl0) that many systems lack, and a clove that
    # needed it stopped at start: "error while loading shared libraries:
    # libOpenGL.so.0". Where glvnd is installed, libGL.so.1 is its dispatcher
    # too, so EGL contexts (Wayland, SDL_VIDEO_FORCE_EGL) work through it the
    # same. A normal variable, so glew's own find_package(OpenGL) sees it.
    # tests/linux_libs/check.sh checks what the built clove needs.
    set(OpenGL_GL_PREFERENCE LEGACY)
    find_package(OpenGL REQUIRED)
    # OPENGL_LIBRARIES is libGL and, where it is installed, libGLU, which
    # CLove never calls and which libGL does not bring along.
    if(OPENGL_gl_LIBRARY)
        set(OPENGL_LIBRARIES ${OPENGL_gl_LIBRARY})
    endif()

    # -std=c99 is strict ISO C, which hides POSIX from the C library headers:
    # without _DEFAULT_SOURCE, glibc declares no strdup (src/system.c), lstat
    # or readlink (PhysFS). An undeclared strdup is implicitly `int` and cuts
    # the pointer it returns to 32 bits; GCC 14 refuses all three outright.
    set(CMAKE_C_FLAGS         "${CMAKE_C_FLAGS} -std=c99 -D_DEFAULT_SOURCE -g -Wall -Wvla -fPIC -DLINUX")
    add_link_options(-static-libgcc)
    set(CMAKE_C_FLAGS_DEBUG   "${CMAKE_C_FLAGS_DEBUG} -D__Debug__")
    set(CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS_RELEASE} -O3")
    set(CMAKE_CXX_FLAGS         "${CMAKE_CXX_FLAGS} -fPIC -DLINUX")
    set(CMAKE_CXX_FLAGS_DEBUG   "${CMAKE_CXX_FLAGS_DEBUG} -D__Debug__")
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3")
    set(CMAKE_SHARED_LINKER_FLAGS
        "-Wl,-rpath=$ORIGIN,--as-needed,--allow-multiple-definition,--build-id")

    # dl is linked as a library (CMAKE_DL_LIBS) below, not as a compile flag.
    # No X11 libraries: CLove calls none, and SDL loads libX11, libXrandr,
    # libXi and the rest itself at run time (SDL_X11_SHARED; where it cannot,
    # SDL3-static links them on its own). Linked here, a Clang build needed
    # libXxf86vm, libXrandr and libXi to start, which libGL does not bring
    # along; GCC with --as-needed dropped them. tests/linux_libs/check.sh
    # checks what the built clove needs.
    set(OS_SPECIFIC_LIBRARIES pthread ${CMAKE_DL_LIBS})
    set(CMAKE_INSTALL_RPATH_USE_LINK_PATH TRUE)
    set(CMAKE_INSTALL_RPATH "install")

    file(GLOB SOURCE_PHYSFS_FILES CONFIGURE_DEPENDS
        src/3rdparty/physfs/*.c
        src/3rdparty/physfs/*.h)
endif()

# ----------------------------------------------------------------------------
# Source files
#
# Globs use CONFIGURE_DEPENDS so newly added files are picked up on the next
# build without re-running cmake by hand.
# ----------------------------------------------------------------------------
file(GLOB SOURCE_FILES CONFIGURE_DEPENDS
    src/*.c               src/*.h
    src/asset/*.c         src/asset/*.h
    src/error/*.c         src/error/*.h
    src/audio/*.c         src/audio/*.h
    src/filesystem/*.c    src/filesystem/*.h
    src/graphics/*.c      src/graphics/*.h
    src/image/*.c         src/image/*.h
    src/svg/*.c           src/svg/*.h
    src/tools/*.c         src/tools/*.h
    src/math/*.c          src/math/*.h
    src/nav/*.c           src/nav/*.h
    src/timer/*.c         src/timer/*.h
    src/tween/*.c         src/tween/*.h
    src/net/*.c           src/net/*.h
    src/physics/*.c       src/physics/*.h
    src/ui/*.c            src/ui/*.h
    src/platform/*.c      src/platform/*.h
    src/include/*.c       src/include/*.h

    # custom native plugins
    native/*.c* native/*.h

    # small, single/dual-file vendored libraries
    src/3rdparty/microui/src/*.c  src/3rdparty/microui/src/*.inl  src/3rdparty/microui/src/*.h
    src/3rdparty/microtar/*.c     src/3rdparty/microtar/*.h
    src/3rdparty/noise/*.c        src/3rdparty/noise/*.h
    src/3rdparty/slre/*.c         src/3rdparty/slre/*.h
    src/3rdparty/CMath/*.c        src/3rdparty/CMath/*.h
    src/3rdparty/mojoAL/mojoal.c  src/3rdparty/mojoAL/AL/*.h)

if(USE_FH)
    file(GLOB SOURCE_FH_FILES CONFIGURE_DEPENDS
        src/fhapi/*.c                 src/fhapi/*.h
        src/3rdparty/FH/src/*.c        src/3rdparty/FH/src/*.h
        src/3rdparty/FH/src/map/*.c    src/3rdparty/FH/src/map/*.h
        src/3rdparty/FH/src/vec/*.c    src/3rdparty/FH/src/vec/*.h
        src/3rdparty/FH/src/regex/*.c  src/3rdparty/FH/src/regex/*.h
        src/3rdparty/FH/src/crypto/*.c src/3rdparty/FH/src/crypto/*.h
        # FH's networking (the net_* functions) and the ENet it is built on.
        # ENet is one header, included by FH/src/net/transport.c alone.
        src/3rdparty/FH/src/net/*.c    src/3rdparty/FH/src/net/*.h
        src/3rdparty/FH/src/enet/*.h)
endif()

if(USE_LUA)
    file(GLOB SOURCE_LUA_FILES CONFIGURE_DEPENDS
        src/luaapi/*.c src/luaapi/*.h)
endif()

# ----------------------------------------------------------------------------
# Vendored dependencies (built from source via their own CMake)
# ----------------------------------------------------------------------------

# Every vendored library is built static and linked into the clove binary.
# A normal variable, so it also shadows the cache entry that glew's
# option(BUILD_SHARED_LIBS ... ON) creates: from the second configure on,
# that ON turned freetype (which comes first and honours it) into
# libfreetype.dll / .so / .dylib, which clove then needed next to it.
set(BUILD_SHARED_LIBS OFF)

# freetype — its target propagates its include dirs, but the static `love`
# library compiles font code without linking it, so add the include globally.
# Disable freetype's optional external dependencies so the build stays
# self-contained: otherwise its CMake auto-links system harfbuzz/png/brotli/
# bzip2 (e.g. from Homebrew), which aren't needed and aren't portable.
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
set(FT_DISABLE_PNG      ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI   ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2    ON CACHE BOOL "" FORCE)
add_subdirectory(src/3rdparty/freetype)
include_directories(src/3rdparty/freetype/include)
set(FREETYPE_LIBRARIES freetype)

# glew (static) -- desktop GL only; OpenGL ES (iOS) has nothing to load.
if(NOT IOS)
    add_subdirectory(src/3rdparty/glew/build/cmake)
    set(GLEW_LIBRARIES glew_s)
    # glew's CMake links glew_s, whatever OpenGL_GL_PREFERENCE says, to
    # libOpenGL instead of libGL where libOpenGL is installed, and to libGLX
    # and X11's libraries (libXext, libSM, libICE) even where it is not.
    # Ubuntu's GCC links with --as-needed and drops them, as libGL comes
    # first; Clang keeps them all. libGL.so.1 has every GL and GLX function
    # GLEW calls, and GLEW calls no Xlib function.
    if(UNIX AND NOT APPLE AND OPENGL_gl_LIBRARY)
        set_property(TARGET glew_s PROPERTY INTERFACE_LINK_LIBRARIES ${OPENGL_gl_LIBRARY})
    endif()
endif()

# SDL3 — link statically; force the static target on and skip the shared lib,
# the test library and the examples so SDL exposes just SDL3-static.
# SDL3 has no SDLmain library: SDL_main.h is header-only now, and CLove does
# not use it (src/main.c defines a plain main()).
set(SDL_SHARED        OFF CACHE BOOL "" FORCE)
set(SDL_STATIC        ON  CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY  OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES      OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL       OFF CACHE BOOL "" FORCE)
add_subdirectory(src/3rdparty/SDL3)
set(SDL_LIBRARIES SDL3-static)
# The static `love` library compiles SDL-using sources without linking SDL, and
# mojoAL includes <SDL3/SDL.h> by that name, so the headers go on the global
# include path the same way freetype's and box2d's do.
include_directories(src/3rdparty/SDL3/include)
# mojoAL includes its own "al.h" / "alc.h" unqualified.
include_directories(src/3rdparty/mojoAL/AL)
# When the device changes format (another output, after the player unplugs a
# monitor or headphones), mojoAL switches its context to the new channel count
# but keeps the old frame size, and overflows its mix buffer. CLove keeps the
# context in its first format instead: these two route mojoAL's calls to
# src/audio/device.c. mojoal.c itself stays as upstream ships it.
set_property(SOURCE src/3rdparty/mojoAL/mojoal.c APPEND PROPERTY
    COMPILE_DEFINITIONS
        SDL_GetAudioStreamDevice=audio_getStreamDevice
        SDL_GetAudioDeviceFormat=audio_getDeviceFormat)
# mojoAL tags its NEON functions SDL_TARGETING("neon"), that is
# __attribute__((target("neon"))). Clang takes that on ARM; GCC does not
# ("pragma or attribute 'target("neon")' is not valid"), so a GCC build for ARM
# Linux, a Raspberry Pi for one, stopped at mojoal.c. With SDL_DISABLE_NEON
# mojoAL mixes with the scalar code it keeps for CPUs without NEON. mojoal.c
# itself stays as upstream ships it.
if(CMAKE_C_COMPILER_ID STREQUAL "GNU" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm)")
    set_property(SOURCE src/3rdparty/mojoAL/mojoal.c APPEND PROPERTY
        COMPILE_DEFINITIONS SDL_DISABLE_NEON)
endif()
# CLove puts a limiter on the final mix and so needs the SDL stream mojoAL
# plays through, which mojoAL keeps to itself. It opens that stream with
# SDL_OpenAudioDeviceStream(); this has it call the function of the same
# signature in src/audio/output.c instead, again without touching mojoal.c.
set_property(SOURCE src/3rdparty/mojoAL/mojoal.c APPEND PROPERTY
    COMPILE_DEFINITIONS SDL_OpenAudioDeviceStream=audio_openDeviceStream)

if(USE_LUA)
    add_subdirectory(src/3rdparty/lua)
    set(LUA_LIBRARIES lua)
endif()

# Box2D 3.1.1 (physics) — vendored as plain sources, like the other 3rdparty
# libraries, but built as its own target rather than compiled into the engine
# glob: Box2D needs C17 (_Static_assert, anonymous unions) and the Linux build
# puts -std=c99 in CMAKE_C_FLAGS, which would reject it.
file(GLOB SOURCE_BOX2D_FILES CONFIGURE_DEPENDS
    src/3rdparty/box2d/src/*.c
    src/3rdparty/box2d/src/*.h)
add_library(box2d STATIC ${SOURCE_BOX2D_FILES})
target_include_directories(box2d
    PUBLIC  src/3rdparty/box2d/include
    PRIVATE src/3rdparty/box2d/src)
set_target_properties(box2d PROPERTIES
    C_STANDARD 17
    C_STANDARD_REQUIRED YES
    C_EXTENSIONS YES
    POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
    # Belt and braces: CMAKE_C_FLAGS already carries -std=c99 on Linux and the
    # order in which CMake appends the C_STANDARD flag is not guaranteed.
    target_compile_options(box2d PRIVATE -std=gnu17)
endif()
if(EMSCRIPTEN)
    target_compile_options(box2d PRIVATE -msimd128 -msse2)
endif()
# The engine's physics module includes <box2d/box2d.h>; the static `love`
# library compiles it without linking Box2D, so the include has to be global.
include_directories(src/3rdparty/box2d/include)
set(BOX2D_LIBRARIES box2d)

# The run-time GLSL to MSL shader translator (CLOVE_SHADERXC).
include(cmake/shaderxc.cmake)

# The OpenGL backend and its test driver (CLOVE_GFX_GL). clove links it, and
# the backends' registry (src/graphics/backend/backend.c, docs/
# GRAPHICS_BACKEND.md §3) is one of the engine's sources.
include(cmake/gfx_gl.cmake)
list(APPEND SOURCE_FILES src/graphics/backend/backend.c)
if(CLOVE_GFX_GL)
    set(CLOVE_GFX_LIBRARIES clove_gfx_gl)
else()
    # Until phase 0c ends, shared code still draws with raw GL through the GL
    # backend's bridge (src/graphics/backend/gl/gl_bridge.h).
    message(FATAL_ERROR "clove needs the GL backend until phase 0c: -DCLOVE_GFX_GL=ON")
endif()

# The Metal backend and its test driver (CLOVE_GFX_METAL, Apple only, off by
# default until phase 2; not linked into clove until phase 1).
include(cmake/gfx_metal.cmake)

# ----------------------------------------------------------------------------
# Targets
# ----------------------------------------------------------------------------
set(CLOVE_LINK_LIBRARIES
    ${CLOVE_GFX_LIBRARIES}
    ${SDL_LIBRARIES}
    ${GLEW_LIBRARIES}
    ${OPENGL_LIBRARIES}
    ${FREETYPE_LIBRARIES}
    ${BOX2D_LIBRARIES}
    ${OS_SPECIFIC_LIBRARIES})
if(USE_LUA)
    list(APPEND CLOVE_LINK_LIBRARIES ${LUA_LIBRARIES})
endif()

# The clove executable: engine + scripting bindings + PhysFS.
# On iOS it is an app bundle (MACOSX_BUNDLE) instead, set up below.
if(IOS)
    set(CLOVE_EXECUTABLE_KIND MACOSX_BUNDLE)
endif()
add_executable(clove ${CLOVE_EXECUTABLE_KIND}
    ${SOURCE_FILES}
    ${SOURCE_FH_FILES}
    ${SOURCE_LUA_FILES}
    ${SOURCE_PHYSFS_FILES})
target_link_libraries(clove ${CLOVE_LINK_LIBRARIES})

if(IOS)
    # App bundle, Info.plist, icon and launch colour, signing, and the game
    # copied into <App>.app/game/: see the file.
    include(platform/ios/ios.cmake)
endif()
if(MINGW)
    # The MinGW runtime too (libgcc, libwinpthread with a posix-threads gcc),
    # so clove.exe runs without any DLL next to it.
    target_link_options(clove PRIVATE -static)
endif()

# Optional reusable libraries built from the engine sources.
if(STATIC_LIB)
    add_library(love STATIC ${SOURCE_FILES})
    target_link_libraries(love ${CLOVE_GFX_LIBRARIES})
endif()
if(DYNAMIC_LIB)
    add_library(love_shared SHARED ${SOURCE_FILES})
    target_link_libraries(love_shared ${CLOVE_GFX_LIBRARIES})
endif()

message(STATUS "Copyright (c) 2015-2026, Mureşan Vlad-Mihail.")

option(CLOVE_TEST_INPUT "Enable the SDL input regression fixture" OFF)
if(CLOVE_TEST_INPUT)
    target_sources(clove PRIVATE tests/input/events.c tests/input/gamepad.c)
    target_compile_definitions(clove PRIVATE CLOVE_TEST_INPUT)
endif()

# Optional 3D scenes (desktop GL 3.3, or OpenGL ES 3.0 on iOS: build_ios.sh
# --3d). Box3D builds only its C17 core as a subproject.
option(CLOVE_3D "Enable FH 3D scenes, GLB and native Box3D physics" OFF)
if(CLOVE_3D)
    if(NOT USE_FH OR EMSCRIPTEN)
        message(FATAL_ERROR "CLOVE_3D requires USE_FH and OpenGL 3.3 or OpenGL ES 3.0 (iOS)")
    endif()
    add_subdirectory(src/3rdparty/box3d EXCLUDE_FROM_ALL)
    file(GLOB DUEL_SOURCES CONFIGURE_DEPENDS native/aurelia/*.c)
    target_include_directories(clove PRIVATE src/3rdparty/FH/src native/aurelia)
    set(CLOVE_SCENE_SOURCES ${DUEL_SOURCES} src/scene3d/arena.c src/scene3d/scene.c src/scene3d/render.c src/scene3d/model.c)
    target_sources(clove PRIVATE ${CLOVE_SCENE_SOURCES})
    if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
        # Box3D public headers require C17 in the calling translation units too.
        set_property(SOURCE ${CLOVE_SCENE_SOURCES} APPEND PROPERTY COMPILE_OPTIONS -std=gnu17)
        # Apply strict diagnostics to the game and its document bridge only.
        set_property(SOURCE ${CLOVE_SCENE_SOURCES} src/fhapi/document.c
                     APPEND PROPERTY COMPILE_OPTIONS -Wall -Wextra -Werror)
    endif()
    target_compile_definitions(clove PRIVATE CLOVE_3D)
    target_link_libraries(clove box3d)
    # tools/check.sh builds tests/aurelia/frustum.c by hand (cc -std=c17).
    # Compiled here too, never linked, so compile_commands.json gives
    # tools/check_native.py's clang-tidy its real flags (box3d's headers, C17),
    # not a neighbour's.
    add_library(test_frustum_sources OBJECT EXCLUDE_FROM_ALL tests/aurelia/frustum.c)
    target_link_libraries(test_frustum_sources PRIVATE box3d)
    set_target_properties(test_frustum_sources PROPERTIES C_STANDARD 17 C_EXTENSIONS OFF)
endif()

# ----------------------------------------------------------------------------
# Portability checks (CI turns this on for every job)
#
# Each of these warnings is what a platform mismatch usually looks like on the
# platform that has it wrong: a function another OS's headers declare and this
# one's don't (or hide behind a feature-test macro), an #ifdef branch that
# hands a pointer to an int or a handle of the wrong type, a function that
# falls off the end on one side of an #ifdef. Warnings scroll past; as errors
# they stop the build on the runner of the platform that broke.
#
# Only CLove's own sources get them. `clove` and `love` also compile vendored
# code (FH, PhysFS, mojoAL, microui, stb, ...), which is fixed upstream rather
# than here, so the flags go on source files, not on the targets.
# ----------------------------------------------------------------------------
option(CLOVE_STRICT_PORTABILITY
    "Make portability warnings errors in CLove's own sources" OFF)
if(CLOVE_STRICT_PORTABILITY)
    if(MSVC)
        message(WARNING "CLOVE_STRICT_PORTABILITY knows only GCC/Clang flags; ignored for MSVC")
    else()
        set(CLOVE_OWN_SOURCES ${SOURCE_FILES} ${SOURCE_FH_FILES} ${SOURCE_LUA_FILES})
        if(CLOVE_TEST_INPUT)
            list(APPEND CLOVE_OWN_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/tests/input/events.c
                                          ${CMAKE_CURRENT_SOURCE_DIR}/tests/input/gamepad.c)
        endif()
        list(FILTER CLOVE_OWN_SOURCES INCLUDE REGEX "\\.c$")
        list(FILTER CLOVE_OWN_SOURCES EXCLUDE REGEX "/src/3rdparty/")
        list(FILTER CLOVE_OWN_SOURCES EXCLUDE REGEX "/src/include/stb_[^/]*\\.c$")
        set(CLOVE_STRICT_FLAGS
            -Werror=implicit-function-declaration
            -Werror=implicit-int
            -Werror=int-conversion
            -Werror=incompatible-pointer-types
            -Werror=return-type)
        if(CMAKE_C_COMPILER_ID MATCHES "Clang")
            # Clang only (GCC has no such warning): a call to an API newer
            # than the deployment target, e.g. -mmacosx-version-min, or an
            # iOS/Android minimum. It links, and fails at run time on the
            # older OS the build claims to support.
            list(APPEND CLOVE_STRICT_FLAGS -Werror=unguarded-availability)
        endif()
        set_property(SOURCE ${CLOVE_OWN_SOURCES} APPEND PROPERTY COMPILE_OPTIONS
            ${CLOVE_STRICT_FLAGS})
        list(LENGTH CLOVE_OWN_SOURCES CLOVE_OWN_SOURCE_COUNT)
        message(STATUS "CLOVE_STRICT_PORTABILITY: portability warnings are errors in ${CLOVE_OWN_SOURCE_COUNT} CLove sources")
    endif()
endif()
