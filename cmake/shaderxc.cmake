#
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
#

# The run-time shader translator, src/graphics/shaderxc: a game's GLSL goes
# through glslang (to SPIR-V) and SPIRV-Cross (to Metal's MSL) when the game
# calls newShader. Only a Metal build needs it, so it is on for Apple by
# default; tools/check.sh turns it on everywhere so that CI tests it on Linux,
# Windows and macOS alike. Not on iOS: CLove renders there with OpenGL ES 3.0
# (CLOVE_ES), which takes the game's GLSL as it is, and the app links nothing
# from the translator; -DCLOVE_SHADERXC=ON still builds it there.
#
# Both libraries are vendored unmodified (glslang 16.7.0, SPIRV-Cross
# vulkan-sdk-1.4.370.0), without their tests; licenses/glslang and
# licenses/SPIRV-Cross carry their notices. They are C++ and are built here
# with their own CMake, with everything CLove does not call switched off.

if(APPLE AND NOT IOS)
    set(CLOVE_SHADERXC_DEFAULT ON)
else()
    set(CLOVE_SHADERXC_DEFAULT OFF)
endif()
option(CLOVE_SHADERXC "Build the run-time GLSL to MSL shader translator" ${CLOVE_SHADERXC_DEFAULT})

if(CLOVE_SHADERXC)
    # glslang: the GLSL front end and the SPIR-V back end, nothing else. No
    # SPIRV-Tools optimiser (it is not vendored), no HLSL, no tools, no tests.
    set(ENABLE_OPT                OFF CACHE BOOL "" FORCE)
    set(ENABLE_HLSL               OFF CACHE BOOL "" FORCE)
    set(ENABLE_GLSLANG_BINARIES   OFF CACHE BOOL "" FORCE)
    set(ENABLE_GLSLANG_JS         OFF CACHE BOOL "" FORCE)
    set(ENABLE_PCH                OFF CACHE BOOL "" FORCE)
    set(GLSLANG_TESTS             OFF CACHE BOOL "" FORCE)
    set(GLSLANG_ENABLE_INSTALL    OFF CACHE BOOL "" FORCE)
    set(BUILD_EXTERNAL            OFF CACHE BOOL "" FORCE)
    add_subdirectory(src/3rdparty/glslang EXCLUDE_FROM_ALL)

    # SPIRV-Cross: the core, GLSL (which MSL is built on), MSL and the C API.
    set(SPIRV_CROSS_STATIC                 ON  CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_SHARED                 OFF CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_CLI                    OFF CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_TESTS           OFF CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_HLSL            OFF CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_CPP             OFF CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_REFLECT         OFF CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_UTIL            OFF CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_SKIP_INSTALL           ON  CACHE BOOL "" FORCE)
    # A shader SPIRV-Cross cannot translate is an error message for the game,
    # not an exception escaping through C.
    set(SPIRV_CROSS_EXCEPTIONS_TO_ASSERTIONS OFF CACHE BOOL "" FORCE)
    add_subdirectory(src/3rdparty/SPIRV-Cross EXCLUDE_FROM_ALL)

    # Both are built as C++17: glslang requires it, SPIRV-Cross accepts it
    # (its own CMake asks for C++11), and one standard for both keeps the
    # library ABI the same across compilers.
    foreach(target glslang glslang-default-resource-limits SPIRV
            spirv-cross-core spirv-cross-glsl spirv-cross-msl spirv-cross-c)
        if(TARGET ${target})
            set_target_properties(${target} PROPERTIES
                CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
        endif()
    endforeach()

    add_library(clove_shaderxc STATIC EXCLUDE_FROM_ALL src/graphics/shaderxc/shaderxc.c)
    target_include_directories(clove_shaderxc PUBLIC src/graphics/shaderxc)
    target_link_libraries(clove_shaderxc PUBLIC
        glslang glslang-default-resource-limits
        spirv-cross-c spirv-cross-msl spirv-cross-glsl spirv-cross-core)
    target_compile_definitions(clove_shaderxc PUBLIC CLOVE_SHADERXC)
    set(SHADERXC_LIBRARIES clove_shaderxc)

    # The translator's own test: tests/shaderxc. On Apple it also compiles
    # every translation with Metal, when the machine has a Metal device.
    set(SHADERXC_TEST_SOURCES tests/shaderxc/test_shaderxc.c)
    if(APPLE)
        list(APPEND SHADERXC_TEST_SOURCES tests/shaderxc/metal_compile.m)
    else()
        list(APPEND SHADERXC_TEST_SOURCES tests/shaderxc/metal_compile_none.c)
    endif()
    add_executable(shaderxc_test EXCLUDE_FROM_ALL ${SHADERXC_TEST_SOURCES})
    target_link_libraries(shaderxc_test clove_shaderxc)
    if(APPLE)
        target_link_libraries(shaderxc_test "-framework Metal" "-framework Foundation")
        # CMakeLists.txt gives C and C++ the macOS minimum; Objective-C needs it
        # too, or the file is built for the SDK's own version.
        set_source_files_properties(tests/shaderxc/metal_compile.m PROPERTIES
            COMPILE_OPTIONS "-fobjc-arc;${MTCL_BUILD_FLAGS}")
    endif()
endif()
