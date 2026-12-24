// Editor files are text in a real directory. PhysFS rename is copy/delete,
// which cannot replace the original atomically after a failed write.
#include "filesystem.h"
#include "../3rdparty/FH/src/value.h"
#include "../include/filesystem.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#include <sys/stat.h>
#else
#include <sys/stat.h>
#endif

// Check the physical destination separately from the visible PhysFS file.
// A broken overlay could otherwise hide behind the read-only original.
static bool valid_node(const char *path, bool directory, bool *missing) {
#ifdef _WIN32
    DWORD flags = GetFileAttributesA(path);
    if (flags == INVALID_FILE_ATTRIBUTES) {
        *missing = !directory && GetLastError() == ERROR_FILE_NOT_FOUND;
        return *missing;
    }
    return !(flags & FILE_ATTRIBUTE_REPARSE_POINT) &&
           ((flags & FILE_ATTRIBUTE_DIRECTORY) != 0) == directory;
#else
    struct stat status;
    if (lstat(path, &status) != 0) {
        *missing = !directory && errno == ENOENT;
        return *missing;
    }
    return directory ? S_ISDIR(status.st_mode) : S_ISREG(status.st_mode);
#endif
}

static bool destination_matches(char *target, const char *path, const char *expected) {
    char *start = target + strlen(target) - strlen(path);
    bool missing = false;
    if (strpbrk(start, "\\:"))
        return false;
    while (true) {
        char *end = strchr(start, '/');
        if (end)
            *end = 0;
        bool valid = *start && strcmp(start, ".") && strcmp(start, "..") &&
                     valid_node(target, end != NULL, &missing);
        if (end)
            *end = '/';
        if (!valid)
            return false;
        if (!end)
            break;
        start = end + 1;
    }
    if (missing)
        return PHYSFS_getWriteDir() != NULL;
    size_t size = 0;
    void *bytes = SDL_LoadFile(target, &size);
    bool match = bytes && size == strlen(expected) && !memcmp(bytes, expected, size);
    SDL_free(bytes);
    return match;
}

static bool source_matches(const char *path, const char *expected) {
    char *bytes = NULL;
    int count = filesystem_read(path, &bytes);
    bool match = count >= 0 && (size_t)count == strlen(expected) &&
                 memcmp(bytes, expected, (size_t)count) == 0;
    free(bytes);
    return match;
}

// A new file, never one that is already there. fopen()'s "x" says the same, but
// msvcrt.dll, the C library of a MinGW-w64 cross-build, refuses that mode.
static FILE *create_file(const char *path) {
#ifdef _WIN32
    int descriptor =
        _open(path, _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY, _S_IREAD | _S_IWRITE);
    if (descriptor < 0)
        return NULL;
    FILE *file = _fdopen(descriptor, "wb");
    if (!file)
        _close(descriptor);
    return file;
#else
    return fopen(path, "wbx");
#endif
}

static bool stage_text(const char *temporary, const char *text) {
    FILE *file = create_file(temporary);
    if (!file)
        return false;
    size_t size = strlen(text);
    bool written = fwrite(text, 1, size, file) == size;
    if (fclose(file) == 0 && written)
        return true;
    if (!SDL_RemovePath(temporary))
        SDL_Log("Could not remove %s: %s", temporary, SDL_GetError());
    return false;
}

static const char *replace_text(const char *path, const char *expected, const char *text) {
    // Resolve only files PhysFS can already read. It disallows parent paths,
    // absolute names and symbolic links. A mounted write directory takes
    // precedence over the original bundled document on subsequent reads.
    const char *root = PHYSFS_getWriteDir();
    if (!root)
        root = ".";
    if (!source_matches(path, expected))
        return "changed on disk or unreadable";
    char *target = NULL, *temporary = NULL;
    const char *error = "could not stage document";
    if (SDL_asprintf(&target, "%s/%s", root, path) >= 0 &&
        destination_matches(target, path, expected) &&
        SDL_asprintf(&temporary, "%s.%" SDL_PRIu64 ".tmp", target, SDL_GetTicksNS()) >= 0 &&
        stage_text(temporary, text)) {
        if (!source_matches(path, expected) || !destination_matches(target, path, expected))
            error = "changed on disk while saving";
        else
            error = SDL_RenamePath(temporary, target) ? NULL : "could not replace document";
        if (error && !SDL_RemovePath(temporary))
            SDL_Log("Could not remove %s: %s", temporary, SDL_GetError());
    }
    SDL_free(temporary);
    SDL_free(target);
    return error;
}

int fn_love_filesystem_saveDocument(struct fh_program *prog, struct fh_value *ret,
                                    struct fh_value *args, int n_args) {
    enum { argument_count = 3 };
    if (n_args != argument_count)
        return fh_set_error(prog, "saveDocument expects path, original text and new text");
    for (int i = 0; i < argument_count; ++i) {
        if (!fh_is_string(&args[i]) ||
            strlen(fh_get_string(&args[i])) + 1 != ((struct fh_string *)args[i].data.obj)->size)
            return fh_set_error(prog, "saveDocument expects plain text");
    }
    const char *path = fh_get_string(&args[0]);
    const char *error = replace_text(path, fh_get_string(&args[1]), fh_get_string(&args[2]));
    if (error)
        return fh_set_error(prog, "%s %s", path, error);
    *ret = fh_new_bool(true);
    return 0;
}
