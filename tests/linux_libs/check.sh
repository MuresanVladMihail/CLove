#!/bin/sh
# What a Linux clove needs from the system to start, from its own ELF NEEDED
# entries (readelf -d; ldd would also list what those libraries need in turn).
# tools/check.sh runs it on every Linux build it makes,
# tests/golden/run_golden.sh on the clove it builds and the lua CI job on its
# own. It runs nothing.
#
#   sh tests/linux_libs/check.sh <clove>
#
# Every entry must be one of these: the C library and its parts, zlib, the C++
# runtime, and OpenGL from libGL.so.1 alone, which every desktop Linux with
# OpenGL has (Debian/Ubuntu: libgl1). libGL.so.1 must be there. Anything else
# is a package a player may not have, and the clove stops at start with
# "error while loading shared libraries". Seen so far: GLVND's libOpenGL.so.0
# (a package of its own, libopengl0) and libGLX.so.0, libGLU.so.1, and X11's
# libXxf86vm, libXrandr, libXi, libSM, libICE and libXext, none of which
# CLove calls. SDL opens X11, Wayland, EGL and the audio libraries itself at
# run time, where they are installed. See OpenGL_GL_PREFERENCE and
# OS_SPECIFIC_LIBRARIES in CMakeLists.txt.
set -eu
bin=${1:?usage: tests/linux_libs/check.sh <clove>}
dynamic=$(readelf -d "$bin")
needed=$(echo "$dynamic" | sed -n 's/.*(NEEDED).*\[\(.*\)\]$/\1/p')
echo "$bin needs: $(echo "$needed" | paste -sd ' ' -)"
if ! echo "$needed" | grep -qx 'libGL\.so\.1'; then
    echo "FAIL: $bin does not need libGL.so.1" >&2
    exit 1
fi
allowed='libGL\.so\.1|libc\.so\.6|libm\.so\.6|libdl\.so\.2|libpthread\.so\.0|librt\.so\.1'
allowed="$allowed"'|libz\.so\.1|libstdc\+\+\.so\.6|libgcc_s\.so\.1|ld-linux[-a-z0-9_]*\.so\.[0-9]+'
if extra=$(echo "$needed" | grep -vxE "$allowed"); then
    echo "FAIL: $bin needs $(echo "$extra" | paste -sd ' ' -) -- a player may not have it; see tests/linux_libs/check.sh" >&2
    exit 1
fi
echo "LINUX_LIBS_OK"
