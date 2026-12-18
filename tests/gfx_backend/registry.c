/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* The registry's selection (src/graphics/backend/backend.c, docs §3) with
 * two fake members, "first" and "second": order, CLOVE_GFX, no fallback
 * when it is set, an unknown name, a second start, stop. No window and no
 * GPU: tests/gfx_backend/check.sh builds and runs it with every C compiler
 * it finds. Prints REGISTRY_TEST_OK when every check passed. */
#define _POSIX_C_SOURCE 200112L /* setenv, unsetenv */

#include <stdio.h>
#include <stdlib.h>

#include "backend.h"

/* What each fake does when called, and what it was asked. */
typedef struct {
    bool starts;
    int inits;
    int shutdowns;
} fake;

static fake first_fake;
static fake second_fake;

static bool first_init(const clove_gfx_init_desc *desc, struct SDL_Window **window) {
    (void)desc;
    (void)window;
    first_fake.inits++;
    return first_fake.starts;
}

static bool second_init(const clove_gfx_init_desc *desc, struct SDL_Window **window) {
    (void)desc;
    (void)window;
    second_fake.inits++;
    return second_fake.starts;
}

static void first_shutdown(void) { first_fake.shutdowns++; }
static void second_shutdown(void) { second_fake.shutdowns++; }

/* Only the name, init and shutdown: the registry calls nothing else. */
static const clove_gfx_backend FIRST = {
    .name = "first", .init = first_init, .shutdown = first_shutdown};
static const clove_gfx_backend SECOND = {
    .name = "second", .init = second_init, .shutdown = second_shutdown};
static const clove_gfx_backend *const FAKES[] = {&FIRST, &SECOND, NULL};

#define CLOVE_GFX_REGISTRY FAKES
#include "backend.c"

static int failures;

static void check(bool ok, const char *what) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failures += !ok;
}

static void want(const char *name) {
#ifdef _WIN32
    _putenv_s("CLOVE_GFX", name ? name : "");
#else
    if (name) {
        setenv("CLOVE_GFX", name, 1);
    } else {
        unsetenv("CLOVE_GFX");
    }
#endif
}

/* Both fakes reset; whether each starts. */
static void reset(bool first_starts, bool second_starts) {
    first_fake = (fake){first_starts, 0, 0};
    second_fake = (fake){second_starts, 0, 0};
}

static bool start(void) {
    clove_gfx_init_desc desc = {0};
    struct SDL_Window *window = NULL;
    return clove_gfx_start(&desc, &window);
}

static void test_order(void) {
    reset(false, true);
    want(NULL);
    bool started = start();
    check(started && clove_gfx == &SECOND, "the first member that starts is kept");
    check(first_fake.inits == 1 && second_fake.inits == 1, "members are tried in order");
    check(!start(), "a second start is refused");
    clove_gfx_stop();
    check(clove_gfx == NULL && second_fake.shutdowns == 1 && first_fake.shutdowns == 0,
          "stop shuts the running member down, once");
    clove_gfx_stop();
    check(second_fake.shutdowns == 1, "a second stop does nothing");
}

static void test_wanted(void) {
    reset(true, true);
    want("second");
    check(start() && clove_gfx == &SECOND && first_fake.inits == 0,
          "CLOVE_GFX tries only the member it names");
    clove_gfx_stop();
    reset(true, false);
    check(!start() && clove_gfx == NULL && first_fake.inits == 0,
          "CLOVE_GFX: no fallback when that member cannot start");
    reset(true, true);
    want("vulkan");
    check(!start() && first_fake.inits + second_fake.inits == 0,
          "an unknown CLOVE_GFX starts nothing");
    want("");
    check(start() && clove_gfx == &FIRST, "an empty CLOVE_GFX is unset");
    clove_gfx_stop();
}

static void test_none(void) {
    reset(false, false);
    want(NULL);
    check(!start() && clove_gfx == NULL && first_fake.inits == 1 && second_fake.inits == 1,
          "no member starts: false, every member tried");
}

int main(void) {
    test_order();
    test_wanted();
    test_none();
    want(NULL);
    printf("%s\n", failures ? "REGISTRY_TEST_FAIL" : "REGISTRY_TEST_OK");
    return failures ? 1 : 0;
}
