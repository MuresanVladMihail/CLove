#include "run_marker.h"
#include "script_log.h"
#include "../include/filesystem.h"

#ifdef _WIN32
#include <windows.h>
static HANDLE owner = INVALID_HANDLE_VALUE;

static bool claim(const char *path, bool *stale) {
    wchar_t *wide = (wchar_t *)SDL_iconv_string("UTF-16LE", "UTF-8", path, SDL_strlen(path) + 1);
    if (!wide) {
        return false;
    }
    owner = CreateFileW(wide, GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    *stale = GetLastError() == ERROR_ALREADY_EXISTS;
    SDL_free(wide);
    return owner != INVALID_HANDLE_VALUE;
}

static void release(const char *path) {
    CloseHandle(owner);
    owner = INVALID_HANDLE_VALUE;
    SDL_RemovePath(path);
}
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

static int owner = -1;

/* The lock dies with the process. A second running instance must neither
 * report the first one as crashed nor remove its marker. */
static bool claim(const char *path, bool *stale) {
    owner = open(path, O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, S_IRUSR | S_IWUSR);
    *stale = owner < 0;
    if (*stale) {
        owner = open(path, O_WRONLY | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC);
    }
    if (owner < 0) {
        return false;
    }
    if (flock(owner, LOCK_EX | LOCK_NB) != 0) {
        close(owner);
        owner = -1;
        return false;
    }
    return true;
}

static void release(const char *path) {
    SDL_RemovePath(path);
    close(owner);
    owner = -1;
}
#endif

static char *marker;

void run_marker_start(void) {
    if (marker) {
        return;
    }
    char *dir = SDL_GetPrefPath(filesystem_getSaveOrganization(), filesystem_getSaveIdentity());
    if (!dir) {
        return;
    }
    char *path = NULL;
    int length = SDL_asprintf(&path, "%sclove-running", dir);
    SDL_free(dir);
    bool stale = false;
    if (length <= 0 || !claim(path, &stale)) {
        SDL_free(path);
        return;
    }
    marker = path;
    if (stale) {
        script_log_error("The last run did not close normally.");
    }
}

void run_marker_stop(void) {
    if (marker) {
        release(marker);
        SDL_free(marker);
        marker = NULL;
    }
}
