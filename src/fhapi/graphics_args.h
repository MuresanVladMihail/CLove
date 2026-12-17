/*
#   clove
#
#   Copyright (C) 2019-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include <float.h>
#include <limits.h>
#include <math.h>

#include "../3rdparty/FH/src/value.h"

static inline bool graphics_isFloat(struct fh_value *value) {
    return fh_is_number(value) && fabs(fh_get_number(value)) <= FLT_MAX;
}

static inline bool graphics_isIntegerInRange(struct fh_value *value, int min, int max) {
    if (!fh_is_number(value))
        return false;
    double number = fh_get_number(value);
    return number >= min && number <= max && trunc(number) == number;
}

static inline bool graphics_isBatchSize(struct fh_value *value) {
    // Each quad contributes six indices to a signed GLsizei draw count.
    return graphics_isIntegerInRange(value, 1, INT_MAX / 6);
}
