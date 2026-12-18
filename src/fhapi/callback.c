/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include "callback.h"

bool fh_callback_wanted(struct fh_program *prog, const char *name) {
    return prog && fh_running && fh_function_exists(prog, name);
}

int fh_callback_call(struct fh_program *prog, const char *name, struct fh_value *args, int n_args) {
    if (!fh_running) {
        return -1;
    }
    if (fh_call_function(prog, name, args, n_args, NULL) < 0) {
        /* An error in the script has stopped FH already; one in setting up
         * the call (a stack too deep, no memory) has not. The callbacks used
         * to set the error again from fh_get_error(), which renders into the
         * buffer that fh_set_error() then formats into: the message was
         * copied onto itself and reported wrapped, with its traceback twice. */
        fh_running = false;
        return -1;
    }
    return 0;
}
