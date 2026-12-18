#
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
#

# CLove's own Metal backend (docs/GRAPHICS_BACKEND.md sections 4 and 10): one
# file, src/graphics/backend/metal/metal_backend.m, for macOS and iOS.
# Objective-C with ARC, Metal and QuartzCore, and the run-time shader
# translator (cmake/shaderxc.cmake, which CMakeLists.txt includes first).
#
# The backend is a library of its own plus its test driver, tests/gfx_metal,
# which runs the shared cases of tests/gfx_cases. It is not linked into clove
# until phase 1, when backend.c's registry names clove_gfx_metal.

# Off by default until phase 2 makes Metal the default on Apple (spec 4);
# -DCLOVE_GFX_METAL=ON builds it (tests/gfx_metal/run.sh and CI do).
option(CLOVE_GFX_METAL "Metal graphics backend (Apple only)" OFF)

if(CLOVE_GFX_METAL AND NOT APPLE)
    message(FATAL_ERROR "CLOVE_GFX_METAL is for macOS and iOS only; turn it off here")
endif()
if(CLOVE_GFX_METAL AND NOT CLOVE_SHADERXC)
    message(FATAL_ERROR "CLOVE_GFX_METAL needs the shader translator: -DCLOVE_SHADERXC=ON")
endif()

if(CLOVE_GFX_METAL)
    add_library(clove_gfx_metal STATIC EXCLUDE_FROM_ALL
        src/graphics/backend/metal/metal_backend.m)
    target_include_directories(clove_gfx_metal PUBLIC src/graphics/backend)
    target_compile_definitions(clove_gfx_metal PUBLIC CLOVE_GFX_METAL)
    # CMakeLists.txt gives C and C++ the macOS minimum through their flags;
    # Objective-C does not get those, so without it the files would be built
    # for the SDK's own version and could call API the minimum lacks.
    target_compile_options(clove_gfx_metal PRIVATE -fobjc-arc -Wall -Wextra ${MTCL_BUILD_FLAGS})
    target_link_libraries(clove_gfx_metal PUBLIC
        clove_shaderxc
        ${SDL_LIBRARIES}
        "-framework Metal"
        "-framework QuartzCore"
        "-framework Foundation")

    # The test driver: the shared cases (tests/gfx_cases) against
    # clove_gfx_metal, windowless, pictures and pixel probes. Not built by
    # default; tests/gfx_metal/run.sh builds and runs it.
    file(GLOB CLOVE_GFX_METAL_TEST_SOURCES CONFIGURE_DEPENDS
        tests/gfx_cases/*.c tests/gfx_cases/spike/*.c)
    add_executable(gfx_metal_test EXCLUDE_FROM_ALL tests/gfx_metal/main.c
        ${CLOVE_GFX_METAL_TEST_SOURCES})
    target_include_directories(gfx_metal_test PRIVATE tests/gfx_cases)
    target_link_libraries(gfx_metal_test clove_gfx_metal ${OS_SPECIFIC_LIBRARIES})

    # What the GL and the Metal backends reflect of the same shaders (docs
    # 11): tests/gfx_backend/reflection.sh builds and runs it, macOS only.
    if(CLOVE_GFX_GL)
        add_executable(gfx_reflection_test EXCLUDE_FROM_ALL tests/gfx_backend/reflection.c)
        target_link_libraries(gfx_reflection_test clove_gfx_gl clove_gfx_metal
            ${OS_SPECIFIC_LIBRARIES})
    endif()
else()
    # Off Apple the driver cannot run, but its own C sources are still
    # compiled (never linked), so that compile_commands.json has them and
    # CI's clang-tidy (tools/check_native.py) checks them with the right
    # flags. The shared cases are in cmake/gfx_gl.cmake's build already.
    add_library(gfx_metal_test_sources OBJECT EXCLUDE_FROM_ALL tests/gfx_metal/main.c
        tests/gfx_metal/ios/main_ios.c)
    target_include_directories(gfx_metal_test_sources PRIVATE src/graphics/backend tests/gfx_cases)
    target_link_libraries(gfx_metal_test_sources PRIVATE ${SDL_LIBRARIES})
endif()
