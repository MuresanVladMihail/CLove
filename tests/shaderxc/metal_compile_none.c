/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
/* No Metal off Apple: the translation is still checked, the MSL is not. */
#include "metal_compile.h"

bool metal_compile(char const *msl, bool *skipped, char *err, size_t errlen) {
    (void)msl;
    (void)err;
    (void)errlen;
    *skipped = true;
    return true;
}
