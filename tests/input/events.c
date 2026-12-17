#include <SDL3/SDL.h>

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

/* A touch device id SDL has never heard of, as a touch screen's would be:
 * SDL_GetTouchDeviceType() answers "invalid" for it, which the engine treats
 * as a screen. */
#define TEST_TOUCH_DEVICE ((SDL_TouchID) 0x7e57)

static bool push_finger(Uint32 type, SDL_FingerID finger, float x, float y,
                        float dx, float dy, float pressure) {
    SDL_Event e;
    SDL_zero(e);
    e.tfinger.type = type;
    e.tfinger.touchID = TEST_TOUCH_DEVICE;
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

/* Finger 100 down at (1/4, 1/2) and finger 200 at (3/4, 1/2): ids 1 and 2.
 * 200 moves up a quarter. 100 lifts, so the next finger, 300, gets id 1
 * again -- the lowest free one. 200 is cancelled, which releases id 2.
 * 300 stays down for the script to poll. Then the mouse: a left press that
 * SDL synthesized from a finger (istouch) and a right press from a real
 * mouse (not). */
static bool push_touch(void) {
    return push_finger(SDL_EVENT_FINGER_DOWN, 100, 0.25f, 0.5f, 0.0f, 0.0f, 1.0f)
        && push_finger(SDL_EVENT_FINGER_DOWN, 200, 0.75f, 0.5f, 0.0f, 0.0f, 0.5f)
        && push_finger(SDL_EVENT_FINGER_MOTION, 200, 0.75f, 0.25f, 0.0f, -0.25f, 0.5f)
        && push_finger(SDL_EVENT_FINGER_UP, 100, 0.25f, 0.5f, 0.0f, 0.0f, 0.0f)
        && push_finger(SDL_EVENT_FINGER_DOWN, 300, 0.5f, 0.5f, 0.0f, 0.0f, 1.0f)
        && push_finger(SDL_EVENT_FINGER_CANCELED, 200, 0.75f, 0.25f, 0.0f, 0.0f, 0.0f)
        && push_button(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, 10, 20)
        && push_button(SDL_EVENT_MOUSE_BUTTON_UP, SDL_TOUCH_MOUSEID, SDL_BUTTON_LEFT, 10, 20)
        && push_button(SDL_EVENT_MOUSE_BUTTON_DOWN, 1, SDL_BUTTON_RIGHT, 30, 40)
        && push_button(SDL_EVENT_MOUSE_BUTTON_UP, 1, SDL_BUTTON_RIGHT, 30, 40);
}

/* SDL on iOS reports every transition twice (the UIScene delegate and the
 * UIApplication notification), so the fixture does too: the script must
 * still hear each one once. */
static bool push_twice(Uint32 type) {
    return push_type(type) && push_type(type);
}

/* From SDL's timer thread, as an OS callback might arrive on another
 * thread: the engine must not run the script here, only after its wait. */
static Uint32 SDLCALL come_back(void *userdata, SDL_TimerID timer, Uint32 interval) {
    (void) userdata;
    (void) timer;
    (void) interval;
    push_twice(SDL_EVENT_WILL_ENTER_FOREGROUND);
    push_twice(SDL_EVENT_DID_ENTER_FOREGROUND);
    push_type(SDL_EVENT_LOW_MEMORY);
    return 0;   /* once */
}

static bool push_lifecycle(void) {
    return push_twice(SDL_EVENT_WILL_ENTER_BACKGROUND)
        && push_twice(SDL_EVENT_DID_ENTER_BACKGROUND)
        && SDL_AddTimer(400, come_back, NULL) != 0;
}

bool clove_test_input(void) {
    const char *test = SDL_getenv("CLOVE_TEST_INPUT");
    if (!test) return true;

    if (SDL_strcmp(test, "touch") == 0) return push_touch();
    if (SDL_strcmp(test, "lifecycle") == 0) return push_lifecycle();
    if (SDL_strcmp(test, "terminate") == 0) return push_type(SDL_EVENT_TERMINATING);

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
