# Cross-compile CLove for 64-bit Windows with MinGW-w64 from Linux
# (Ubuntu/Debian: apt install mingw-w64):
#
#   cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=mingw-w64.toolchain.cmake \
#         -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-win --target clove
#
# The result is build-win/clove.exe. A native build in MSYS2 needs no
# toolchain file.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

set(MINGW_PREFIX x86_64-w64-mingw32)
set(CMAKE_C_COMPILER   ${MINGW_PREFIX}-gcc)
set(CMAKE_CXX_COMPILER ${MINGW_PREFIX}-g++)
set(CMAKE_RC_COMPILER  ${MINGW_PREFIX}-windres)

# Headers and libraries from the MinGW sysroot only, programs from the host.
set(CMAKE_FIND_ROOT_PATH /usr/${MINGW_PREFIX})
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
