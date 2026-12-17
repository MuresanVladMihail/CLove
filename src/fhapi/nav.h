/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include "../3rdparty/FH/src/fh.h"

/* 20 is FH_SCENE_MODEL in the optional 3D build (src/fhapi/namespace.c). */
#define FH_NAV_GRID  21
#define FH_NAV_GRAPH 22
#define FH_NAV_QUERY 23

void fh_nav_register(struct fh_program *prog);
