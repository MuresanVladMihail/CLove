/*
#   clove
#
#   Copyright (C) 2019-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#ifdef USE_FH

#include <stdlib.h>

#include "include/fh_mainactivity.h"

#include "3rdparty/FH/src/value.h"

#include "include/keyboard.h"
#include "include/mouse.h"
#include "include/touch.h"
#include "include/timer.h"
#include "include/audio.h"
#include "fhapi/callback.h"
#include "fhapi/keyboard.h"
#include "fhapi/mouse.h"
#include "fhapi/touch.h"
#include "fhapi/haptics.h"
#include "fhapi/store.h"
#include "fhapi/motion.h"
#include "fhapi/joystick.h"
#include "fhapi/timer.h"
#include "fhapi/graphics_geometry.h"
#include "fhapi/image.h"
#include "fhapi/graphics.h"
#include "fhapi/graphics_window.h"
#include "fhapi/math.h"
#include "fhapi/graphics_font.h"
#include "fhapi/graphics_bitmapfont.h"
#include "fhapi/filesystem.h"
#include "fhapi/audio.h"
#include "fhapi/graphics_batch.h"
#include "fhapi/event.h"
#include "fhapi/graphics_mesh.h"
#include "fhapi/graphics_quad.h"
#include "fhapi/graphics_shader.h"
#include "fhapi/graphics_particlesystem.h"
#include "fhapi/love.h"
#include "fhapi/ui.h"
#include "fhapi/tween.h"
#include "fhapi/system.h"
#include "fhapi/asset.h"
#include "fhapi/graphics_canvas.h"

#include "include/error_screen.h"
#include "error/script_log.h"
#include "error/run_marker.h"
#ifdef CLOVE_3D
#include "scene3d/scene.h"
#endif
#include "fhapi/config.h"
#include "fhapi/physics.h"
#include "fhapi/nav.h"

#include "include/batch.h"
#include "include/geometry.h"
#include "include/ui.h"
#include "include/asyncload.h"
#include "platform/platform.h"
#include "platform/lifecycle.h"
#include "platform/haptics.h"
#include "platform/motion.h"

#include "../native/game.h"

// #define USE_NATIVE 1

typedef struct {
    bool called_quit;
    /* The main loop has ended and reported the script's error, if any. */
    bool loop_over;
    bool trace_frames;
    struct fh_program *prog;
    struct fh_value delta;
    struct fh_value focus;
    struct fh_value opt;
    /* What love_focus was last told: -1 not yet, else 0/1. On iOS the same
     * change arrives twice -- from the lifecycle watch (the scene resigns
     * active) and again from SDL's window focus event in the queue -- and
     * the script should hear it once. Desktop SDL never repeats a focus
     * event, so there this changes nothing. */
    int focused;
    /* A window size that arrived while in the background, applied (with
     * GL) once the app is back. */
    bool resize_pending;
    int resize_w, resize_h;
} MainLoopData;

static MainLoopData loopData;

/* love_quit() failed. While the game runs, that stops it, and the end of the
 * loop reports the error once: printing it here as well rendered it twice
 * (fh_get_error() renders into the buffer it reads from), wrapped in itself.
 * Once the loop is over and has said what it had to, it is reported here. */
static void quit_failed(void) {
    fh_running = false;
    if (loopData.loop_over) {
        const char *message = fh_get_error(loopData.prog);
        script_log_error(message);
        clove_error("Error: %s\n", message);
    }
}

/* Runs the optional love_quit callback and answers whether the quit should go
 * ahead. Returning true from love_quit aborts it, the way LOVE's love.quit
 * does -- without that a tool has no way to ask "save first?" when the window's
 * close button is pressed, because SDL_EVENT_QUIT is not something a script sees. */
static bool quit_function(void) {
    bool allow = true;
    if (fh_function_exists(loopData.prog, "love_quit")) {
        struct fh_value ret = fh_new_null();
        if (fh_call_function(loopData.prog, "love_quit", NULL, 0, &ret) < 0) {
            quit_failed();
        } else if (fh_is_bool(&ret) && fh_get_bool(&ret)) {
            allow = false;
        }
    }
#ifdef USE_NATIVE
    game_quit();
#endif
    return allow;
}

/* love_resize(w, h) -- optional, and two real arguments, the way LOVE's
 * love.resize has them. A program that lays anything out by hand needs to be
 * told, and asking love.window.getWidth() every frame is not the same thing:
 * it cannot tell you *that* it changed. */
