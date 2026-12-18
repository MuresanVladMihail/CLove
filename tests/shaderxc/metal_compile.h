/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once
#include <stdbool.h>
#include <stddef.h>

/* Compiles MSL with the machine's Metal device. Returns false with a message
 * when it does not compile; true when it compiles or when there is no Metal
 * here (then *skipped is set). */
bool metal_compile(char const *msl, bool *skipped, char *err, size_t errlen);
