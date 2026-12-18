#!/bin/sh
# Compiles the draft graphics backend interface (src/graphics/backend/backend.h)
# as strict C99, with every warning an error, through tests/gfx_backend/
# header_c99.c. Compile only: nothing is linked or run, so it is safe
# anywhere. Every C compiler found among $CC, cc, gcc and clang is tried, and
# at least one must exist. tools/check.sh and the golden CI job run it.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
out=$(mktemp -d "${TMPDIR:-/tmp}/clove-gfx-header.XXXXXX")
trap 'rm -rf "$out"' EXIT

tried=""
for compiler in "${CC:-}" cc gcc clang; do
    [ -n "$compiler" ] || continue
    command -v "$compiler" > /dev/null 2>&1 || continue
    path=$(command -v "$compiler")
    case " $tried " in *" $path "*) continue ;; esac
    tried="$tried $path"
    "$compiler" -std=c99 -pedantic-errors -Wall -Wextra -Werror -Wmissing-field-initializers \
        -c "$here/header_c99.c" -o "$out/header_c99.o"
    echo "gfx_backend: backend.h is valid C99 ($compiler)"
done
[ -n "$tried" ] || { echo "gfx_backend: no C compiler found" >&2; exit 1; }
