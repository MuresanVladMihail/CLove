#include <SDL3/SDL.h>
#include <stdlib.h>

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

// Only linked into the test executable. The regular SDL event pump delivers
// these to exactly the same callbacks as physical keyboard and mouse input.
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
