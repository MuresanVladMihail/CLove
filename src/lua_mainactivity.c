/*
#   clove
#
#   Copyright (C) 2017-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#ifdef USE_LUA
#include "include/graphics.h"

#include "include/lua_mainactivity.h"

#include "include/utils.h"

#ifdef CLOVE_WEB
#include <emscripten.h>
#endif

typedef struct {
    lua_State *luaState;
    int errhand;
} MainLoopData;

MainLoopData loopData;

static void quit_function(lua_State *state) {
    lua_getglobal(state, "love");
    lua_pushstring(state, "quit");
    lua_rawget(state, -2);
    lua_pop(state, 1);
}

static void love_focus(lua_State *state) {
    lua_getglobal(state, "love");
    lua_pushstring(state, "focus");
    lua_rawget(state, -2);
    lua_pushboolean(state, graphics_hasFocus());
    lua_call(state, 1, 0);
}

/* The same order as clove_finish() in fh_mainactivity.c. lua_close() runs the
 * scripts' __gc first, while GL and audio still exist to free into, and the
 * audio closes before graphics_shutdown(): its SDL_Quit() takes the audio
 * devices away, and alcDestroyContext() crashed at exit unbinding a stream
 * from a device that was already gone. */
static void main_clean(lua_State *state) {
    lua_close(state);
    graphics_geometry_free();
    graphics_Batch_shutdown();
    joystick_close();
    audio_close();
    graphics_shutdown();
    filesystem_free();
}

//NOTE: Not yet fully implemented. I'm still playing around with it !!
/* Get main.lua from *.clove.tar or trow error */
static void main_load(lua_State *lua, char *argv[], love_Config *config) {
    //argv[1] = package name

    // in case no *.clove.tar
    if (argv[1] == NULL) {
        // luaL_dofile() both loads and runs the chunk, and returns a Lua
        // status code -- LUA_ERRSYNTAX, LUA_ERRFILE and so on, never 1. The
        // old test compared it against 1 and, when the file had loaded
        // cleanly, ran the whole thing a *second* time.
        if (luaL_dofile(lua, "main.lua") != 0)   /* 0 is success; this Lua predates LUA_OK */ {
            printf("%s \n", lua_tostring(lua, -1));
            l_no_game(lua, config);
        }
    } // *.clove.tar is required
    else {
        mtar_t tar;
        mtar_header_t header;

        if (mtar_open(&tar, argv[1], "r") != MTAR_ESUCCESS) {
            clove_error("Error: could not open archive %s\n", argv[1]);
            return;
        }

        while ((mtar_read_header(&tar, &header)) != MTAR_ENULLRECORD) {
            mtar_next(&tar);
        }

        /* Used to control love.filesystem.require.
         * See examples folder -> run package */
#ifndef CLOVE_TAR
#define CLOVE_TAR 1
#endif

        // argv[2] is the script count and argv[3..] are their names. Reading
        // argv[2] without checking it is there meant atoi(NULL) for anyone
        // who passed just the archive.
        int numberOfScripts = argv[2] ? atoi(argv[2]) : 0;

        for (int i = 0; i < numberOfScripts; i++) {
            if (argv[i + 3] == NULL) {
                clove_error("Error: %s says it holds %d scripts but only %d were named\n",
                            argv[1], numberOfScripts, i);
                break;
            }

            if (mtar_find(&tar, argv[i + 3], &header) != MTAR_ESUCCESS) {
                clove_error("Error: %s is not in %s\n", argv[i + 3], argv[1]);
                continue;
            }

            // One buffer per script, freed at the end of the iteration. The
            // old code declared it outside the loop, leaked every one but the
            // last, and then freed that last one through a pointer that was
            // never assigned at all when the count was zero.
            char *buffer = calloc(1, header.size + 1);
            if (!buffer) {
                clove_error("Error: out of memory reading %s\n", argv[i + 3]);
                break;
            }

            mtar_read_data(&tar, buffer, header.size);

            if (luaL_dostring(lua, buffer) != 0)   /* 0 is success; this Lua predates LUA_OK */ {
                printf("%s \n", lua_tostring(lua, -1));
            }

            CLOVE_SAFE_FREE(buffer);
        }

        mtar_close(&tar);

        if (luaL_dofile(lua, "main.lua") != 0)   /* 0 is success; this Lua predates LUA_OK */ {
            printf("%s \n", lua_tostring(lua, -1));
        }
    }
}