static void resize_function(int width, int height) {
    if (!fh_callback_wanted(loopData.prog, "love_resize"))
        return;

    struct fh_value args[2];
    args[0] = fh_new_number(width);
    args[1] = fh_new_number(height);
    fh_callback_call(loopData.prog, "love_resize", args, 2);
}

/* love_focus(focused) and love_mousefocus(focused) -- dispatched from the SDL
 * window events below, which is where LOVE dispatches love.focus too.
 *
 * This used to be polled: focus_function() ran at the top of every frame,
 * called graphics_hasFocus() and invoked the callback unconditionally, so a
 * game got sixty identical calls a second. Diffing against the last value
 * would have fixed the flood but not the design -- a poll cannot see a
 * transition that begins and ends inside one frame (alt-tab away and back
 * quickly and the game never learns it lost focus), and it reports a change
 * one frame after it happened, because the event pump runs at the end of the
 * loop. Reading it off the event has neither problem. */
static void focus_callback(char const *name, bool focused) {
    if (!fh_callback_wanted(loopData.prog, name))
        return;

    loopData.focus.data.b = focused;
    fh_callback_call(loopData.prog, name, &loopData.focus, 1);
}

/* The keyboard focus came or went: forget held keys and buttons on the way
 * out (their release would go to someone else), and tell love_focus once
 * per change. */
static void set_focus(bool focused) {
    if (!focused) {
        keyboard_clear();
        mouse_setButton(0);
    }
    graphics_setFocus(focused);
    if (loopData.focused != (focused ? 1 : 0)) {
        loopData.focused = focused ? 1 : 0;
        focus_callback("love_focus", focused);
    }
}

/* love_visible(visible): false when the app leaves the screen (iOS: the
 * home screen, the app switcher, another app), true when it is back.
 * After visible(false) the game may never run again -- iOS kills suspended
 * apps without a word -- so that is the moment to save. Nothing draws in
 * between. Same calling convention as love_focus. */
static void visible_callback(bool visible) { focus_callback("love_visible", visible); }

/* love_lowmemory(): the OS is short of memory and may kill the app. Drop
 * caches you can rebuild; FH's collector runs right after. */
static void lowmemory_callback(void) {
    if (fh_callback_wanted(loopData.prog, "love_lowmemory")) {
        fh_callback_call(loopData.prog, "love_lowmemory", NULL, 0);
    }
    fh_collect_garbage(loopData.prog);
}

/* Off the screen: everything that runs by itself rests until the return. */
static void enter_background(void) {
#ifdef CLOVE_ES
    /* Drain what the last frame sent before iOS takes the GPU
     * away: a device kills an app that has GL work in flight, or
     * issues any, in the background. */
    if (graphics_getWindow()) {
        graphics_finish();
    }
#endif
    audio_suspend();
    motion_suspend();
    touch_releaseAll();
    visible_callback(false);
}

/* The app's lifecycle as the OS reports it (src/platform/lifecycle.c). On
 * iOS this runs inside the UIKit callback that announced the change, so the
 * game reacts in the time iOS allows for it. The order a script sees:
 *
 *   leaving:  love_focus(false)  love_visible(false)
 *   back:     love_visible(true) love_focus(true)
 *
 * The control centre, a notification or an incoming call only take the
 * focus: focus(false) and then focus(true), and the game keeps drawing. */
static void lifecycle_callback(lifecycle_Event event) {
    switch (event) {
    case LIFECYCLE_WILL_ENTER_BACKGROUND:
        haptics_suspend();
        set_focus(false);
        break;
    case LIFECYCLE_DID_ENTER_BACKGROUND:
        /* Not on WILL_ENTER: the control centre sends that one alone. */
        run_marker_stop();
        enter_background();
        break;
    case LIFECYCLE_WILL_ENTER_FOREGROUND:
        run_marker_start();
        audio_resume();
        motion_resume();
        visible_callback(true);
        break;
    case LIFECYCLE_DID_ENTER_FOREGROUND:
        set_focus(true);
        break;
    case LIFECYCLE_LOW_MEMORY:
        lowmemory_callback();
        break;
    case LIFECYCLE_TERMINATING:
        run_marker_stop();
        /* iOS ends the process when this returns, so love_quit() is told
         * and not asked: its veto cannot be honoured. */
        if (!loopData.called_quit) {
            loopData.called_quit = true;
            (void)quit_function();
        }
        clove_running = false;
        break;
    }
}

