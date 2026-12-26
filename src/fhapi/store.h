/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include "../3rdparty/FH/src/fh.h"

void fh_store_register(struct fh_program *prog);

/* Hands the script what the store had to say since the last frame:
 * love_store(e), from the game loop. */
void fh_store_dispatch(void);