void lua_main_loop(void) {
    timer_step();
    love_focus(loopData.luaState);
    matrixstack_origin();
    lua_rawgeti(loopData.luaState, LUA_REGISTRYINDEX, loopData.errhand);
    lua_getglobal(loopData.luaState, "love");
    lua_pushstring(loopData.luaState, "update");
    lua_rawget(loopData.luaState, -2);
    lua_pushnumber(loopData.luaState, timer_getDelta());

    pcall(loopData.luaState, 1);

#ifdef USE_NATIVE
    game_update((float)timer_getDelta());
#endif

    if (swap_At == 1) {
        if (luaL_dofile(loopData.luaState, "main.lua")) {
            printf("Error: %s\n", lua_tostring(loopData.luaState, -1));
        }
    }

    /* As the FH loop does: readies a window that waits for its first frame
     * (graphics.h). */
    graphics_beginFrame();
    graphics_clear();

    lua_pushstring(loopData.luaState, "draw");
    lua_rawget(loopData.luaState, -2);

    pcall(loopData.luaState, 0);

#ifdef USE_NATIVE
    game_draw();
#endif

    graphics_swap();

    lua_pop(loopData.luaState, 1);

    SDL_Event event;
    while(SDL_PollEvent(&event)) {
        // SDL3 has no SDL_WINDOWEVENT: each window event is an event type.
        switch (event.type) {
        case SDL_EVENT_WINDOW_MOUSE_ENTER:
            graphics_setMouseFocus(1);
            break;
        case SDL_EVENT_WINDOW_MOUSE_LEAVE:
            graphics_setMouseFocus(0);
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            graphics_setFocus(0);
            break;
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            graphics_setFocus(1);
            break;
        default:
            break;
        }
    switch (event.wheel.type) {
        case SDL_EVENT_MOUSE_WHEEL:
            mouse_mousewheel(event.wheel.y);
            int _what = event.wheel.y == 1 ? SDL_EVENT_MOUSE_BUTTON_UP : SDL_EVENT_MOUSE_BUTTON_DOWN;
            mouse_mousepressed(event.button.x, event.button.y,
                               _what);
            mouse_setButton(event.button.button);
            break;
        default:
            break;
    }
    switch (event.type) {
        case SDL_EVENT_KEY_DOWN:
            keyboard_keypressed(event.key.key);
            break;
        case SDL_EVENT_KEY_UP:
            keyboard_keyreleased(event.key.key);
            break;
        case SDL_EVENT_TEXT_INPUT:
            keyboard_textInput(event.text.text);
            break;
        case SDL_EVENT_MOUSE_MOTION:
            mouse_mousemoved(event.motion.x, event.motion.y);
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            mouse_mousepressed(event.button.x, event.button.y, event.button.button);
            mouse_setButton(event.button.button);
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            mouse_mousereleased(event.button.x, event.button.y,
                                event.button.button);
            mouse_setButton(0);
            break;
        case SDL_EVENT_JOYSTICK_ADDED:
            joystick_added(event.jdevice.which);
            break;
        case SDL_EVENT_JOYSTICK_REMOVED:
            joystick_remove(event.jdevice.which);
            break;
        case SDL_EVENT_JOYSTICK_AXIS_MOTION:
            break;
        case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
            joystick_buttonDown(event.jbutton.which, event.jbutton.button, event.jbutton.down);
            break;
        case SDL_EVENT_JOYSTICK_BUTTON_UP:
            joystick_buttonUp(event.jbutton.which, event.jbutton.button, event.jbutton.down);
            break;
#ifdef CLOVE_DESKTOP
case SDL_EVENT_QUIT: {
    quit_function(loopData.luaState);
    l_running = 0;
    break;
}
#endif
}
    }
audio_updateStreams();
}


void lua_main_activity_load(int argc, char *argv[]) {
    keyboard_init();
    joystick_init();
    timer_init();

    lua_State *lua = luaL_newstate();
    luaL_openlibs(lua);

    love_Config config;

    filesystem_init(argv[0], config.window.stats);

    l_love_register(lua);
    l_audio_register(lua);
    l_event_register(lua);
    l_graphics_register(lua);
    l_image_register(lua);
    l_joystick_register(lua);
    l_keyboard_register(lua);
    l_mouse_register(lua);
    l_filesystem_register(lua);
    l_timer_register(lua);
    l_math_register(lua);
    l_system_register(lua);
    l_net_register(lua);
    l_thread_register(lua);

    l_boot(lua, &config);

    graphics_particlesystem_init();

    audio_init(config.window.stats);
    filesystem_setIdentity(config.window.identity);

    if (config.window.stats)
        printf("%s %s \n", "Debug: Platform:", filesystem_getOS());

    graphics_init(config.window.width, config.window.height, config.window.resizable, config.window.stats,
                  config.window.window);
    /*
     * When we do not have a visible window we can't put
     * these properties
     */
    if (config.window.window) {
        graphics_setTitle(config.window.title);
        graphics_setBordless(config.window.bordless);
        graphics_setMinSize(config.window.minwidth, config.window.minheight);
        graphics_setVsync(config.window.vsync);
        graphics_setPosition(config.window.x, config.window.y);
    }
    clove_running = 1;

    FILE *icon = fopen("icon.png", "r");
    if (icon) {
        fclose(icon);
        image_ImageData *img = malloc(sizeof(image_ImageData));
        image_ImageData_new_with_filename(img, "icon.png");
        graphics_setIcon(img);
        free(img);
    }

    main_load(lua, argv, &config);

    love_Version const *version = love_getVersion();
    if (config.window.stats > 0)
        printf("%s %s %d.%d.%d \n", "CLove version - ",
               version->codename, version->major, version->minor, version->revision);

    lua_pushcfunction(lua, errorhandler);
    lua_getglobal(lua, "love");
    lua_pushstring(lua, "load");
    lua_rawget(lua, -2);

    pcall(lua, 0);

    lua_pop(lua, 1);

#ifdef USE_NATIVE
game_load();
#endif

lua_pushcfunction(lua, errorhandler);

loopData.luaState = lua;
loopData.errhand = luaL_ref(lua, LUA_REGISTRYINDEX);

#ifdef CLOVE_WEB
emscripten_set_main_loop(lua_main_loop, 60, 1);
#else
while (l_event_running()) {
    lua_main_loop();
}
#endif
quit_function(lua);
main_clean(lua);
}

#endif
