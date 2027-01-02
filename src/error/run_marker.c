#include "run_marker.h"
#include "script_log.h"
#include "../include/filesystem.h"

/* One byte in a file that is never deleted: '1' while a run is open, '0' once
 * it closed. Whoever holds the lock owns the byte, and the lock dies with the
 * process, so a second instance neither reports the first one as crashed nor
 * touches its byte. Deleting the file instead would let a launch lock the old
 * file while another one makes a new one. */
enum { RUN_CLOSED = '0', RUN_OPEN = '1' };

#ifdef _WIN32
#include <windows.h>
static HANDLE owner = INVALID_HANDLE_VALUE;

static bool claim(const char *path) {
    wchar_t *wide = (wchar_t *)SDL_iconv_string("UTF-16LE", "UTF-8", path, SDL_strlen(path) + 1);
    if (!wide) {
        return false;
    }
    /* No sharing: the handle is the lock. */
    owner = CreateFileW(wide, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_ALWAYS,
                        FILE_ATTRIBUTE_NORMAL, NULL);
    SDL_free(wide);
    return owner != INVALID_HANDLE_VALUE;
}

static char read_state(void) {
    char state = RUN_CLOSED;
    DWORD got = 0;
    SetFilePointer(owner, 0, NULL, FILE_BEGIN);
    return ReadFile(owner, &state, 1, &got, NULL) && got == 1 ? state : RUN_CLOSED;
}

static void write_state(char state) {
    DWORD put = 0;
    SetFilePointer(owner, 0, NULL, FILE_BEGIN);
    (void)WriteFile(owner, &state, 1, &put, NULL);
}

static void release(void) {
    CloseHandle(owner);
    owner = INVALID_HANDLE_VALUE;
}
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

static int owner = -1;

static bool claim(const char *path) {
    owner = open(path, O_CREAT | O_RDWR | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC, S_IRUSR | S_IWUSR);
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

static char read_state(void) {
    char state = RUN_CLOSED;
    return pread(owner, &state, 1, 0) == 1 ? state : RUN_CLOSED;
}

static void write_state(char state) {
    ssize_t put = pwrite(owner, &state, 1, 0);
    (void)put;
}

static void release(void) {
    close(owner);
    owner = -1;
}
#endif

static bool running;

void run_marker_start(void) {
    if (running) {
        return;
    }
    char *dir = SDL_GetPrefPath(filesystem_getSaveOrganization(), filesystem_getSaveIdentity());
    if (!dir) {
        return;
    }
    char *path = NULL;
    int length = SDL_asprintf(&path, "%sclove-running", dir);
    SDL_free(dir);
    if (length > 0 && claim(path)) {
        running = true;
        bool stale = read_state() == RUN_OPEN;
        write_state(RUN_OPEN);
        if (stale) {
            script_log_error("The last run did not close normally.");
        }
    }
    SDL_free(path);
}

void run_marker_stop(void) {
    if (running) {
        write_state(RUN_CLOSED);
        release();
        running = false;
    }
}
