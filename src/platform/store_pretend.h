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

/* The pretend store behind CLOVE_STORE=<mode>, for building a shop and for
 * tests. It sells whatever the game asks for, named "Test <id>" at "TEST
 * 9.99", answers after a moment as the App Store does, and forgets everything
 * when the game ends. The modes:
 *
 *     ok       a purchase succeeds; restore() finds nothing more
 *     owned    everything was bought before, load() finds it
 *     restore  everything was bought before, only restore() finds it
 *     cancel   the player closes the window
 *     pending  a parent has to approve, and does so a little later
 *     refund   a purchase succeeds and is refunded a little later
 *     fail     a purchase and a restore fail
 *     offline  there is no connection
 *
 * A real iPhone or iPad never has it: there it would be a way not to pay. */

bool store_pretending(void);
void store_pretendLoad(const char *const *ids, int count);
void store_pretendBuy(const char *id);
void store_pretendRestore(void);
/* Delivers what is due; once a frame. */
void store_pretendStep(void);
