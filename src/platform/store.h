/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include <stdbool.h>

/* love.store: one-time purchases ("unlock the whole game"), docs/IOS_PORT.md
 * 2.16.
 *
 * On iOS the store is the App Store, through StoreKit 2 (store_ios.swift).
 * Everywhere else there is none: store_isAvailable() is false, every request
 * answers false, nothing is owned and no event comes. CLOVE_STORE=<mode> in
 * the environment is a pretend store on every platform but a real iPhone or
 * iPad (store_pretend.h), to build and test a game's shop without Apple.
 *
 * Only non-consumable products: bought once, owned for good.
 *
 * This file is also the Swift side's bridging header, so it includes nothing
 * of the engine. */

enum {
    STORE_ID_SIZE = 128, /* Apple allows 100 characters */
    STORE_TEXT_SIZE = 256,
    STORE_PRICE_SIZE = 64,
    STORE_PRODUCT_COUNT = 32
};

typedef enum {
    STORE_PRODUCTS,    /* names and prices arrived */
    STORE_NO_PRODUCTS, /* the store could not be asked, or knows none of them */
    STORE_PURCHASED,   /* paid; also later, once a parent approved */
    STORE_CANCELLED,   /* the player closed Apple's window */
    STORE_PENDING,     /* waits for approval (Ask to Buy) or the bank */
    STORE_FAILED,      /* nothing was bought or restored */
    STORE_RESTORED,    /* an earlier purchase was found, or restore() is done */
    STORE_REVOKED,     /* refunded, or no longer shared by the family */
    STORE_KIND_COUNT
} store_Kind;

typedef enum {
    STORE_REASON_NONE,
    STORE_REASON_NETWORK,     /* no connection */
    STORE_REASON_NOT_ALLOWED, /* purchases are switched off on this device */
    STORE_REASON_NO_PRODUCT,  /* the store does not sell it (here) */
    STORE_REASON_UNVERIFIED,  /* the receipt's signature is not Apple's */
    STORE_REASON_OTHER,
    STORE_REASON_COUNT
} store_Reason;

typedef struct {
    store_Kind kind;
    store_Reason reason;
    char id[STORE_ID_SIZE]; /* "" when it is not about one product */
} store_Event;

typedef struct {
    char id[STORE_ID_SIZE];
    char name[STORE_TEXT_SIZE]; /* in the player's language */
    char description[STORE_TEXT_SIZE];
    char price[STORE_PRICE_SIZE]; /* with the currency, ready to show */
} store_Product;

/* ---- the game's side; main thread ---- */

/* Whether this platform has a store at all. True also where the player may
 * not buy (parental controls): the game stays locked there. */
bool store_isAvailable(void);
/* Starts listening for purchases, looks up what is owned and asks for names
 * and prices. Ends in STORE_PRODUCTS or STORE_NO_PRODUCTS. False: no store,
 * or more than STORE_PRODUCT_COUNT products in all. */
bool store_load(const char *const *ids, int count);
bool store_getProduct(const char *id, store_Product *product);
/* Each ends in exactly one event. False: no store, no such product loaded,
 * already owned, or another purchase or restore is running. */
bool store_buy(const char *id);
bool store_restore(void);
bool store_isBusy(void);
bool store_isOwned(const char *id);
/* The next event, oldest first; once a frame, until false. */
bool store_nextEvent(store_Event *event);

/* ---- the store's side (store_ios.swift, store_pretend.c); any thread ---- */

void store_deliverProduct(const char *id, const char *name, const char *description,
                          const char *price);
/* What is owned, found out without the game asking. The event is sent only
 * when this changes something and no purchase or restore is about to say so. */
void store_deliverOwned(const char *id, bool owned, store_Kind kind);
/* The same before anything was asked: no event. */
void store_deliverRemembered(const char *id);
/* The end of a request. */
void store_deliver(store_Kind kind, const char *id, store_Reason reason);