/*
 * Tear down everything and produce the process exit code (0 clean, 1 on a
 * script/engine error).
 *
 * Order matters: fh_deinit() runs the script VM's garbage collector, whose
 * c_obj destructors call back into the engine — images do glDeleteTextures,
 * audio sources do alDeleteSources. Those must run while the GL and OpenAL
 * contexts are still alive, so the VM is freed BEFORE graphics_shutdown()
 * and audio_close(). (Freeing it afterwards drove GL deletes against a
 * destroyed context and could abort in the driver's allocator.)
 *
 * audio_close() then precedes graphics_shutdown()'s SDL_Quit() so the audio
 * device is released before SDL tears down. (The bundled SDL 2.0.8 CoreAudio
 * backend used to stall ~15s closing the device here on macOS; SDL 2.32.10
 * fixed that.)
 */
static int clove_finish(int exit_code) {
    /* No more lifecycle callbacks into a VM that is going away. */
    lifecycle_quit();

    /* Before the VM: a worker still decoding holds an image_ImageData that
     * nobody has collected, and joining first means nothing is being written
     * while the rest of this tears down. */
    asyncload_shutdown();
#ifdef CLOVE_3D
    scene_close();
#endif

    fh_deinit(loopData.prog);
    motion_stop();
    joystick_close();
    ui_deinit();
    graphics_geometry_free();
    graphics_Batch_shutdown();
    audio_close();
    graphics_shutdown();
    run_marker_stop();
    filesystem_free();
    return exit_code;
}

static const char ui_key_map[256] = {
    [ SDLK_LSHIFT & 0xff ] = MU_KEY_SHIFT,
    [ SDLK_RSHIFT & 0xff ] = MU_KEY_SHIFT,
    [ SDLK_LCTRL & 0xff ] = MU_KEY_CTRL,
    [ SDLK_RCTRL & 0xff ] = MU_KEY_CTRL,
    [ SDLK_LALT & 0xff ] = MU_KEY_ALT,
    [ SDLK_RALT & 0xff ] = MU_KEY_ALT,
    [ SDLK_RETURN & 0xff ] = MU_KEY_RETURN,
    [ SDLK_BACKSPACE & 0xff ] = MU_KEY_BACKSPACE,
};

static const char ui_button_map[256] = {
    [ SDL_BUTTON_LEFT & 0xff ] = MU_MOUSE_LEFT,
    [ SDL_BUTTON_RIGHT & 0xff ] = MU_MOUSE_RIGHT,
    [ SDL_BUTTON_MIDDLE & 0xff ] = MU_MOUSE_MIDDLE,
};

static struct fh_value update_args[2];

/* SDL reports pointer positions in window points. On iOS the window is
 * high-density and graphics_getWidth()/getHeight() answer in pixels, so the
 * pointer is scaled into pixels too and a touch lands where it is drawn.
 * Desktop: 1, positions untouched. */
static float pointer_scale(void) {
#ifdef CLOVE_IOS
    SDL_Window *window = graphics_getWindow();
    float density = window ? SDL_GetWindowPixelDensity(window) : 0.0f;
    return density > 0.0f ? density : 1.0f;
#else
    return 1.0f;
#endif
}

/* Every way a script can end the game goes through here: print the error the
 * way it always has -- a terminal is still where a developer looks -- and then,
 * if there is a window to draw in, show it to whoever is actually playing.
 * The exit code is unchanged either way, so tests and CI still see a failure.
 *
 * fh_get_error() renders into the same buffer it returns, so it is called once
 * and the result copied. */
static int clove_fail(void) {
    char message[2048];
    snprintf(message, sizeof(message), "%s", fh_get_error(loopData.prog));

    script_log_error(message);
    clove_error("ERROR: %s\n", message);
    error_screen_show(message);

    return clove_finish(1);
}

/* No window or no OpenGL 3.3: nothing has been drawn, so none of
 * clove_finish()'s GL teardown may run either. graphics_init() printed why;
 * someone who started the game from a desktop icon sees no terminal, so the
 * reason is also shown in a message box (not under the test runner). */
#ifdef CLOVE_ES
#define CLOVE_GL_NEEDED "OpenGL ES 3.0"
#else
#define CLOVE_GL_NEEDED "OpenGL 3.3"
#endif

