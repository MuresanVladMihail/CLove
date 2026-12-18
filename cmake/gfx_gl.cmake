#
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
#

# CLove's OpenGL backend (docs/GRAPHICS_BACKEND.md sections 2-4): one file,
# src/graphics/backend/gl/gl_backend.c, for desktop GL 3.3 core (GLEW) and
# OpenGL ES 3.0 (CLOVE_ES: iOS, Android; no GLEW).
#
# clove links the library (CMakeLists.txt, phase 0b); it is EXCLUDE_FROM_ALL
# so that a build of another target builds it only when that needs it, and
# its test driver is built only on demand. tests/gfx_gl/run.sh builds the driver (Linux, Xvfb, Mesa
# llvmpipe; in Docker off Linux). CMakeLists.txt includes this file after
# GLEW, SDL and cmake/shaderxc.cmake.

option(CLOVE_GFX_GL "OpenGL / OpenGL ES graphics backend" ON)

if(CLOVE_GFX_GL)
    add_library(clove_gfx_gl STATIC EXCLUDE_FROM_ALL src/graphics/backend/gl/gl_backend.c)
    target_include_directories(clove_gfx_gl PUBLIC src/graphics/backend)
    target_compile_definitions(clove_gfx_gl PUBLIC CLOVE_GFX_GL)
    if(IOS OR CMAKE_SYSTEM_NAME STREQUAL "iOS")
        set(CLOVE_GFX_GL_API "-framework OpenGLES")
    elseif(ANDROID)
        set(CLOVE_GFX_GL_API GLESv3 EGL)
    elseif(EMSCRIPTEN)
        set(CLOVE_GFX_GL_API "")
    else()
        set(CLOVE_GFX_GL_API ${GLEW_LIBRARIES} ${OPENGL_LIBRARIES})
    endif()
    target_link_libraries(clove_gfx_gl PUBLIC ${SDL_LIBRARIES} ${CLOVE_GFX_GL_API})

    # The test driver: the shared cases (tests/gfx_cases) against clove_gfx_gl.
    file(GLOB CLOVE_GFX_CASES_SOURCES CONFIGURE_DEPENDS
        tests/gfx_cases/*.c tests/gfx_cases/spike/*.c)
    add_executable(gfx_gl_test EXCLUDE_FROM_ALL tests/gfx_gl/main.c ${CLOVE_GFX_CASES_SOURCES})
    target_include_directories(gfx_gl_test PRIVATE tests/gfx_cases)
    target_link_libraries(gfx_gl_test clove_gfx_gl ${OS_SPECIFIC_LIBRARIES})
    if(UNIX)
        target_link_libraries(gfx_gl_test m)
    endif()

    # The iOS Simulator's entry point (tests/gfx_gl/ios/build.sh builds it
    # there): compiled here, never linked, so that compile_commands.json has
    # it and CI's clang-tidy (tools/check_native.py) checks it.
    add_library(gfx_gl_ios_sources OBJECT EXCLUDE_FROM_ALL tests/gfx_gl/ios/main_ios.c)
    target_include_directories(gfx_gl_ios_sources PRIVATE src/graphics/backend)
    target_link_libraries(gfx_gl_ios_sources PRIVATE ${SDL_LIBRARIES})
endif()
