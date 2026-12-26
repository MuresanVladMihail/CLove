/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include "store_pretend.h"

#include <stdio.h>

#include "../3rdparty/SDL3/include/SDL3/SDL.h"
#include "../include/utils.h"
#include "store.h"

typedef enum {
    MODE_OK,
    MODE_OWNED,
    MODE_RESTORE,
    MODE_CANCEL,
    MODE_PENDING,
    MODE_REFUND,
    MODE_FAIL,
    MODE_OFFLINE,
    MODE_COUNT,
    MODE_NONE
} Mode;

static const char *const mode_names[MODE_COUNT] = {
    [MODE_OK] = "ok",         [MODE_OWNED] = "owned",     [MODE_RESTORE] = "restore",
    [MODE_CANCEL] = "cancel", [MODE_PENDING] = "pending", [MODE_REFUND] = "refund",
    [MODE_FAIL] = "fail",     [MODE_OFFLINE] = "offline",
};

enum {
    ANSWER_MS = 300, /* the store's answer */
    LATER_MS = 1500  /* the parent's approval, the refund */
};

/* What is still to come. A game has at most one purchase or restore running,
 * and loads its products now and then. */
static struct {
    Uint64 load_at;
    Uint64 restore_at;
    Uint64 buy_at;
    Uint64 later_at;
    char buy_id[STORE_ID_SIZE];
    char later_id[STORE_ID_SIZE];
    char ids[STORE_PRODUCT_COUNT][STORE_ID_SIZE];
    int id_count;
} due;

static Mode read_mode(void) {
#if defined(CLOVE_IOS) && !TARGET_OS_SIMULATOR
    return MODE_NONE;
#else
    const char *name = SDL_getenv("CLOVE_STORE");
    if (!name || !*name) {
        return MODE_NONE;
    }
    for (int i = 0; i < MODE_COUNT; i++) {
        if (SDL_strcmp(name, mode_names[i]) == 0) {
            printf("CLove store: pretending (CLOVE_STORE=%s), nothing is paid\n", name);
            return (Mode)i;
        }
    }
    printf("CLove store: CLOVE_STORE=%s is not a mode (src/platform/store_pretend.h)\n", name);
    return MODE_NONE;
#endif
}

static Mode current_mode(void) {
    static Mode mode = MODE_COUNT; /* not read yet */
    if (mode == MODE_COUNT) {
        mode = read_mode();
    }
    return mode;
}

bool store_pretending(void) { return current_mode() != MODE_NONE; }

static void remember_id(const char *id) {
    for (int i = 0; i < due.id_count; i++) {
        if (SDL_strcmp(due.ids[i], id) == 0) {
            return;
        }
    }
    if (due.id_count < STORE_PRODUCT_COUNT) {
        SDL_strlcpy(due.ids[due.id_count++], id, STORE_ID_SIZE);
    }
}

void store_pretendLoad(const char *const *ids, int count) {
    for (int i = 0; i < count; i++) {
        remember_id(ids[i]);
    }
    due.load_at = SDL_GetTicks() + ANSWER_MS;
}

void store_pretendBuy(const char *id) {
    SDL_strlcpy(due.buy_id, id, sizeof(due.buy_id));
    due.buy_at = SDL_GetTicks() + ANSWER_MS;
}

void store_pretendRestore(void) { due.restore_at = SDL_GetTicks() + ANSWER_MS; }

/* True once, when the moment has come. */
static bool is_due(Uint64 *at) {
    if (*at == 0 || SDL_GetTicks() < *at) {
        return false;
    }
    *at = 0;
    return true;
}

static void own_all(void) {
    for (int i = 0; i < due.id_count; i++) {
        store_deliverOwned(due.ids[i], true, STORE_RESTORED);
    }
}

static void answer_load(Mode mode) {
    if (mode == MODE_OWNED) {
        own_all();
    }
    if (mode == MODE_OFFLINE) {
        store_deliver(STORE_NO_PRODUCTS, NULL, STORE_REASON_NETWORK);
        return;
    }
    for (int i = 0; i < due.id_count; i++) {
        char name[STORE_TEXT_SIZE];
        SDL_snprintf(name, sizeof(name), "Test %s", due.ids[i]);
        store_deliverProduct(due.ids[i], name, "Pretend product", "TEST 9.99");
    }
    store_deliver(STORE_PRODUCTS, NULL, STORE_REASON_NONE);
}

static void answer_buy(Mode mode) {
    switch (mode) {
    case MODE_CANCEL:
        store_deliver(STORE_CANCELLED, due.buy_id, STORE_REASON_NONE);
        return;
    case MODE_FAIL:
        store_deliver(STORE_FAILED, due.buy_id, STORE_REASON_OTHER);
        return;
    case MODE_PENDING:
        store_deliver(STORE_PENDING, due.buy_id, STORE_REASON_NONE);
        break;
    default:
        store_deliver(STORE_PURCHASED, due.buy_id, STORE_REASON_NONE);
        break;
    }
    if (mode == MODE_PENDING || mode == MODE_REFUND) {
        SDL_strlcpy(due.later_id, due.buy_id, sizeof(due.later_id));
        due.later_at = SDL_GetTicks() + LATER_MS;
    }
}

static void answer_restore(Mode mode) {
    if (mode == MODE_OFFLINE || mode == MODE_FAIL) {
        store_deliver(STORE_FAILED, NULL,
                      mode == MODE_OFFLINE ? STORE_REASON_NETWORK : STORE_REASON_OTHER);
        return;
    }
    if (mode == MODE_RESTORE) {
        own_all();
    }
    store_deliver(STORE_RESTORED, NULL, STORE_REASON_NONE);
}

void store_pretendStep(void) {
    Mode mode = current_mode();
    if (is_due(&due.load_at)) {
        answer_load(mode);
    }
    if (is_due(&due.buy_at)) {
        answer_buy(mode);
    }
    if (is_due(&due.restore_at)) {
        answer_restore(mode);
    }
    if (is_due(&due.later_at)) {
        bool approved = mode == MODE_PENDING;
        store_deliverOwned(due.later_id, approved, approved ? STORE_PURCHASED : STORE_REVOKED);
    }
}
