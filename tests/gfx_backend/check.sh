#!/bin/sh
# Compiles the graphics backend interface (src/graphics/backend/backend.h)
# with every warning an error, and builds and runs the registry's test
# (registry.c: fake members, no window, no GPU), so it is safe anywhere.
# tools/check.sh and the golden CI job run it.
#
#   - as strict C99, through tests/gfx_backend/header_c99.c, which fills the
#     function table positionally and pins the layouts, with every C compiler
#     found among $CC, cc, gcc and clang (at least one must exist);
#   - as C++11, the header alone, with every C++ compiler found among $CXX,
#     c++, g++ and clang++ (shaderxc's libraries are C++);
#   - as Objective-C with ARC, the header alone, with clang, as the Metal
#     backend's one file, src/graphics/backend/metal/metal_backend.m,
#     includes it (off macOS clang needs -fobjc-runtime=macosx to accept
#     -fobjc-arc).
set -eu
here=$(cd "$(dirname "$0")" && pwd)
backend_dir=$(cd "$here/../../src/graphics/backend" && pwd)
out=$(mktemp -d "${TMPDIR:-/tmp}/clove-gfx-header.XXXXXX")
trap 'rm -rf "$out"' EXIT
strict="-pedantic-errors -Wall -Wextra -Werror"

# Prints the path of each compiler in the list that exists, once each.
found() {
    seen=""
    for compiler in "$@"; do
        [ -n "$compiler" ] || continue
        command -v "$compiler" > /dev/null 2>&1 || continue
        path=$(command -v "$compiler")
        case " $seen " in *" $path "*) continue ;; esac
        seen="$seen $path"
        echo "$path"
    done
}

c_compilers=$(found "${CC:-}" cc gcc clang)
[ -n "$c_compilers" ] || { echo "gfx_backend: no C compiler found" >&2; exit 1; }
for compiler in $c_compilers; do
    # shellcheck disable=SC2086 # $strict is a list of options
    "$compiler" -std=c99 $strict -Wmissing-field-initializers \
        -c "$here/header_c99.c" -o "$out/header_c99.o"
    echo "gfx_backend: backend.h is valid C99 ($compiler)"
done

# The registry's selection (src/graphics/backend/backend.c) with two fake
# members, built and run: no window, no GPU.
for compiler in $c_compilers; do
    # shellcheck disable=SC2086
    "$compiler" -std=c99 $strict -I"$backend_dir" "$here/registry.c" -o "$out/registry"
    "$out/registry" > "$out/registry.log" || { cat "$out/registry.log"; exit 1; }
    echo "gfx_backend: the registry selects as docs §3 says ($compiler)"
done

# The header-only checks feed one #include line to the compiler on stdin.
# They run inside the header's folder and name it relatively: a path written
# into stdin is never translated, so MSYS2's /d/a/... would reach a native
# Windows compiler unchanged and not be found.
header_only() {
    (cd "$backend_dir" && printf '#include "backend.h"\n' | "$@" -I. -fsyntax-only -)
}

for compiler in $(found "${CXX:-}" c++ g++ clang++); do
    # shellcheck disable=SC2086
    header_only "$compiler" -x c++ -std=c++11 $strict
    echo "gfx_backend: backend.h is valid C++11 ($compiler)"
done

for compiler in $(found clang); do
    runtime=""
    [ "$(uname -s)" = Darwin ] || runtime="-fobjc-runtime=macosx"
    # shellcheck disable=SC2086
    header_only "$compiler" -x objective-c -fobjc-arc $runtime $strict
    echo "gfx_backend: backend.h is valid Objective-C with ARC ($compiler)"
done
