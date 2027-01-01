/*
#   clove
#
#   Copyright (C) 2021-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include "config.h"

#include "callback.h"

#include "../3rdparty/FH/src/value.h"

#include "../include/love.h"
#include "../include/graphics.h"
#include "../include/filesystem.h"
#include "../include/error_screen.h"
#include "../error/script_log.h"
#include "../platform/platform.h"

int fh_config(struct fh_program *prog) {

    /* config.fh may exist without defining love_config - nothing to apply. */
    if (!fh_function_exists(prog, "love_config")) {
        return 0;
    }

    struct fh_value config = fh_new_map(prog);

    /* On a failure the error stays as FH set it, for fh_main_activity_load()
     * to report. */
    if (fh_callback_call(prog, "love_config", &config, 1) < 0) {
        return -1;
    }

    struct fh_map* map = GET_VAL_MAP(&config);

    struct fh_value ret, key;

    key = fh_new_string(prog, "window_title");
    if (fh_get_map_object_value(map, &key, &ret) == 0) {
        graphics_setTitle(GET_VAL_STRING_DATA(&ret));
        script_log_version(GET_VAL_STRING_DATA(&ret));
    }

    key = fh_new_string(prog, "game_version");
    if (fh_get_map_object_value(map, &key, &ret) == 0 && fh_is_string(&ret)) {
        script_log_version(GET_VAL_STRING_DATA(&ret));
    }

    // A window manager may apply SDL resize requests asynchronously. Read
    // both requested dimensions before making a single request.
    int width = graphics_getWidth();
    int height = graphics_getHeight();
    key = fh_new_string(prog, "window_width");
    bool has_width = fh_get_map_object_value(map, &key, &ret) == 0;
    if (has_width)
        width = fh_get_number(&ret);
    key = fh_new_string(prog, "window_height");
    bool has_height = fh_get_map_object_value(map, &key, &ret) == 0;
    if (has_height)
        height = fh_get_number(&ret);
    if (has_width || has_height)
        graphics_setWindowSize(width, height);

    key = fh_new_string(prog, "window_min_width");
    if (fh_get_map_object_value(map, &key, &ret) == 0) {
        graphics_setMinSize(fh_get_number(&ret), graphics_getHeight());
    }

    key = fh_new_string(prog, "window_min_height");
    if (fh_get_map_object_value(map, &key, &ret) == 0) {
        graphics_setMinSize(graphics_getWidth(), fh_get_number(&ret));
    }

    key = fh_new_string(prog, "window_max_width");
    if (fh_get_map_object_value(map, &key, &ret) == 0) {
        graphics_setMaxSize(fh_get_number(&ret), graphics_getHeight());
    }

    key = fh_new_string(prog, "window_max_height");
    if (fh_get_map_object_value(map, &key, &ret) == 0) {
        graphics_setMaxSize(graphics_getWidth(), fh_get_number(&ret));
    }

    key = fh_new_string(prog, "window_x");
    if (fh_get_map_object_value(map, &key, &ret) == 0) {
        graphics_setPosition(fh_get_number(&ret), graphics_getWindowY());
    }

    key = fh_new_string(prog, "window_y");
    if (fh_get_map_object_value(map, &key, &ret) == 0) {
        graphics_setPosition(graphics_getWindowX(), fh_get_number(&ret));
    }

    key = fh_new_string(prog, "window_bordless");
    if (fh_get_map_object_value(map, &key, &ret) == 0) {
        graphics_setBordless(fh_get_bool(&ret));
    }

    key = fh_new_string(prog, "window_resizable");
    if (fh_get_map_object_value(map, &key, &ret) == 0) {
        graphics_setWindowResizable(fh_get_bool(&ret));
    }

    key = fh_new_string(prog, "window_vsync");
    if (fh_get_map_object_value(map, &key, &ret) == 0) {
        graphics_setVsync(fh_get_bool(&ret));
    }

    key = fh_new_string(prog, "window_destroy");
    if (fh_get_map_object_value(map, &key, &ret) == 0) {
        if (fh_get_bool(&ret)) {
            graphics_shutdown();
        }
    }

    /* Off for a game that would rather handle its own failures, or draw its
     * own screen; on by default, because a player with no terminal open
     * otherwise just sees the window disappear. */
    key = fh_new_string(prog, "error_screen");
    if (fh_get_map_object_value(map, &key, &ret) == 0) {
        error_screen_setEnabled(fh_get_bool(&ret));
    }

    key = fh_new_string(prog, "window_icon");
    if (fh_get_map_object_value(map, &key, &ret) == 0) {
        graphics_loadAndSetIcon(GET_VAL_STRING_DATA(&ret));
    }

    key = fh_new_string(prog, "window_fullscreen");
    if (fh_get_map_object_value(map, &key, &ret) == 0) {
        bool fullscreen = fh_get_bool(&ret);
        graphics_setFullscreen(fullscreen, fullscreen ? "fullscreen" : NULL);
    }

    key = fh_new_string(prog, "window_fullscreentype");
    if (fh_get_map_object_value(map, &key, &ret) == 0) {
        graphics_setFullscreen(true, GET_VAL_STRING_DATA(&ret));
    }

    /* Where the game saves: c.identity names it, c.organization (optional)
     * groups it -- SDL_GetPrefPath(organization, identity), which
     * love.filesystem.getSaveDirectory() with no arguments reports and
     * love.filesystem.write/read then use. Unset, they stay "CLove" and
     * "myGame". Setting either one also points the PhysFS write directory
     * there; on desktop nothing else does that unless the game calls
     * setIdentity(), so a config without these keys behaves as before. */
    {
        /* Each name is copied (setSaveIdentity) as soon as it is read: the
         * next fh_new_string() may collect garbage. */
        bool named = false;
        static const char *const names[2] = {"organization", "identity"};
        for (int i = 0; i < 2; i++) {
            key = fh_new_string(prog, names[i]);
            if (fh_get_map_object_value(map, &key, &ret) != 0)
                continue;
            if (!fh_is_string(&ret))
                return fh_set_error(prog, "love_config: c.%s must be a string", names[i]);
            const char *value = GET_VAL_STRING_DATA(&ret);
            if (!filesystem_setSaveIdentity(i == 0 ? value : NULL, i == 1 ? value : NULL))
                return fh_set_error(prog,
                                    "love_config: c.%s must be one plain folder name "
                                    "(no '/', not '.' or '..'), got '%s'",
                                    names[i], value);
            named = true;
        }
        if (named) {
            filesystem_useSaveDirectory();
        }
    }

    /* Which ways the picture may stand on a phone (platform_setOrientation).
     * As with audio_category, a wrong name is an error everywhere. */
    key = fh_new_string(prog, "orientation");
    if (fh_get_map_object_value(map, &key, &ret) == 0) {
        if (!fh_is_string(&ret) || !platform_setOrientation(GET_VAL_STRING_DATA(&ret))) {
            return fh_set_error(prog, "love_config: c.orientation must be \"landscape\", "
                                      "\"portrait\" or \"any\"");
        }
    }

    /* How the game's sound gets along with Silent mode and the player's own
     * music on iOS (platform_setAudioCategory). There the audio device
     * opens after config.fh, so this decides the session it opens with. A
     * wrong name is an error on every platform, so a typo shows up on
     * desktop too. */
    key = fh_new_string(prog, "audio_category");
    if (fh_get_map_object_value(map, &key, &ret) == 0) {
        if (!fh_is_string(&ret)) {
            return fh_set_error(prog, "love_config: c.audio_category must be a string");
        }
        const char *category = GET_VAL_STRING_DATA(&ret);
        if (!platform_setAudioCategory(category)) {
            return fh_set_error(prog,
                                "love_config: c.audio_category must be \"mix\", \"solo\", "
                                "\"ambient\" or \"soloambient\", got '%s'",
                                category);
        }
    }

    key = fh_new_string(prog, "version");
    if (fh_get_map_object_value(map, &key, &ret) == 0) {
        const char* target_version = GET_VAL_STRING_DATA(&ret);
        const char* current_version = love_getVersion()->strVersion;
        if (strcmp(target_version, current_version) != 0) {
            clove_error("Warning: Target version from config file %s is different than current running clove version %s", target_version, current_version);
        }
    }

    return 0;
}
