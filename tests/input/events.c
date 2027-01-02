#include <SDL3/SDL.h>
#include <stdlib.h>

#include "../../src/include/touch.h"

// SDL's own entry point for a backend whose device has changed format. Not in
// SDL's public API; the test executable links SDL statically, so it is there.
typedef struct SDL_AudioDevice SDL_AudioDevice;
extern SDL_AudioDevice *SDL_FindPhysicalAudioDeviceByHandle(void *handle);
extern bool SDL_AudioDeviceFormatChanged(SDL_AudioDevice *device, const SDL_AudioSpec *newspec,
                                         int new_sample_frames);

// The device the game plays through changes format under it, the way it does
// when the system moves the output to a monitor or a headset with more channels:
// from stereo float to 8 channels of 8-bit samples. A frame keeps its size (8
// bytes), and so does the device's buffer, because the dummy and disk drivers
// allocate theirs only when they open. tests/audio_device checks that the sound
// carries on at its speed; mojoAL's bug made it four times too fast, a signal
// well clear of how unevenly the dummy driver keeps time on a busy CI runner.
static SDL_AudioDevice *audio_device;
static SDL_AudioSpec audio_spec;
static int audio_sample_frames;

// On SDL's timer thread, as a backend reports a change from its own thread.
static Uint32 SDLCALL change_audio_format(void *userdata, SDL_TimerID timer, Uint32 interval) {
    (void)userdata;
    (void)timer;
    (void)interval;
    if (!SDL_AudioDeviceFormatChanged(audio_device, &audio_spec, audio_sample_frames)) {
        SDL_Log("CLOVE_TEST_INPUT=audio-format: no device format change: %s", SDL_GetError());
        _Exit(EXIT_FAILURE); // the test would pass without testing anything
    }
    SDL_Log("CLOVE_TEST_INPUT=audio-format: the device has %d channels now", audio_spec.channels);
    return 0;
}

static bool schedule_audio_format_change(void) {
    const Uint32 delay_ms = 700; // tests/audio_device measures before and after
    const char *driver = SDL_GetCurrentAudioDriver();
    if (!driver || (SDL_strcmp(driver, "dummy") != 0 && SDL_strcmp(driver, "disk") != 0)) {
        SDL_Log("CLOVE_TEST_INPUT=audio-format needs SDL_AUDIO_DRIVER=dummy or disk, not %s",
                driver ? driver : "none");
        return false;
    }
    if (!SDL_GetAudioDeviceFormat(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &audio_spec,
                                  &audio_sample_frames)) {
        SDL_Log("CLOVE_TEST_INPUT=audio-format: %s", SDL_GetError());
        return false;
    }
    // 32-bit float to 8-bit: four times the channels in the same bytes.
    const int widen = SDL_AUDIO_BYTESIZE(SDL_AUDIO_F32) / SDL_AUDIO_BYTESIZE(SDL_AUDIO_S8);
    const int most_channels = 8; // SDL's limit
    if (audio_spec.format != SDL_AUDIO_F32 || audio_spec.channels * widen > most_channels) {
        SDL_Log("CLOVE_TEST_INPUT=audio-format needs a float device with at most %d channels, "
                "not %s with %d",
                most_channels / widen, SDL_GetAudioFormatName(audio_spec.format),
                audio_spec.channels);
        return false;
    }
    audio_spec.format = SDL_AUDIO_S8;
    audio_spec.channels *= widen;
    // Both drivers have one playback device, and its handle is 1.
    audio_device = SDL_FindPhysicalAudioDeviceByHandle((void *)(size_t)1);
    if (!audio_device) {
        SDL_Log("CLOVE_TEST_INPUT=audio-format: no playback device");
        return false;
    }
    return SDL_AddTimer(delay_ms, change_audio_format, NULL) != 0;
}

// Only linked into the test executable (cmake -DCLOVE_TEST_INPUT=ON). The
// regular SDL event pump delivers these to exactly the same callbacks as
// physical keyboard, mouse and touch input; lifecycle events reach the
// engine's event watch the way the OS's own do (SDL_PushEvent calls the
// watchers, then queues the event, which the pump skips).
//
// CLOVE_TEST_INPUT selects what is pushed, after love_load, before the first
// frame:
//
//   buttons    mouse buttons, a wheel step, Escape (tests/input/main.fh)
//   escape     Escape alone
//   touch      two fingers and a third, touch-synthesized and real mouse
//              presses (tests/fh/test_touch_events.fh)
//   lifecycle  background now; from a timer thread 400 ms later foreground
//              and low memory, each transition twice as SDL on iOS sends
//              it (tests/fh/test_lifecycle_background.fh)
//   terminate  the OS ending the app (tests/fh/test_lifecycle_terminate.fh)
//   quit       the window's close button (tests/callback_error/quit.fh)
//   audio-format  the dummy device changes format 700 ms in (tests/audio_device)
//   gamepad    five virtual joysticks plugged in, two of them before the
//              engine starts its joysticks (clove_test_input_at_start()),
//              see tests/input/gamepad.c and tests/fh/test_gamepad.fh
//   reload / editor  F5 / F8 pressed and released

