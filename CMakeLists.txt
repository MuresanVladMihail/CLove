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
    # gamepad, haptic, sensor, power and HIDAPI, which all stay on.
    set(SDL_CAMERA        OFF CACHE BOOL "" FORCE)
    set(SDL_GPU           OFF CACHE BOOL "" FORCE)
    set(SDL_RENDER        OFF CACHE BOOL "" FORCE)
    set(SDL_VULKAN        OFF CACHE BOOL "" FORCE)
    set(SDL_DIALOG        OFF CACHE BOOL "" FORCE)
    set(SDL_TRAY          OFF CACHE BOOL "" FORCE)
endif()

if(USE_FH)
    message(STATUS "CLove scripting language: FH")
endif()
if(USE_LUA)
    message(STATUS "CLove scripting language: Lua")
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

    set(OS_SPECIFIC_LIBRARIES ws2_32)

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

    # SDL3 wants a deployment target of at least 10.13; 10.11 is what the SDL2
    # build used and no longer passes its platform guard.
    set(MTCL_BUILD_FLAGS "-mmacosx-version-min=10.13")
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
    find_package(OpenGL REQUIRED)

    set(CMAKE_C_FLAGS         "${CMAKE_C_FLAGS} -std=c99 -g -Wall -Wvla -static-libgcc -fPIC -DLINUX")
    set(CMAKE_C_FLAGS_DEBUG   "${CMAKE_C_FLAGS_DEBUG} -D__Debug__")
    set(CMAKE_C_FLAGS_RELEASE "${CMAKE_C_FLAGS_RELEASE} -O3")
    set(CMAKE_CXX_FLAGS         "${CMAKE_CXX_FLAGS} -fPIC -DLINUX")
    set(CMAKE_CXX_FLAGS_DEBUG   "${CMAKE_CXX_FLAGS_DEBUG} -D__Debug__")
    set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3")
    set(CMAKE_SHARED_LINKER_FLAGS
        "-Wl,-rpath=$ORIGIN,--as-needed,--allow-multiple-definition,--build-id")

    # dl is linked as a library (CMAKE_DL_LIBS) below, not as a compile flag.
    set(OS_SPECIFIC_LIBRARIES pthread Xxf86vm X11 Xrandr Xi ${CMAKE_DL_LIBS})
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
        src/3rdparty/FH/src/crypto/*.c src/3rdparty/FH/src/crypto/*.h)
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

# Currently unused vendored libraries, kept for reference:
#   add_subdirectory(src/3rdparty/Chipmunk2D)   # physics (superseded by box2d)
#   add_subdirectory(src/3rdparty/zlib)          # compression

# ----------------------------------------------------------------------------
# Targets
# ----------------------------------------------------------------------------
set(CLOVE_LINK_LIBRARIES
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
endif()
if(DYNAMIC_LIB)
    add_library(love_shared SHARED ${SOURCE_FILES})
endif()

message(STATUS "Copyright (c) 2015-2026, Mureşan Vlad-Mihail.")

option(CLOVE_TEST_INPUT "Enable the SDL input regression fixture" OFF)
if(CLOVE_TEST_INPUT)
    target_sources(clove PRIVATE tests/input/events.c)
    target_compile_definitions(clove PRIVATE CLOVE_TEST_INPUT)
endif()