static int clove_fail_graphics(void) {
    static const char message[] =
        "The game could not start its graphics: it needs a window with " CLOVE_GL_NEEDED ". "
        "Updating the graphics driver usually fixes this.";
    clove_error("ERROR: %s\n", message);
    if (SDL_getenv("CLOVE_NO_ERROR_SCREEN") == NULL) {
        /* A window that never had a frame was never shown, and on macOS the
         * box would be a sheet on it: then it stands alone. */
        SDL_Window *owner = graphics_getWindow();
        if (!graphics_isHidden() && !graphics_isVisible()) {
            owner = NULL;
        }
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "CLove", message, owner);
    }

    fh_deinit(loopData.prog);
    joystick_close();
    audio_close();
    graphics_shutdown();
    filesystem_free();
    return 1;
}

/* CLOVE_SCREENSHOT=<path> writes one frame to a .png and quits;
 * CLOVE_SCREENSHOT_FRAME=<n> picks which frame (default 60, so anything that
 * animates has settled). This is how the pictures in README.md are taken, so
 * they can be remade after a change instead of quietly going stale --
 * tools/make_screenshots.sh drives every example through it. */
static void screenshot_tick(void) {
    static const char *path = NULL;
    static long at = -1;
    static long frame = 0;

    if (at == -1) {
        path = SDL_getenv("CLOVE_SCREENSHOT");
        const char *when = SDL_getenv("CLOVE_SCREENSHOT_FRAME");
        at = (when && *when) ? strtol(when, NULL, 10) : 60;
        if (at < 1) { at = 1; }
    }
    if (!path) {
        return;
    }

    if (++frame >= at) {
        graphics_captureScreenshot(path);
        clove_running = false;
    }
}

static Uint64 trace_clock(void) { return loopData.trace_frames ? SDL_GetTicksNS() : 0; }

/* Attribute the platform event pump separately from handlers. The final
 * poll can block in the window system even when the queue stays empty. */
static bool poll_event(SDL_Event *event, Uint64 *poll_ns) {
    if (!loopData.trace_frames)
        return SDL_PollEvent(event);
    Uint64 start = SDL_GetTicksNS();
    bool ready = SDL_PollEvent(event);
    *poll_ns += SDL_GetTicksNS() - start;
    return ready;
}

/* The ui_key_map / ui_button_map index: the low byte of the key or button. */
enum { UI_MAP_MASK = 0xff };
/* microui scrolls this many pixels per wheel step. */
enum { UI_SCROLL_PER_WHEEL_STEP = 30 };

/* SDL3 gave every window event its own type instead of packing them into one
 * SDL_WINDOWEVENT with a sub-field, so these sit alongside the key and mouse
 * events rather than in a switch of their own. */
static void handle_window_event(const SDL_Event *event) {
    switch (event->type) {
    case SDL_EVENT_WINDOW_MOUSE_ENTER:
    case SDL_EVENT_WINDOW_MOUSE_LEAVE: {
        bool inside = event->type == SDL_EVENT_WINDOW_MOUSE_ENTER;
        graphics_setMouseFocus(inside);
        focus_callback("love_mousefocus", inside);
        break;
    }
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
        set_focus(event->type == SDL_EVENT_WINDOW_FOCUS_GAINED);
        break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        /* SDL has already resized the window; only the drawing state is
         * behind. Without this the projection and the GL viewport stay at
         * the size the context was created with, so a resized window keeps
         * drawing the scene into a corner of itself. In the background that
         * waits: it is GL, and iOS lays an app out again for its snapshots. */
        if (lifecycle_inBackground()) {
            loopData.resize_pending = true;
            loopData.resize_w = event->window.data1;
            loopData.resize_h = event->window.data2;
            break;
        }
        graphics_updateViewport(event->window.data1, event->window.data2);
        resize_function(event->window.data1, event->window.data2);
        break;
    default:
        break;
    }
}

static void handle_key_event(const SDL_Event *event) {
    switch (event->type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP: {
        bool down = event->type == SDL_EVENT_KEY_DOWN;
        int c = ui_key_map[event->key.key & UI_MAP_MASK];
        if (c && down) {
            ui_input_keydown(c);
        } else if (c) {
            ui_input_keyup(c);
        }
        if (down) {
            keyboard_keypressed(event->key.key);
        } else {
            keyboard_keyreleased(event->key.key);
        }
        break;
    }
    case SDL_EVENT_TEXT_INPUT:
        ui_input_text(event->text.text);
        keyboard_textInput(event->text.text);
        break;
    default:
        break;
    }
}