// tests/input/gamepad.c
bool clove_test_gamepad_at_start(void);
bool clove_test_gamepad(void);

// Called before the engine starts its joysticks, for the devices a game finds
// there when it starts.
bool clove_test_input_at_start(void) {
    const char *test = SDL_getenv("CLOVE_TEST_INPUT");
    if (test && SDL_strcmp(test, "gamepad") == 0)
        return clove_test_gamepad_at_start();
    return true;
}

/* A touch device id SDL has never heard of, as a touch screen's would be:
 * SDL_GetTouchDeviceType() answers "invalid" for it, which the engine treats
 * as a screen. */
#define TEST_TOUCH_DEVICE ((SDL_TouchID)0x7e57)

static bool push_finger(Uint32 type, SDL_TouchID device, SDL_FingerID finger, float x, float y,
                        float dx, float dy, float pressure) {
    SDL_Event e;
    SDL_zero(e);
    e.tfinger.type = type;
    e.tfinger.touchID = device;
    e.tfinger.fingerID = finger;
    e.tfinger.x = x;
    e.tfinger.y = y;
    e.tfinger.dx = dx;
    e.tfinger.dy = dy;
    e.tfinger.pressure = pressure;
    return SDL_PushEvent(&e);
}

static bool push_button(Uint32 type, SDL_MouseID which, Uint8 button, float x, float y) {
    SDL_Event e;
    SDL_zero(e);
    e.button.type = type;
    e.button.which = which;
    e.button.button = button;
    e.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.x = x;
    e.button.y = y;
    return SDL_PushEvent(&e);
}

static bool push_type(Uint32 type) {
    SDL_Event e;
    SDL_zero(e);
    e.type = type;
    return SDL_PushEvent(&e);
}

/* One finger event the fixture sends; x, y, dx, dy are 0..1 of the window. */
typedef struct {
    Uint32 type;
    SDL_TouchID device;
    SDL_FingerID finger;
    float x, y, dx, dy, pressure;
} FingerStep;

/* One mouse button event: who sent it (SDL_TOUCH_MOUSEID: made up from a
 * finger), where, in window points. */
typedef struct {
    Uint32 type;
    SDL_MouseID which;
    Uint8 button;
    float x, y;
} ButtonStep;

/* Finger 100 down at (1/4, 1/2) and finger 200 at (3/4, 1/2): ids 1 and 2.
 * 200 moves up a quarter. 100 lifts, so the next finger, 300, gets id 1
 * again -- the lowest free one. 200 is cancelled, which releases id 2.
 * 300 stays down for the script to poll. Then an Apple Pencil's tip, which SDL
 * reports as finger 1 of SDL_PEN_TOUCHID, lands as id 2 without pressing and
 * presses to 3/4. tests/fh/test_touch_events.fh checks each of these numbers. */
static const FingerStep finger_steps[] = {
    {SDL_EVENT_FINGER_DOWN, TEST_TOUCH_DEVICE, 100, 0.25f, 0.5f, 0.0f, 0.0f, 1.0f},
    {SDL_EVENT_FINGER_DOWN, TEST_TOUCH_DEVICE, 200, 0.75f, 0.5f, 0.0f, 0.0f, 0.5f},
    {SDL_EVENT_FINGER_MOTION, TEST_TOUCH_DEVICE, 200, 0.75f, 0.25f, 0.0f, -0.25f, 0.5f},
    {SDL_EVENT_FINGER_UP, TEST_TOUCH_DEVICE, 100, 0.25f, 0.5f, 0.0f, 0.0f, 0.0f},
    {SDL_EVENT_FINGER_DOWN, TEST_TOUCH_DEVICE, 300, 0.5f, 0.5f, 0.0f, 0.0f, 1.0f},
    {SDL_EVENT_FINGER_CANCELED, TEST_TOUCH_DEVICE, 200, 0.75f, 0.25f, 0.0f, 0.0f, 0.0f},
    {SDL_EVENT_FINGER_DOWN, SDL_PEN_TOUCHID, 1, 0.25f, 0.25f, 0.0f, 0.0f, 0.0f},
    {SDL_EVENT_FINGER_MOTION, SDL_PEN_TOUCHID, 1, 0.25f, 0.25f, 0.0f, 0.0f, 0.75f},
};

/* Then the mouse: a left press that SDL synthesized from a finger (istouch)
 * and a right press from a real mouse (not), and a left one from a pen. */
