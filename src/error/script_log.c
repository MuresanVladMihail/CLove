#include "script_log.h"
#include <string.h>
#include "../include/filesystem.h"

#ifndef CLOVE_ENGINE_COMMIT
#define CLOVE_ENGINE_COMMIT "unknown"
#endif

enum { VERSION_BYTES = 128, TIME_BYTES = 32 };
static char game_version[VERSION_BYTES];

void script_log_version(const char *version) {
    SDL_strlcpy(game_version, version && *version ? version : "unknown", sizeof game_version);
    game_version[strcspn(game_version, "\r\n")] = '\0';
}

static void timestamp(char *out) {
    SDL_Time now;
    SDL_DateTime utc;
    if (!SDL_GetCurrentTime(&now) || !SDL_TimeToDateTime(now, &utc, false)) {
        SDL_strlcpy(out, "unknown", TIME_BYTES);
        return;
    }
    SDL_snprintf(out, TIME_BYTES, "%04d-%02d-%02dT%02d:%02d:%02dZ", utc.year, utc.month,
                 utc.day, utc.hour, utc.minute, utc.second);
}

/* Write the new entry before moving any history. Never use the working
 * directory as a fallback: it may be a read-only app bundle. */
static void rotate(const char *dir, const char *entry, int length) {
    static const char *const names[] = {"clove-error.tmp", "clove-error.log",
                                        "clove-error.1.log", "clove-error.2.log"};
    char *paths[SDL_arraysize(names)] = {0};
    for (size_t i = 0; i < SDL_arraysize(names); ++i) {
        if (SDL_asprintf(&paths[i], "%s%s", dir, names[i]) < 0) {
            goto done;
        }
    }
    if (SDL_SaveFile(paths[0], entry, (size_t)length)) {
        for (size_t i = SDL_arraysize(paths) - 1; i > 0; --i) {
            SDL_RenamePath(paths[i - 1], paths[i]);
        }
    }
done:
    for (size_t i = 0; i < SDL_arraysize(paths); ++i) {
        SDL_free(paths[i]);
    }
}

void script_log_error(const char *message) {
    char *dir = SDL_GetPrefPath(filesystem_getSaveOrganization(), filesystem_getSaveIdentity());
    if (!dir) {
        return;
    }
    char when[TIME_BYTES];
    timestamp(when);
    char *entry = NULL;
    int length = SDL_asprintf(&entry, "UTC: %s\nGame: %s\nEngine: %s\nSystem: %s\n%s\n",
                              when, game_version, CLOVE_ENGINE_COMMIT, SDL_GetPlatform(), message);
    if (length > 0) {
        rotate(dir, entry, length);
    }
    SDL_free(entry);
    SDL_free(dir);
}
