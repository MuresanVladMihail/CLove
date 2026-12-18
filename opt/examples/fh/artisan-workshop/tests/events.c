#include <SDL3/SDL.h>

// Use CLove's own opt-in input fixture, compiled only into the test executable.
static bool gesture(float x, float y, float end_x, float end_y) {
    SDL_Event down = {.button = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN,
                                  .button = SDL_BUTTON_LEFT, .x = x, .y = y}};
    SDL_Event up = {.button = {.type = SDL_EVENT_MOUSE_BUTTON_UP,
                                .button = SDL_BUTTON_LEFT, .x = end_x, .y = end_y}};
    return SDL_PushEvent(&down) && SDL_PushEvent(&up);
}

bool clove_test_input(void) {
    return gesture(350, 596, 350, 596) && gesture(892, 193, 892, 193) &&
           gesture(913, 588, 913, 588) && gesture(892, 193, 420, 270) &&
           gesture(800, 193, 800, 193) && gesture(503, 686, 503, 686) &&
           gesture(536, 386, 536, 386);
}
