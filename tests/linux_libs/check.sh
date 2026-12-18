#!/bin/sh
# What a Linux clove needs from the system to start, from its own ELF NEEDED
# entries (readelf -d; ldd would also list what those libraries need in turn).
# tools/check.sh runs it on every Linux build it makes, and so does the lua
# CI job. It runs nothing.
#
#   sh tests/linux_libs/check.sh <clove>
#
# OpenGL must come from libGL.so.1 alone, which every desktop Linux with
# OpenGL has (Debian/Ubuntu: libgl1). GLVND's libOpenGL.so.0 is a package of
# its own (libopengl0) that many systems lack: a clove that needed it stopped
# at start with "error while loading shared libraries: libOpenGL.so.0".
# libGLX.so.0 is not there without glvnd, and libGLU.so.1 is a package of its
# own too. See OpenGL_GL_PREFERENCE in CMakeLists.txt.
set -eu
bin=${1:?usage: tests/linux_libs/check.sh <clove>}
needed=$(readelf -d "$bin" | sed -n 's/.*(NEEDED).*\[\(.*\)\]$/\1/p')
echo "$bin needs:" $needed
if ! echo "$needed" | grep -qx 'libGL\.so\.1'; then
    echo "FAIL: $bin does not need libGL.so.1" >&2
    exit 1
fi
if extra=$(echo "$needed" | grep -E '^lib(OpenGL|GLX|GLU)\.so'); then
    echo "FAIL: $bin needs" $extra "-- OpenGL must come from libGL.so.1 alone" >&2
    exit 1
fi
echo "LINUX_LIBS_OK"
