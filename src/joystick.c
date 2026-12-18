/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include <math.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>

#include "include/utils.h"

#include "include/joystick.h"

#ifdef USE_LUA
#include "luaapi/joystick.h"
#endif

/* Every joystick that is connected, opened, in the order it was connected.
 * An id is SDL's instance id: it starts at 1 and is never reused, so a pad
 * that is unplugged and plugged back in comes back with a new one. */
static struct {
    joystick_Joystick *list;
    int count;
    int capacity;
} moduleData;

joystick_Joystick *joystick_get(SDL_JoystickID id) {
    for (int i = 0; i < moduleData.count; i++) {
        if (moduleData.list[i].id == id) {
            return &moduleData.list[i];
        }
    }
    return NULL;
}

static bool reserve_one(void) {
    if (moduleData.count < moduleData.capacity) {
        return true;
    }
    const int first_capacity = 4;
    int capacity = moduleData.capacity ? moduleData.capacity * 2 : first_capacity;
    joystick_Joystick *list = realloc(moduleData.list, sizeof(*list) * (size_t)capacity);
    if (!list) {
        return false;
    }
    moduleData.list = list;
    moduleData.capacity = capacity;
    return true;
}

/* SDL_EVENT_JOYSTICK_ADDED, and joystick_init() for what is already there.
 * A gamepad is opened as one too, so its buttons can be read by name. */
void joystick_added(SDL_JoystickID id) {
    if (joystick_get(id) || !reserve_one()) {
        return;
    }
    SDL_Joystick *joystick = SDL_OpenJoystick(id);
    if (!joystick) {
        clove_error("Joystick error: %s \n", SDL_GetError());
        return;
    }
    joystick_Joystick *js = &moduleData.list[moduleData.count++];
    js->joystick = joystick;
    js->id = id;
    js->controller = SDL_IsGamepad(id) ? SDL_OpenGamepad(id) : NULL;
}

void joystick_init() {
    /* true on success in SDL3; `!= 0` took the failure branch on success
     * and left the joystick subsystem looking broken when it was fine. */
    if (!SDL_InitSubSystem(SDL_INIT_JOYSTICK)) {
        clove_error("Joystick error %s \n", SDL_GetError());
        return;
    }

    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        clove_error("Joystick error %s \n", SDL_GetError());
        return;
    }
    /* The pads that are already plugged in, so that love_load sees them:
     * SDL queues an ADDED event for each of them too, but the engine reads
     * those only at the first frame's events, after love_load. That event
     * then finds the pad open. */
    int count = 0;
    SDL_JoystickID *ids = SDL_GetJoysticks(&count);
    for (int i = 0; ids && i < count; i++) {
        joystick_added(ids[i]);
    }
    SDL_free(ids);
}

static void close_stick(joystick_Joystick *js) {
    if (js->controller) {
        SDL_CloseGamepad(js->controller);
    }
    SDL_CloseJoystick(js->joystick);
}

// Close all devices when clove quits
void joystick_close() {
    for (int i = 0; i < moduleData.count; i++) {
        close_stick(&moduleData.list[i]);
    }
    free(moduleData.list);
    moduleData.list = NULL;
    moduleData.count = 0;
    moduleData.capacity = 0;
}

// Close a certain device when it has been disconected from machine
void joystick_remove(SDL_JoystickID id) {
    joystick_Joystick *js = joystick_get(id);
    if (!js) {
        return;
    }
    close_stick(js);
    int index = (int)(js - moduleData.list);
    int after = moduleData.count - index - 1;
    memmove(js, js + 1, sizeof(*js) * (size_t)after);
    moduleData.count--;
}

float joystick_getAxis(joystick_Joystick* joystick, int axis) {
    int16_t val = SDL_GetJoystickAxis(joystick->joystick, axis);
    return val / 32767.0f;
}

bool joystick_isDown(joystick_Joystick* joystick, int button) {
    return SDL_GetJoystickButton(joystick->joystick, button);
}

bool joystick_isGamepadButtonDown(joystick_Joystick *joystick, int button) {
    return SDL_GetGamepadButton(joystick->controller, (SDL_GamepadButton)button);
}

void joystick_buttonDown(int id, int button, int state) {
#ifdef USE_LUA
    l_joystick_pressed(id, button);
#endif
}

void joystick_buttonUp(int id, int button, int state) {
#ifdef USE_LUA
    l_joystick_released(id, button);
#endif
}

int joystick_getCount() { return moduleData.count; }

SDL_JoystickID joystick_getIdAt(int index) {
    if (index < 0 || index >= moduleData.count) {
        return 0;
    }
    return moduleData.list[index].id;
}

