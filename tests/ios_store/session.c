/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
/* Sets Xcode's local store up before the engine starts (session.swift). */
void store_test_begin(void);

__attribute__((constructor)) static void begin(void) { store_test_begin(); }
