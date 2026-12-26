/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
/* love.store's state, shared by the real store and the pretend one: which
 * products the game asked for, what is owned, and the events on their way to
 * the script. StoreKit answers on threads of its own, so everything here is
 * behind one lock, and the script hears of it from the game loop. */
#include "store.h"

#include "../3rdparty/SDL3/include/SDL3/SDL.h"
#include "../include/utils.h"
#include "store_pretend.h"

#ifdef CLOVE_IOS
#define STORE_REAL 1
/* store_ios.swift */
void store_iosLoad(const char *const *ids, int count);
void store_iosBuy(const char *id);
void store_iosRestore(void);
#else
#define STORE_REAL 0
static void store_iosLoad(const char *const *ids, int count) {
    (void)ids;
    (void)count;
}
static void store_iosBuy(const char *id) { (void)id; }
static void store_iosRestore(void) {}
#endif

enum { EVENT_COUNT = 64 };

typedef struct {
    store_Product product;
    bool loaded; /* name and price are here */
    bool owned;
} Entry;

typedef enum { IDLE, BUYING, RESTORING } Request;

static struct {
    SDL_Mutex *lock; /* made by the first store_load(), before any answer */
    Entry entries[STORE_PRODUCT_COUNT];
    int entry_count;
    store_Event events[EVENT_COUNT]; /* a ring */
    int event_first;
    int event_count;
    Request request;
    char buying[STORE_ID_SIZE];
} store;

/* ---- under the lock ---- */

static Entry *find_entry(const char *id) {
    for (int i = 0; i < store.entry_count; i++) {
        if (SDL_strcmp(store.entries[i].product.id, id) == 0) {
            return &store.entries[i];
        }
    }
    return NULL;
}

static bool add_entry(const char *id) {
    if (find_entry(id)) {
        return true;
    }
    if (store.entry_count == STORE_PRODUCT_COUNT) {
        return false;
    }
    Entry *entry = &store.entries[store.entry_count++];
    SDL_strlcpy(entry->product.id, id, sizeof(entry->product.id));
    return true;
}

/* A full ring drops its oldest: isOwned() is right whatever the script heard. */
static void push_event(store_Kind kind, const char *id, store_Reason reason) {
    if (store.event_count == EVENT_COUNT) {
        store.event_first = (store.event_first + 1) % EVENT_COUNT;
        store.event_count--;
    }
    store_Event *event = &store.events[(store.event_first + store.event_count) % EVENT_COUNT];
    store.event_count++;
    event->kind = kind;
    event->reason = reason;
    SDL_strlcpy(event->id, id ? id : "", sizeof(event->id));
}

/* Whether the running request will end with an event that covers this one. */
static bool request_covers(const char *id) {
    return store.request == RESTORING ||
           (store.request == BUYING && SDL_strcmp(store.buying, id) == 0);
}

static bool ends_request(store_Kind kind) {
    return kind != STORE_PRODUCTS && kind != STORE_NO_PRODUCTS;
}

/* Claims the one place for a purchase or a restore. */
static bool begin(Request request, const char *id) {
    SDL_LockMutex(store.lock);
    bool free_now = store.request == IDLE;
    if (free_now && request == BUYING) {
        Entry *entry = find_entry(id);
        free_now = entry && entry->loaded && !entry->owned;
    }
    if (free_now) {
        store.request = request;
        SDL_strlcpy(store.buying, id, sizeof(store.buying));
    }
    SDL_UnlockMutex(store.lock);
    return free_now;
}

/* ---- the game's side ---- */

bool store_isAvailable(void) { return STORE_REAL || store_pretending(); }

bool store_load(const char *const *ids, int count) {
    if (!store_isAvailable()) {
        return false;
    }
    if (!store.lock) {
        store.lock = SDL_CreateMutex();
    }
    bool room = true;
    SDL_LockMutex(store.lock);
    for (int i = 0; i < count; i++) {
        room = add_entry(ids[i]) && room;
    }
    SDL_UnlockMutex(store.lock);
    if (!room) {
        return false;
    }
    if (store_pretending()) {
        store_pretendLoad(ids, count);
    } else {
        store_iosLoad(ids, count);
    }
    return true;
}

bool store_getProduct(const char *id, store_Product *product) {
    if (!store.lock) {
        return false;
    }
    SDL_LockMutex(store.lock);
    Entry *entry = find_entry(id);
    bool found = entry && entry->loaded;
    if (found) {
        *product = entry->product;
    }
    SDL_UnlockMutex(store.lock);
    return found;
}

bool store_buy(const char *id) {
    if (!store.lock || !begin(BUYING, id)) {
        return false;
    }
    if (store_pretending()) {
        store_pretendBuy(id);
    } else {
        store_iosBuy(id);
    }
    return true;
}

bool store_restore(void) {
    if (!store.lock || !begin(RESTORING, "")) {
        return false;
    }
    if (store_pretending()) {
        store_pretendRestore();
    } else {
        store_iosRestore();
    }
    return true;
}

bool store_isBusy(void) {
    if (!store.lock) {
        return false;
    }
    SDL_LockMutex(store.lock);
    bool busy = store.request != IDLE;
    SDL_UnlockMutex(store.lock);
    return busy;
}

bool store_isOwned(const char *id) {
    if (!store.lock) {
        return false;
    }
    SDL_LockMutex(store.lock);
    Entry *entry = find_entry(id);
    bool owned = entry && entry->owned;
    SDL_UnlockMutex(store.lock);
    return owned;
}

bool store_nextEvent(store_Event *event) {
    if (!store.lock) {
        return false;
    }
    if (store_pretending()) {
        store_pretendStep();
    }
    SDL_LockMutex(store.lock);
    bool some = store.event_count > 0;
    if (some) {
        *event = store.events[store.event_first];
        store.event_first = (store.event_first + 1) % EVENT_COUNT;
        store.event_count--;
    }
    SDL_UnlockMutex(store.lock);
    return some;
}

/* ---- the store's side ---- */

void store_deliverProduct(const char *id, const char *name, const char *description,
                          const char *price) {
    SDL_LockMutex(store.lock);
    Entry *entry = find_entry(id);
    if (entry) {
        store_Product *product = &entry->product;
        SDL_utf8strlcpy(product->name, name, sizeof(product->name));
        SDL_utf8strlcpy(product->description, description, sizeof(product->description));
        SDL_utf8strlcpy(product->price, price, sizeof(product->price));
        entry->loaded = true;
    }
    SDL_UnlockMutex(store.lock);
}

void store_deliverRemembered(const char *id) {
    SDL_LockMutex(store.lock);
    Entry *entry = find_entry(id);
    if (entry) {
        entry->owned = true;
    }
    SDL_UnlockMutex(store.lock);
}

void store_deliverOwned(const char *id, bool owned, store_Kind kind) {
    SDL_LockMutex(store.lock);
    Entry *entry = find_entry(id);
    if (entry && entry->owned != owned) {
        entry->owned = owned;
        if (!request_covers(id)) {
            push_event(kind, id, STORE_REASON_NONE);
        }
    }
    SDL_UnlockMutex(store.lock);
}

void store_deliver(store_Kind kind, const char *id, store_Reason reason) {
    SDL_LockMutex(store.lock);
    if (ends_request(kind)) {
        store.request = IDLE;
    }
    Entry *entry = kind == STORE_PURCHASED && id ? find_entry(id) : NULL;
    if (entry) {
        entry->owned = true;
    }
    push_event(kind, id, reason);
    SDL_UnlockMutex(store.lock);
}