int joystick_getNumAxes(joystick_Joystick* joystick) {
    return SDL_GetNumJoystickAxes(joystick->joystick);
}

int joystick_getNumButtons(joystick_Joystick* joystick) {
    return SDL_GetNumJoystickButtons(joystick->joystick);
}

int joystick_getNumBalls(joystick_Joystick* joystick) {
    return SDL_GetNumJoystickBalls(joystick->joystick);
}

const char* joystick_getName(joystick_Joystick* joystick) {
    /* SDL3 asks the opened joystick for its name rather than the index it
     * was opened from -- ids are not indices any more. */
    return SDL_GetJoystickName(joystick->joystick);
}

bool joystick_isConnected(joystick_Joystick* joystick) {
    return SDL_JoystickConnected(joystick->joystick);
}

bool joystick_isGamepad(joystick_Joystick* joystick) {
    return joystick->controller != 0;
}

int joystick_getHatCount(joystick_Joystick* joystick) {
    return SDL_GetNumJoystickHats(joystick->joystick);
}

int joystick_getHat(joystick_Joystick* joystick, int hat) {
    return SDL_GetJoystickHat(joystick->joystick, hat);
}

float joystick_getGamepadAxis(joystick_Joystick* joystick, int axis) {
    return SDL_GetGamepadAxis(joystick->controller, (SDL_GamepadAxis) axis) / 32767.0f;
}

const char *joystick_getGamepadType(joystick_Joystick *joystick) {
    const char *type = NULL;
    if (joystick->controller) {
        type = SDL_GetGamepadStringForType(SDL_GetGamepadType(joystick->controller));
    }
    return type ? type : "unknown";
}

/* By SDL_GamepadButtonLabel. */
static const char *const button_labels[] = {
    [SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN] = "unknown",
    [SDL_GAMEPAD_BUTTON_LABEL_A] = "a",
    [SDL_GAMEPAD_BUTTON_LABEL_B] = "b",
    [SDL_GAMEPAD_BUTTON_LABEL_X] = "x",
    [SDL_GAMEPAD_BUTTON_LABEL_Y] = "y",
    [SDL_GAMEPAD_BUTTON_LABEL_CROSS] = "cross",
    [SDL_GAMEPAD_BUTTON_LABEL_CIRCLE] = "circle",
    [SDL_GAMEPAD_BUTTON_LABEL_SQUARE] = "square",
    [SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE] = "triangle",
};

const char *joystick_getButtonLabel(joystick_Joystick *joystick, int button) {
    if (!joystick->controller) {
        return button_labels[SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN];
    }
    SDL_GamepadButtonLabel label =
        SDL_GetGamepadButtonLabel(joystick->controller, (SDL_GamepadButton)button);
    if ((size_t)label >= SDL_arraysize(button_labels) || !button_labels[label]) {
        label = SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN; // one SDL added after this table
    }
    return button_labels[label];
}

bool joystick_hasVibration(joystick_Joystick *joystick) {
    SDL_PropertiesID props = SDL_GetJoystickProperties(joystick->joystick);
    return SDL_GetBooleanProperty(props, SDL_PROP_JOYSTICK_CAP_RUMBLE_BOOLEAN, false);
}

static Uint16 rumble_strength(double strength) { return (Uint16)lround(strength * UINT16_MAX); }

/* SDL_RumbleJoystick, which SDL_RumbleGamepad calls, so a plain joystick
 * with motors rumbles too. SDL takes a duration of 0 ms to mean "until told
 * otherwise", which is never what 0 seconds means here: that stops it. A
 * duration under a millisecond is rounded up, not down to that 0.
 *
 * A pad with no motors says false to everything, a stop included: SDL says
 * true to a stop it skips because the motors are at 0 already, and they
 * always are on such a pad. */
bool joystick_setVibration(joystick_Joystick *joystick, double low, double high, double seconds) {
    const double ms_per_second = 1000.0;
    const double longest_ms = 0xFFFF; // SDL_MAX_RUMBLE_DURATION_MS
    if (!joystick_hasVibration(joystick)) {
        return false;
    }
    if (seconds <= 0) {
        low = high = 0;
    }
    Uint32 ms = (Uint32)ceil(fmin(seconds * ms_per_second, longest_ms));
    return SDL_RumbleJoystick(joystick->joystick, rumble_strength(low), rumble_strength(high), ms);
}

/* SDL's own names, so a name means the same button here as in an SDL
 * gamepad mapping. */
int joystick_convert_str_to_button(const char *v) { return SDL_GetGamepadButtonFromString(v); }

const char *joystick_convert_button_to_str(int v) {
    const char *name = SDL_GetGamepadStringForButton((SDL_GamepadButton)v);
    return name ? name : "";
}
