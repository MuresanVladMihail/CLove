#include <SDL3/SDL.h>

// Only linked into the test executable. The regular SDL event pump delivers
// these to exactly the same callbacks as physical keyboard and mouse input.
bool clove_test_input(void) {
    const char *test = SDL_getenv("CLOVE_TEST_INPUT");
    if (!test) return true;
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
