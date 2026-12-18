/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include "3rdparty/SDL3/include/SDL3/SDL.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "include/utils.h"
#include "include/mouse.h"

#ifdef USE_LUA
#include "luaapi/mouse.h"
#endif
#ifdef USE_FH
#include "fhapi/mouse.h"
#endif

extern SDL_Window* graphics_getWindow(void);
extern bool graphics_isHidden(void);

static struct {
    int x, y;
    int dx, dy;
    int visible;
    int wheel;
    Uint32 buttons;
} moduleData;

void mouse_setButton(int button) {
    moduleData.buttons = 0;
    mouse_updateButton(button, true);
}

void mouse_updateButton(int button, bool pressed) {
    if (button < 1 || button > 32) return;
    Uint32 mask = 1u << (button - 1);
    if (pressed) moduleData.buttons |= mask;
    else moduleData.buttons &= ~mask;
}

const char *mouse_button_to_str(int x) {
    switch (x) {
        case SDL_BUTTON_LEFT:
            return "l";
        case SDL_BUTTON_RIGHT:
            return "r";
        case SDL_BUTTON_MIDDLE:
            return "m";
        case SDL_EVENT_MOUSE_BUTTON_UP:
            return "wu";
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            return "wd";
        case SDL_BUTTON_X1:
            return "x1";
        case SDL_BUTTON_X2:
            return "x2";
    }
    return "?";
}

static int buttonEnum(const char *str) {
    int res = 0;
    if (strcmp (str, "l") == 0)
        res = SDL_BUTTON_LEFT;
    else if (strcmp (str, "r") == 0)
        res = SDL_BUTTON_RIGHT;
    else if (strcmp (str, "m") == 0)
        res = SDL_BUTTON_MIDDLE;
    else if (strcmp (str, "x1") == 0)
        res = SDL_BUTTON_X1;
    else if (strcmp (str, "x2") == 0)
        res = SDL_BUTTON_X2;
    return res;
}

void mouse_mousewheel(int y) {
    moduleData.wheel = y;
#ifdef USE_LUA
    l_mouse_wheelmoved(moduleData.wheel);
#endif
#ifdef USE_FH
    fh_mouse_wheelmoved(moduleData.wheel);
#endif
}

int mouse_getwheel() {
    return moduleData.wheel;
}

void mouse_mousemoved(int x, int y) {
    if(moduleData.x == x && moduleData.y == y) {
        return;
    }

    moduleData.dx = x - moduleData.x;
    moduleData.dy = y - moduleData.y;
    moduleData.x = x;
    moduleData.y = y;
}

void mouse_mousepressed(int x, int y, int button) { mouse_mousepressedFrom(x, y, button, false); }

/* istouch: SDL made this press up from a finger (event.button.which ==
 * SDL_TOUCH_MOUSEID). The FH callback passes it on as m[3], so a game that
 * handles love_touchpressed itself can skip the mouse copy of the same tap. */
void mouse_mousepressedFrom(int x, int y, int button, bool istouch) {
    (void)istouch; /* only the FH callbacks carry it */
    if (button == SDL_EVENT_MOUSE_BUTTON_UP || button == SDL_EVENT_MOUSE_BUTTON_DOWN) {
#ifdef USE_LUA
        l_mouse_pressed(moduleData.x, moduleData.y, button);
#endif
#ifdef USE_FH
        fh_mouse_pressed(moduleData.x, moduleData.y, button, istouch);
#endif
        mouse_mousemoved(moduleData.x, moduleData.y);
    } else {
#ifdef USE_LUA
        l_mouse_pressed(x, y, button);
#endif
#ifdef USE_FH
        fh_mouse_pressed(x, y, button, istouch);
#endif
        mouse_mousemoved(x, y);
    }
}

void mouse_mousereleased(int x, int y, int button) { mouse_mousereleasedFrom(x, y, button, false); }

void mouse_mousereleasedFrom(int x, int y, int button, bool istouch) {
    (void)istouch; /* only the FH callbacks carry it */
    mouse_mousemoved(x, y);
#ifdef USE_LUA
    l_mouse_released(x, y, button);
#endif
#ifdef USE_FH
    fh_mouse_released(x, y, button, istouch);
#endif
}

void mouse_getPosition(int *x, int *y) {
    *x = moduleData.x;
    *y = moduleData.y;
}

bool mouse_isButtonName(const char *str) {
    return buttonEnum(str) != 0;
}

int mouse_isDown(const char *str) {
    int x = buttonEnum(str);
    return x && (moduleData.buttons & (1u << (x - 1))) ? x : 0;
}

int mouse_isVisible(void) {
    return moduleData.visible;
}

int mouse_getX(void) {
    return moduleData.x;
}

int mouse_getY(void) {
    return moduleData.y;
}

/* SDL moves the real pointer, even for a window that is not on screen: on
 * macOS it warps the pointer of whoever is at the computer. So a hidden window
 * (CLOVE_HIDDEN=1) gets only the motion event a warp sends: the game and the
 * built-in UI see the move when they would on screen, with the next events,
 * and the pointer on the desktop stays where it was. */
static void warp(int x, int y) {
    SDL_Window *window = graphics_getWindow();
    if (!graphics_isHidden()) {
        SDL_WarpMouseInWindow(window, x, y);
        return;
    }
    SDL_Event event;
    SDL_zero(event);
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.windowID = SDL_GetWindowID(window);
    event.motion.state = moduleData.buttons;
    event.motion.x = (float)x;
    event.motion.y = (float)y;
    event.motion.xrel = (float)(x - moduleData.x);
    event.motion.yrel = (float)(y - moduleData.y);
    SDL_PushEvent(&event);
}

void mouse_setPosition(int x, int y) { warp(x, y); }

void mouse_setVisible(int b) {
    moduleData.visible = !!b;
    /* SDL3 split the old tri-state SDL_ShowCursor() into two calls. */
    if (b) { SDL_ShowCursor(); } else { SDL_HideCursor(); }
}

void mouse_setX(int x) { warp(x, moduleData.y); }

void mouse_setY(int y) { warp(moduleData.x, y); }