/* A finger on a touch screen also arrives as the mouse (SDL synthesizes the
 * first finger as the left button, which is how a mouse-driven game works on
 * iOS); `which` says so, and the callbacks pass it on as m[3]. */
static void handle_mouse_button(const SDL_MouseButtonEvent *button, bool down) {
    int x = (int)(button->x * pointer_scale());
    int y = (int)(button->y * pointer_scale());
    int btn = button->button;
    int ui_btn = ui_button_map[btn & UI_MAP_MASK];
    /* A pen is reported three times: as a pen, as a finger and as the mouse. */
    bool istouch = button->which == SDL_TOUCH_MOUSEID || button->which == SDL_PEN_MOUSEID;
    mouse_updateButton(btn, down);
    if (down) {
        if (ui_btn) {
            ui_input_mouse_down(ui_btn, x, y);
        }
        mouse_mousepressedFrom(x, y, btn, istouch);
    } else {
        if (ui_btn) {
            ui_input_mouse_up(ui_btn, x, y);
        }
        mouse_mousereleasedFrom(x, y, btn, istouch);
    }
}

static void handle_pointer_event(const SDL_Event *event) {
    switch (event->type) {
    case SDL_EVENT_MOUSE_WHEEL:
        // A wheel event is not a button event. Don't read its union as
        // a click or reset held buttons when scrolling on a trackpad.
        ui_input_scroll(0, -event->wheel.y * UI_SCROLL_PER_WHEEL_STEP);
        mouse_mousewheel(event->wheel.y);
        break;
    case SDL_EVENT_MOUSE_MOTION: {
        int x = (int)(event->motion.x * pointer_scale());
        int y = (int)(event->motion.y * pointer_scale());
        ui_input_mouse_move(x, y);
        mouse_mousemoved(x, y);
        break;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        handle_mouse_button(&event->button, event->type == SDL_EVENT_MOUSE_BUTTON_DOWN);
        break;
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        touch_handleEvent(event);
        break;
    default:
        break;
    }
}

static void handle_device_event(const SDL_Event *event) {
    switch (event->type) {
    case SDL_EVENT_JOYSTICK_ADDED:
        joystick_added(event->jdevice.which);
        break;
    case SDL_EVENT_JOYSTICK_REMOVED:
        joystick_remove(event->jdevice.which);
        break;
    case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
    case SDL_EVENT_JOYSTICK_BUTTON_UP:
        fh_joystick_joystickButton(&event->jbutton);
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        fh_joystick_gamepadButton(&event->gbutton);
        break;
#ifdef CLOVE_DESKTOP
    case SDL_EVENT_QUIT:
        if (quit_function()) {
            loopData.called_quit = true;
            clove_running = false;
        }
        break;
#endif
    default:
        break;
    }
}

/* One SDL event from the queue. Called from the pump at the end of every
 * frame, and from the wait while the app is in the background. */
static void handle_event(const SDL_Event *event) {
    /* Delivered through the lifecycle watch, never twice: SDL_PushEvent
     * (the test fixture) puts them in the queue as well. */
    if (lifecycle_isLifecycleEvent(event->type)) {
        return;
    }
    handle_window_event(event);
    handle_key_event(event);
    handle_pointer_event(event);
    handle_device_event(event);
}

/* Everything in the queue. Lifecycle events that arrive while SDL pumps
 * here are handled on the spot (see lifecycle.h); the bracket is around
 * SDL_PollEvent alone, so a script callback run for one event is never
 * interrupted by another. */
static void pump_events(Uint64 *poll_ns) {
    SDL_Event event;
    for (;;) {
        lifecycle_beginPump();
        bool got = poll_event(&event, poll_ns);
        lifecycle_endPump();
        if (!got) {
            break;
        }
        handle_event(&event);
    }
}

/* How long the loop sleeps in the background between two looks at the
 * events (and at whether the game is still running): how late it may notice
 * that the app is back. */
enum { BACKGROUND_POLL_MS = 100 };

/* Off screen (iOS background): no love_update, no love_draw, no swap, no GL
 * at all -- a device kills an app for that. Look at the events ten times a
 * second until the app is back; the lifecycle watch clears the state from
 * inside the pump. On a device the OS suspends the process in here soon
 * anyway.
 *
 * Not SDL_WaitEventTimeout(): SDL's UIKit backend cannot wait for an event
 * (nor can any backend without a window on screen, a hidden one included),
 * so SDL pumps and sleeps a millisecond in turn until the timeout, which
 * kept a tenth of a core busy in the Simulator while the app was away. */
static void wait_while_in_background(void) {
    SDL_Event event;
    while (lifecycle_inBackground() && clove_running && fh_running) {
        lifecycle_beginPump();
        bool got = SDL_PollEvent(&event);
        lifecycle_endPump();
        if (got) {
            handle_event(&event);
        } else {
            SDL_Delay(BACKGROUND_POLL_MS);
        }
    }
    /* love_visible(true) before the first frame, even if the foreground
     * event came from another thread. */
    lifecycle_dispatchPending();

    if (loopData.resize_pending && !lifecycle_inBackground()) {
        loopData.resize_pending = false;
        graphics_updateViewport(loopData.resize_w, loopData.resize_h);
        resize_function(loopData.resize_w, loopData.resize_h);
    }

    /* The time away is not a frame: the next dt is an ordinary one. */
    timer_resume();
}

/* love_draw, the UI and the swap; false if love_draw failed. `present` is
 * when drawing ended and the swap began (CLOVE_FRAME_TRACE). */
static bool draw_frame(Uint64 *present) {
    graphics_beginFrame();
    graphics_clear();
    /* love_draw is optional too. */
    if (fh_function_exists(loopData.prog, "love_draw") &&
        fh_call_function(loopData.prog, "love_draw", &loopData.opt, 1, NULL) == -2) {
        return false;
    }

#ifdef USE_NATIVE
    game_draw();
#endif
    ui_draw();

    screenshot_tick();

    *present = trace_clock();
    graphics_swap();
    return true;
}

void fh_main_loop(int argc, char **argv) {
    /* Lifecycle events that came in while the script could not be called
     * (during love_load, say). */
    lifecycle_dispatchPending();
    if (!clove_running) {
        return; /* the OS is ending the app (LIFECYCLE_TERMINATING) */
    }
    if (lifecycle_inBackground()) {
        wait_while_in_background();
        return;
    }

    Uint64 start = trace_clock();
    timer_step();
    matrixstack_origin();
    loopData.delta.data.num = (double) timer_getDelta();

    /* What the App Store answered: love_store(e), before the frame it changes. */
    fh_store_dispatch();
    if (!fh_running) {
        return;
    }

    update_args[0] = loopData.delta;
    update_args[1] = loopData.opt;
    /* love_update is optional: a game may only draw. */
    if (fh_function_exists(loopData.prog, "love_update") &&
        fh_call_function(loopData.prog, "love_update", update_args, 2, NULL) == -2) {
        return;
    }

    /* FH's networking (net_host(), net_client(), ...). Right after the update,
     * so what the script just sent leaves now and not a frame later, after the
     * draw and the wait for the display. It also answers for a script that is
     * busy and does not call net_poll() for a while: the other side would
     * otherwise take the game for gone after its timeout. Costs nothing when
     * no session is open. */
    fh_net_service();

#ifdef USE_NATIVE
    game_update((float) timer_getDelta());
#endif

    /*if (clove_reload) {

        clove_reload = false;
    }*/

    /* Gone to the background during love_update (a callback that pumped
     * events, say): the frame stops here, before any GL. */
    Uint64 present = trace_clock();
    if (!lifecycle_inBackground() && !draw_frame(&present)) {
        return;
    }
    Uint64 dispatch = trace_clock();

    Uint64 poll_ns = 0;
    pump_events(&poll_ns);
    Uint64 audio = trace_clock();
    if (!lifecycle_inBackground()) {
        audio_updateStreams();
    }
    Uint64 pace = trace_clock();
#ifdef CLOVE_3D
    // Include input and audio in the deadline instead of adding them to a full wait.
    scene_pace_frame();
#endif
    if (loopData.trace_frames) {
        printf("PHASE_NS %llu %llu %llu %llu %llu %llu\n", (unsigned long long)(present - start),
               (unsigned long long)(dispatch - present), (unsigned long long)poll_ns,
               (unsigned long long)(audio - dispatch - poll_ns), (unsigned long long)(pace - audio),
               (unsigned long long)(SDL_GetTicksNS() - pace));
    }
}

/* After config.fh, before main.fh: where love.filesystem.write() goes.
 * config.fh's c.identity / c.organization have already set it if given. On
 * iOS the game's own folder is inside the app bundle, which a device does not
 * let the app write, so the save directory is set up even without them --
 * reads of a save in love_load then work too. Desktop leaves it as it always
 * was (unset until setIdentity()). */
static void prepare_save_directory(void) {
    if (!lifecycle_inBackground()) {
        run_marker_start();
    }
#ifdef CLOVE_MOBILE
    if (!filesystem_hasWriteDirectory()) {
        filesystem_useSaveDirectory();
    }
#endif
}

/* After config.fh, before main.fh, on iOS: the audio device. Opening it sets
 * up the app's audio session, whose category config.fh's c.audio_category
 * chooses (platform_setAudioCategory), so there the device waits for
 * config.fh; a background event before then is queued and reaches
 * audio_suspend() after this. Desktop opened the device with the rest of the
 * engine, as it always has. */
static void open_audio_after_config(void) {
#ifdef CLOVE_IOS
    audio_init(true);
    platform_audioOpened(audio_isAvailable());
#endif
}

int fh_main_activity_load(int argc, char *argv[]) {
    /* Before anything looks for main.fh or opens the window (iOS: SDL hints,
     * chdir into the bundled game). Nothing on desktop. */
    platform_init(argc, argv);
    script_log_version(NULL);
    fh_init();
    clove_reload = false;
    clove_running = true;
    loopData.called_quit = false;
    loopData.loop_over = false;
    loopData.trace_frames = SDL_getenv("CLOVE_FRAME_TRACE") != NULL;
    loopData.focused = -1;
    loopData.resize_pending = false;
    loopData.prog = fh_new_program();
    if (!loopData.prog) {
        clove_error("ERROR: out of memory for initializing language FH\n");
        return 1;
    }

    keyboard_init();
#ifdef CLOVE_TEST_INPUT
    /* The joysticks that are there when the game starts (tests/input). */
    extern bool clove_test_input_at_start(void);
    if (!clove_test_input_at_start()) {
        return 1;
    }
#endif
    joystick_init();
    timer_init();
    touch_init();

    filesystem_init(argv[0], true);

    graphics_particlesystem_init();

    //filesystem_setIdentity("./");

    /* iOS: after config.fh, open_audio_after_config(). */
#ifndef CLOVE_IOS
    audio_init(true);
#endif

    printf("%s %s \n", "Platform:", filesystem_getOS());

    graphics_init(800, 600, 0, 1, 1);
    if (!graphics_isCreated()) {
        return clove_fail_graphics();
    }

    /* Background / foreground / low memory / terminating. Installed as soon
     * as SDL is up, so that going to the background during a long love_load
     * already stops the first frame from drawing. */
    lifecycle_init(lifecycle_callback);

    graphics_setBordless(0);
    graphics_setVsync(true);
    graphics_setFullscreen(false, 0);

    graphics_geometry_init();
    ui_init();

    graphics_loadAndSetIcon("icon.png");

    love_Version const *version = love_getVersion();
    printf("%s %s %d.%d.%d \n", "CLove version - ",
           version->codename, version->major, version->minor, version->revision);
    printf("FH version - %s\n", FH_VERSION);

    fh_keyboard_register(loopData.prog);
    fh_mouse_register(loopData.prog);
    fh_touch_register(loopData.prog);
    fh_haptics_register(loopData.prog);
    fh_motion_register(loopData.prog);
    fh_store_register(loopData.prog);
    fh_joystick_register(loopData.prog);
    fh_timer_register(loopData.prog);
    fh_graphics_geometry_register(loopData.prog);
    fh_image_register(loopData.prog);
    fh_graphics_register(loopData.prog);
    fh_graphics_window_register(loopData.prog);
    fh_math_register(loopData.prog);
    fh_graphics_font_register(loopData.prog);
    fh_graphics_bitmap_font_register(loopData.prog);
    fh_filesystem_register(loopData.prog);
    fh_audio_register(loopData.prog);
    fh_graphics_batch_register(loopData.prog);
    fh_event_register(loopData.prog);
    fh_graphics_mesh_register(loopData.prog);
    fh_graphics_quad_register(loopData.prog);
    fh_graphics_shader_register(loopData.prog);
    fh_graphics_particlesystem_register(loopData.prog);
    fh_ui_register(loopData.prog);
    fh_tween_register(loopData.prog);
    fh_system_register(loopData.prog);
    fh_asset_register(loopData.prog);

    /* The workers are the whole point of love.asset; start them once the
     * engine is up, and let clove_finish() join them. */
    asyncload_init(0);
    fh_graphics_canvas_register(loopData.prog);
    fh_physics_register(loopData.prog);
    fh_nav_register(loopData.prog);
    fh_love_register(loopData.prog);
#ifdef CLOVE_3D
    scene_register(loopData.prog);
#endif

    if (fh_namespace_register(loopData.prog) < 0) return clove_fail();
    bool dump_bytecode = false;
    bool run_package = false;

    if (argv[1]) {
        if (strstr(argv[1], ".love"))
            run_package = true;
        else
            clove_error("ERROR: couldn't find pack named \"%s\" to run\n", argv[1]);
    }

    if (argc > 2 && argv[2] && strcmp(argv[2], "true") == 0) {
        dump_bytecode = true;
    }

    int ret = 0;
    if (run_package) {
        ret = fh_run_pack(loopData.prog, dump_bytecode, argv[1], "config.fh", NULL, argv, argc, false);
        if (ret == 0 && fh_config(loopData.prog) < 0) {
            return clove_fail();
        }
        prepare_save_directory();
        open_audio_after_config();
        ret = fh_run_pack(loopData.prog, dump_bytecode, argv[1], "main.fh", "main", argv, argc, true);
    } else {
        ret = fh_run_script_file(loopData.prog, dump_bytecode, "config.fh", NULL, argv, argc, false);
        if (ret == 0 && fh_config(loopData.prog) < 0) {
            return clove_fail();
        }
        prepare_save_directory();
        open_audio_after_config();
        ret = fh_run_script_file(loopData.prog, dump_bytecode, "main.fh", "main", argv, argc, true);
    }

    if (ret < 0) {
        return clove_fail();
    }

    // SDL on macOS may wait indefinitely for a display link on inactive displays.
    if (SDL_getenv("CLOVE_SCREENSHOT")) graphics_setVsync(false);

    loopData.delta = fh_new_number(1);
    loopData.focus = fh_new_bool(false);

    loopData.opt = fh_new_map(loopData.prog);

    /* love_load is optional: without it the state map handed to the other
     * callbacks simply stays empty. */
    if (fh_function_exists(loopData.prog, "love_load") &&
        fh_call_function(loopData.prog, "love_load", NULL, 0, &loopData.opt) < 0) {
        fh_running = false;
        return clove_fail();
    }

    // Events can collect garbage between update and draw, even when the game
    // has no global reference to the value returned by love_load.
    if (fh_add_global_var(loopData.prog, "$clove.state", &loopData.opt) < 0)
        return clove_fail();

#ifdef CLOVE_TEST_INPUT
    extern bool clove_test_input(void);
    if (!clove_test_input()) return clove_fail();
#endif
#ifdef USE_NATIVE
    game_load();
#endif

#ifdef CLOVE_WEB
    emscripten_set_main_loop(lua_main_loop, 60, 1);
#else
    while (clove_running && fh_running) {
        fh_main_loop(argc, argv);
    }
#endif

    /*
     * The logic:
     * When you set an error in FH the boolean "fh_running" will be set automatically to
     * 'false' meaning CLove will stop from running. If that's the case then we want to
     * print the error made because of FH!
     *
     * NOTE:
     * When the error happened because of CLove (not FH) then fh_running will be still set to
     * its default value, 'true', and the "if" from below won't be called but we will still
     * get the errors because of 'clove_error' function called in the errornous function.
     */
    int exit_code = 0;
    if (!fh_running) {
        char message[2048];
        snprintf(message, sizeof(message), "%s", fh_get_error(loopData.prog));
        script_log_error(message);
        clove_error("ERROR: %s\n", message);
        error_screen_show(message);
        exit_code = 1;
    }
    loopData.loop_over = true;

    if (!loopData.called_quit) {
        /* The loop is already over, so love_quit() gets its chance to clean up
         * but no longer gets a say in whether we stop. */
        (void) quit_function();
    }
    return clove_finish(exit_code);
}

#endif
