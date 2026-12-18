/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include <stdbool.h>

void mouse_mousemoved(int x, int y);
int mouse_getwheel();
void mouse_mousewheel(int y);
void mouse_mousepressed(int x, int y, int button);
void mouse_mousereleased(int x, int y, int button);
/* The same, saying whether SDL synthesized the event from a finger
 * (SDL_TOUCH_MOUSEID); the two above pass false. */
void mouse_mousepressedFrom(int x, int y, int button, bool istouch);
void mouse_mousereleasedFrom(int x, int y, int button, bool istouch);
bool mouse_isButtonName(const char *str);
int mouse_isDown(const char *str);
int mouse_isVisible(void);
void mouse_getPosition(int *x, int *y);
int mouse_getX(void);
int mouse_getY(void);
void mouse_setPosition(int x, int y);
void mouse_setVisible(int b);
void mouse_setX(int x);
void mouse_setY(int y);
void mouse_setButton(int button);
void mouse_updateButton(int button, bool pressed);
const char *mouse_button_to_str(int x);

