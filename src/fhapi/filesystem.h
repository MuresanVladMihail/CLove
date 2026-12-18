/*
#   clove
#
#   Copyright (C) 2019-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include "../3rdparty/FH/src/fh.h"

void fh_filesystem_register(struct fh_program *prog);

int fn_love_filesystem_saveDocument(struct fh_program *prog, struct fh_value *ret,
                                    struct fh_value *args, int n_args);