static const ButtonStep button_steps[] = {
    {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, 10, 20},
    {SDL_EVENT_MOUSE_BUTTON_UP, SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, 10, 20},
    {SDL_EVENT_MOUSE_BUTTON_DOWN, 1, SDL_BUTTON_RIGHT, 30, 40},
    {SDL_EVENT_MOUSE_BUTTON_UP, 1, SDL_BUTTON_RIGHT, 30, 40},
    {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_PEN_MOUSEID, SDL_BUTTON_LEFT, 50, 60},
    {SDL_EVENT_MOUSE_BUTTON_UP, SDL_PEN_MOUSEID, SDL_BUTTON_LEFT, 50, 60},
};

static bool push_touch(void) {
    for (size_t i = 0; i < SDL_arraysize(finger_steps); i++) {
        const FingerStep *f = &finger_steps[i];
        if (!push_finger(f->type, f->device, f->finger, f->x, f->y, f->dx, f->dy, f->pressure)) {
            return false;
        }
    }
    for (size_t i = 0; i < SDL_arraysize(button_steps); i++) {
        const ButtonStep *b = &button_steps[i];
        if (!push_button(b->type, b->which, b->button, b->x, b->y)) {
            return false;
        }
    }
    return true;
}

/* SDL on iOS reports every transition twice (the UIScene delegate and the
 * UIApplication notification), so the fixture does too: the script must
 * still hear each one once. */
static bool push_twice(Uint32 type) { return push_type(type) && push_type(type); }

/* From SDL's timer thread, as an OS callback might arrive on another
 * thread: the engine must not run the script here, only after its wait. */
static Uint32 SDLCALL come_back(void *userdata, SDL_TimerID timer, Uint32 interval) {
    (void)userdata;
    (void)timer;
    (void)interval;
    push_twice(SDL_EVENT_WILL_ENTER_FOREGROUND);
    push_twice(SDL_EVENT_DID_ENTER_FOREGROUND);
    push_type(SDL_EVENT_LOW_MEMORY);
    return 0; /* once */
}

static bool push_lifecycle(void) {
    const Uint32 away_ms = 400; /* tests/fh/test_lifecycle_background.fh measures it */
    // A queued press would arrive after the lifecycle watch. Start with
    // a finger already held when the system takes the app off screen.
    SDL_Event held = {.tfinger = {.type = SDL_EVENT_FINGER_DOWN, .touchID = TEST_TOUCH_DEVICE}};
    touch_handleEvent(&held);
    return push_twice(SDL_EVENT_WILL_ENTER_BACKGROUND) &&
           push_twice(SDL_EVENT_DID_ENTER_BACKGROUND) &&
           SDL_AddTimer(away_ms, come_back, NULL) != 0;
}

bool clove_test_input(void) {
    const char *test = SDL_getenv("CLOVE_TEST_INPUT");
    if (!test) return true;
    if (SDL_strcmp(test, "audio-format") == 0)
        return schedule_audio_format_change();
    if (SDL_strcmp(test, "reload") == 0 || SDL_strcmp(test, "editor") == 0) {
        SDL_Keycode key = SDL_strcmp(test, "reload") == 0 ? SDLK_F5 : SDLK_F8;
        SDL_Event press = {.key = {.type = SDL_EVENT_KEY_DOWN, .key = key}};
        SDL_Event release = {.key = {.type = SDL_EVENT_KEY_UP, .key = key}};
        return SDL_PushEvent(&press) && SDL_PushEvent(&release);
    }

    if (SDL_strcmp(test, "touch") == 0)
        return push_touch();
    if (SDL_strcmp(test, "lifecycle") == 0)
        return push_lifecycle();
    if (SDL_strcmp(test, "interrupt") == 0) /* the control centre: focus only */
        return push_twice(SDL_EVENT_WILL_ENTER_BACKGROUND) &&
               push_twice(SDL_EVENT_DID_ENTER_FOREGROUND);
    if (SDL_strcmp(test, "terminate") == 0)
        return push_type(SDL_EVENT_TERMINATING);
    if (SDL_strcmp(test, "quit") == 0)
        return push_type(SDL_EVENT_QUIT);
    if (SDL_strcmp(test, "gamepad") == 0)
        return clove_test_gamepad();

    SDL_Event events[] = {
        {.button = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN, .button = SDL_BUTTON_LEFT}},
        {.button = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN, .button = SDL_BUTTON_RIGHT}},
        {.wheel = {.type = SDL_EVENT_MOUSE_WHEEL, .y = 1}},
        {.button = {.type = SDL_EVENT_MOUSE_BUTTON_UP, .button = SDL_BUTTON_LEFT}},
        {.key = {.type = SDL_EVENT_KEY_DOWN, .key = SDLK_ESCAPE}},
    };
    int last = SDL_arraysize(events) - 1;
    int first = SDL_strcmp(test, "escape") == 0 ? last : 0;
    for (int i = first; i <= last; ++i) {
        if (!SDL_PushEvent(&events[i])) return false;
    }
    return true;
}
