/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
#
#   ALTERED SOURCE: this file is a C99 port of LOVE's random number generator
#   (src/modules/math/RandomGenerator.h, https://love2d.org), modified for CLove: rewritten from C++
#   into C, with CLove's naming and types. It is derived from LOVE, so the
#   LOVE notice below is kept as LOVE's zlib license requires. See
#   licenses/LOVE.
*/
/**
 * Copyright (c) 2006-2026 LOVE Development Team
 *
 * This software is provided 'as-is', without any express or implied
 * warranty.  In no event will the authors be held liable for any damages
 * arising from the use of this software.
 *
 * Permission is granted to anyone to use this software for any purpose,
 * including commercial applications, and to alter it and redistribute it
 * freely, subject to the following restrictions:
 *
 * 1. The origin of this software must not be misrepresented; you must not
 *    claim that you wrote the original software. If you use this software
 *    in a product, an acknowledgment in the product documentation would be
 *    appreciated but is not required.
 * 2. Altered source versions must be plainly marked as such, and must not be
 *    misrepresented as being the original software.
 * 3. This notice may not be removed or altered from any source distribution.
 **/
#pragma once

#include <stdint.h>
#include "vector.h"
#include "utils.h"

#define RANDOMGENERATOR_STATE_STR_SZ (19)

typedef union {
  uint64_t b64;
  struct {
    uint32_t low;
    uint32_t high;
  } b32;
} RandomGenerator_Seed;

typedef struct {
  RandomGenerator_Seed seed;
  RandomGenerator_Seed state;
  double lastRandomNormal;
} RandomGenerator;


void RandomGenerator_init(RandomGenerator *r);
void RandomGenerator_setSeed(RandomGenerator *r, RandomGenerator_Seed s);
RandomGenerator_Seed RandomGenerator_getSeed(RandomGenerator *r);
void RandomGenerator_getState(RandomGenerator *r, char *dst);
int RandomGenerator_setState(RandomGenerator *r, const char *src);
uint64_t RandomGenerator_rand(RandomGenerator *r);
double RandomGenerator_random(RandomGenerator *r);
double RandomGenerator_random1(RandomGenerator *r, double max);
double RandomGenerator_random2(RandomGenerator *r, double min, double max);
double RandomGenerator_randomNormal(RandomGenerator *r, double stddev);
double RandomGenerator_randomNormal2(RandomGenerator *r, double stddev, double mean);
