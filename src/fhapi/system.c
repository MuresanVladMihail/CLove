/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include "system.h"

#include <string.h>

#include "../include/system.h"
#include "../include/utils.h"
#include "../platform/share.h"

#include "../3rdparty/FH/src/value.h"

/* love.system was bound on the Lua side and not on the FH one, so a game
 * written in the default language could not ask what it was running on, use
 * the clipboard, or size a thread pool. The engine functions were already
 * there; this is only the binding. */

static int fn_love_system_getOS(struct fh_program *prog,
                                struct fh_value *ret, struct fh_value *args, int n_args) {
    UNUSED(args);
    if (n_args != 0)
        return fh_set_error(prog, "love.system.getOS(): expected no arguments, got %d", n_args);

    const char *os = system_getOS();
    *ret = fh_new_string(prog, os ? os : "unknown");
    return 0;
}

static int fn_love_system_getProcessorCount(struct fh_program *prog,
                                            struct fh_value *ret, struct fh_value *args, int n_args) {
    UNUSED(args);
    if (n_args != 0)
        return fh_set_error(prog, "love.system.getProcessorCount(): expected no arguments, got %d",
                            n_args);

    *ret = fh_new_number(system_getProcessorCount());
    return 0;
}

static int fn_love_system_getClipboardText(struct fh_program *prog,
                                           struct fh_value *ret, struct fh_value *args, int n_args) {
    UNUSED(args);
    if (n_args != 0)
        return fh_set_error(prog, "love.system.getClipboardText(): expected no arguments, got %d",
                            n_args);

    const char *text = system_getClipboardText();
    *ret = fh_new_string(prog, text ? text : "");
    return 0;
}

static int fn_love_system_setClipboardText(struct fh_program *prog,
                                           struct fh_value *ret, struct fh_value *args, int n_args) {
    if (n_args != 1)
        return fh_set_error(prog, "love.system.setClipboardText(): expected 1 argument, got %d",
                            n_args);
    if (!fh_is_string(&args[0]))
        return fh_set_error(prog, "love.system.setClipboardText(): expected a string");

    system_setClipboardText(fh_get_string(&args[0]));
    *ret = fh_new_null();
    return 0;
}

/* love.system.getPowerInfo() -> [state, seconds, percent]
 *
 * `state` is SDL's word for it ("battery", "charging", "charged", "nobattery",
 * "unknown"); `seconds` and `percent` are -1 when the platform will not say,
 * which is common on a desktop. */
static int fn_love_system_getPowerInfo(struct fh_program *prog,
                                       struct fh_value *ret, struct fh_value *args, int n_args) {
    UNUSED(args);
    if (n_args != 0)
        return fh_set_error(prog, "love.system.getPowerInfo(): expected no arguments, got %d",
                            n_args);

    system_PowerState power = system_getPowerInfo();

    int pin_state = fh_get_pin_state(prog);
    struct fh_array *arr = fh_make_array(prog, true);
    if (!fh_grow_array_object(prog, arr, 3))
        return fh_set_error(prog, "out of memory");

    struct fh_value out = fh_new_array(prog);
    arr->items[0] = fh_new_string(prog, power.state ? power.state : "unknown");
    arr->items[1] = fh_new_number(power.seconds);
    arr->items[2] = fh_new_number(power.percent);

    fh_restore_pin_state(prog, pin_state);
    out.data.obj = arr;
    *ret = out;
    return 0;
}

/* love.system.share(path[, x, y, w, h]) -> bool, whether the share sheet is
 * coming up (src/platform/share.h). x, y, w, h: the button it belongs to, in
 * window pixels, where an iPad's popover points. */
static int fn_love_system_share(struct fh_program *prog, struct fh_value *ret,
                                struct fh_value *args, int n_args) {
    enum { WITH_ANCHOR = 5 };
    if (n_args != 1 && n_args != WITH_ANCHOR) {
        return fh_set_error(prog,
                            "love.system.share(): expected (path[, x, y, w, h]), got %d "
                            "arguments",
                            n_args);
    }
    if (!fh_is_string(&args[0]) || fh_get_string(&args[0])[0] == '\0') {
        return fh_set_error(prog, "love.system.share(): the path must be a string, not empty");
    }
    for (int i = 1; i < n_args; i++) {
        if (!fh_is_number(&args[i])) {
            return fh_set_error(prog, "love.system.share(): x, y, w and h must be numbers");
        }
    }
    share_Anchor anchor = {0};
    if (n_args == WITH_ANCHOR) {
        anchor = (share_Anchor){fh_get_number(&args[1]), fh_get_number(&args[2]),
                                fh_get_number(&args[3]), fh_get_number(&args[4])};
    }
    *ret = fh_new_bool(share_file(fh_get_string(&args[0]), n_args == WITH_ANCHOR ? &anchor : NULL));
    return 0;
}

/* love.system.openURL(url) -> bool, whether the system took it. Only https: a
 * game has no business starting other programs, and what it opens may come
 * from a file. Anything else is the game's mistake, so an error. */
static int fn_love_system_openURL(struct fh_program *prog, struct fh_value *ret,
                                  struct fh_value *args, int n_args) {
    if (n_args != 1 || !fh_is_string(&args[0])) {
        return fh_set_error(prog, "love.system.openURL(): expected one string, the address");
    }
    const char *url = fh_get_string(&args[0]);
    if (!system_isWebURL(url)) {
        return fh_set_error(prog, "love.system.openURL(): the address must begin with https:// and "
                                  "hold no spaces");
    }
    *ret = fh_new_bool(system_openURL(url));
    return 0;
}

#define DEF_FN(name) { #name, fn_##name }
static const struct fh_named_c_func c_funcs[] = {
    DEF_FN(love_system_getOS),
    DEF_FN(love_system_getProcessorCount),
    DEF_FN(love_system_getClipboardText),
    DEF_FN(love_system_setClipboardText),
    DEF_FN(love_system_getPowerInfo),
    DEF_FN(love_system_share),
    DEF_FN(love_system_openURL),
};

void fh_system_register(struct fh_program *prog) {
    fh_add_c_funcs(prog, c_funcs, sizeof(c_funcs) / sizeof(c_funcs[0]));
}
