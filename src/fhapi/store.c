/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
/* love.store: one-time purchases (src/platform/store.h).
 *
 *     love.store.isAvailable()   -> bool
 *     love.store.load(ids)       -> bool
 *     love.store.getProduct(id)  -> {id, name, description, price} or null
 *     love.store.buy(id)         -> bool
 *     love.store.restore()       -> bool
 *     love.store.isBusy()        -> bool
 *     love.store.isOwned(id)     -> bool
 *
 *     fn love_store(e)           e = {kind, id, reason}
 *
 * Where there is no store they answer false (null) and no event comes. A
 * wrong argument is an error on every platform, so a typo shows up on desktop
 * too. */

#include "store.h"

#include <string.h>

#include "../include/utils.h"
#include "../platform/store.h"
#include "callback.h"

#include "../3rdparty/FH/src/value.h"

static struct {
    struct fh_program *prog;
} moduleData;

static const char *const kind_names[STORE_KIND_COUNT] = {
    [STORE_PRODUCTS] = "products",   [STORE_NO_PRODUCTS] = "noproducts",
    [STORE_PURCHASED] = "purchased", [STORE_CANCELLED] = "cancelled",
    [STORE_PENDING] = "pending",     [STORE_FAILED] = "failed",
    [STORE_RESTORED] = "restored",   [STORE_REVOKED] = "revoked",
};

/* NULL is null in the script. */
static const char *const reason_names[STORE_REASON_COUNT] = {
    [STORE_REASON_NONE] = NULL,
    [STORE_REASON_NETWORK] = "network",
    [STORE_REASON_NOT_ALLOWED] = "notallowed",
    [STORE_REASON_NO_PRODUCT] = "noproduct",
    [STORE_REASON_UNVERIFIED] = "unverified",
    [STORE_REASON_OTHER] = "other",
};

static void put(struct fh_program *prog, struct fh_value *map, const char *key, const char *text) {
    struct fh_value k = fh_new_string(prog, key);
    struct fh_value v = text ? fh_new_string(prog, text) : fh_new_null();
    fh_add_map_entry(prog, map, &k, &v);
}

static int no_arguments(struct fh_program *prog, const char *name, int n_args) {
    if (n_args == 0) {
        return 0;
    }
    return fh_set_error(prog, "love.store.%s(): expected no arguments, got %d", name, n_args);
}

static bool is_id(const struct fh_value *value) {
    if (!fh_is_string(value)) {
        return false;
    }
    size_t length = strlen(fh_get_string(value));
    return length > 0 && length < STORE_ID_SIZE;
}

/* The one argument of most of them; NULL with the error set. */
static const char *one_id(struct fh_program *prog, const char *name, struct fh_value *args,
                          int n_args) {
    if (n_args == 1 && is_id(&args[0])) {
        return fh_get_string(&args[0]);
    }
    fh_set_error(prog,
                 "love.store.%s(): expected the product's id, a string of 1 to %d "
                 "characters",
                 name, STORE_ID_SIZE - 1);
    return NULL;
}

static int fn_love_store_isAvailable(struct fh_program *prog, struct fh_value *ret,
                                     struct fh_value *args, int n_args) {
    UNUSED(args);
    if (no_arguments(prog, "isAvailable", n_args) < 0) {
        return -1;
    }
    *ret = fh_new_bool(store_isAvailable());
    return 0;
}

static int fn_love_store_load(struct fh_program *prog, struct fh_value *ret, struct fh_value *args,
                              int n_args) {
    int count = n_args == 1 && fh_is_array(&args[0]) ? fh_get_array_len(&args[0]) : 0;
    if (count < 1 || count > STORE_PRODUCT_COUNT) {
        return fh_set_error(prog, "love.store.load(): expected an array of 1 to %d product ids",
                            STORE_PRODUCT_COUNT);
    }
    const char *ids[STORE_PRODUCT_COUNT];
    for (int i = 0; i < count; i++) {
        struct fh_value *item = fh_get_array_item(&args[0], (uint32_t)i);
        if (!item || !is_id(item)) {
            return fh_set_error(prog,
                                "love.store.load(): id %d is not a string of 1 to %d "
                                "characters",
                                i, STORE_ID_SIZE - 1);
        }
        ids[i] = fh_get_string(item);
    }
    *ret = fh_new_bool(store_load(ids, count));
    return 0;
}

static int fn_love_store_getProduct(struct fh_program *prog, struct fh_value *ret,
                                    struct fh_value *args, int n_args) {
    const char *id = one_id(prog, "getProduct", args, n_args);
    if (!id) {
        return -1;
    }
    store_Product product;
    if (!store_getProduct(id, &product)) {
        *ret = fh_new_null();
        return 0;
    }
    struct fh_value map = fh_new_map(prog);
    put(prog, &map, "id", product.id);
    put(prog, &map, "name", product.name);
    put(prog, &map, "description", product.description);
    put(prog, &map, "price", product.price);
    *ret = map;
    return 0;
}

static int fn_love_store_buy(struct fh_program *prog, struct fh_value *ret, struct fh_value *args,
                             int n_args) {
    const char *id = one_id(prog, "buy", args, n_args);
    if (!id) {
        return -1;
    }
    *ret = fh_new_bool(store_buy(id));
    return 0;
}

static int fn_love_store_restore(struct fh_program *prog, struct fh_value *ret,
                                 struct fh_value *args, int n_args) {
    UNUSED(args);
    if (no_arguments(prog, "restore", n_args) < 0) {
        return -1;
    }
    *ret = fh_new_bool(store_restore());
    return 0;
}

static int fn_love_store_isBusy(struct fh_program *prog, struct fh_value *ret,
                                struct fh_value *args, int n_args) {
    UNUSED(args);
    if (no_arguments(prog, "isBusy", n_args) < 0) {
        return -1;
    }
    *ret = fh_new_bool(store_isBusy());
    return 0;
}

static int fn_love_store_isOwned(struct fh_program *prog, struct fh_value *ret,
                                 struct fh_value *args, int n_args) {
    const char *id = one_id(prog, "isOwned", args, n_args);
    if (!id) {
        return -1;
    }
    *ret = fh_new_bool(store_isOwned(id));
    return 0;
}

void fh_store_dispatch(void) {
    struct fh_program *prog = moduleData.prog;
    store_Event event;
    while (store_nextEvent(&event)) {
        if (!fh_callback_wanted(prog, "love_store")) {
            continue;
        }
        struct fh_value map = fh_new_map(prog);
        put(prog, &map, "kind", kind_names[event.kind]);
        put(prog, &map, "id", event.id[0] ? event.id : NULL);
        put(prog, &map, "reason", reason_names[event.reason]);
        fh_callback_call(prog, "love_store", &map, 1);
    }
}

// clang-format off
#define DEF_FN(name) { #name, fn_##name }
// clang-format on
static const struct fh_named_c_func c_funcs[] = {
    DEF_FN(love_store_isAvailable), DEF_FN(love_store_load),    DEF_FN(love_store_getProduct),
    DEF_FN(love_store_buy),         DEF_FN(love_store_restore), DEF_FN(love_store_isBusy),
    DEF_FN(love_store_isOwned),
};

void fh_store_register(struct fh_program *prog) {
    moduleData.prog = prog;
    fh_add_c_funcs(prog, c_funcs, sizeof(c_funcs) / sizeof(c_funcs[0]));
}
