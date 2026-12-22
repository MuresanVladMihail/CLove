/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include "../include/filesystem.h"
#include "../include/utils.h"

#include <limits.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include <ctype.h>

#ifdef CLOVE_WINDOWS
#include <direct.h>
#define getcwd _getcwd // apparently getcwd is dreprecated on windows
#include <io.h>
#define access _access
#include <windows.h>
#else
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#endif


static struct {
    const char* os;
    /*
     * used when use_physfs is 'true' to
     * determine the mouting point
     */
    char* source;
    /**
     * @brief hasIdentitySet most physfs features do not work
     * until you set the identity folder, we have to check for that
     * before executing a function
     */
    bool hasIdentitySet;

    /* The save directory's two names, for SDL_GetPrefPath(): config.fh's
     * c.organization and c.identity (and, on iOS, setIdentity()). NULL means
     * the default, which is what love.filesystem.getSaveDirectory() with no
     * arguments has always used. */
    char *saveOrganization;
    char *saveIdentity;
    /* the directory filesystem_useSaveDirectory() mounted, to unmount it if
     * the identity changes */
    char *mountedSaveDir;
} moduleData;

#define SAVE_ORGANIZATION_DEFAULT "CLove"
#define SAVE_IDENTITY_DEFAULT "myGame"

void filesystem_init(char* argv0, bool stats) {
#ifdef CLOVE_MACOSX
    moduleData.os = "osx";
#elif CLOVE_IOS
    moduleData.os = "ios";
#elif CLOVE_LINUX
    moduleData.os = "linux";
#elif CLOVE_WINDOWS
    moduleData.os = "windows";
#elif CLOVE_ANDROID
    moduleData.os = "android";
#elif CLOVE_WEB
    moduleData.os = "web";
#else
    moduleData.os = "This OS is not supported";
#endif

    moduleData.source = NULL;
#ifdef USE_PHYSFS
    if (!PHYSFS_init(argv0))
        clove_error(PHYSFS_getLastError());
	PHYSFS_mount("./", NULL, 1);

#endif
    moduleData.hasIdentitySet = false;
    moduleData.saveOrganization = NULL;
    moduleData.saveIdentity = NULL;
    moduleData.mountedSaveDir = NULL;
}

void filesystem_free()
{
#ifdef USE_PHYSFS
    if (PHYSFS_isInit())
        PHYSFS_deinit();
#endif
    free(moduleData.saveOrganization);
    free(moduleData.saveIdentity);
    free(moduleData.mountedSaveDir);
    moduleData.saveOrganization = NULL;
    moduleData.saveIdentity = NULL;
    moduleData.mountedSaveDir = NULL;
}

const char* filesystem_getOS() {
    return moduleData.os;
}

const char* filesystem_getSaveDirectory(const char* company, const char* projName) {
    return SDL_GetPrefPath(company, projName);
}

bool filesystem_getRealPath(const char *path, char *out, size_t size) {
#ifdef USE_PHYSFS
    const char *dir = PHYSFS_getRealDir(path);
    if (dir == NULL) {
        return false;
    }
    size_t length = strlen(dir);
    const char *separator = length > 0 && dir[length - 1] == '/' ? "" : "/";
    int written = snprintf(out, size, "%s%s%s", dir, separator, path);
    return written > 0 && (size_t)written < size;
#else
    (void)path;
    (void)out;
    (void)size;
    return false;
#endif
}

static char *copy_string(const char *s) {
    if (s == NULL) {
        return NULL;
    }
    char *copy = malloc(strlen(s) + 1);
    if (copy) {
        strcpy(copy, s);
    }
    return copy;
}

static bool goes_up(const char *path) {
    for (const char *part = path; part != NULL; part = strchr(part, '/')) {
        part += *part == '/' ? 1 : 0;
        if (strncmp(part, "..", 2) == 0 && (part[2] == '/' || part[2] == '\0')) {
            return true;
        }
    }
    return false;
}

bool filesystem_getWritePath(const char *path, char *out, size_t size) {
    const size_t length = strlen(path);
    if (length == 0 || path[length - 1] == '/' || goes_up(path)) {
        return false;
    }
    if (path[0] == '/') {
        return snprintf(out, size, "%s", path) < (int)size;
    }
    char *save = NULL;
    const char *dir = NULL;
#ifdef USE_PHYSFS
    dir = PHYSFS_isInit() ? PHYSFS_getWriteDir() : NULL;
#endif
    if (dir == NULL) {
        dir = save =
            SDL_GetPrefPath(filesystem_getSaveOrganization(), filesystem_getSaveIdentity());
    }
    int written = 0;
    if (dir != NULL && dir[0] != '\0') {
        const char *separator = dir[strlen(dir) - 1] == '/' ? "" : "/";
        written = snprintf(out, size, "%s%s%s", dir, separator, path);
    }
    SDL_free(save);
    return written > 0 && (size_t)written < size;
}

const char *filesystem_getSaveOrganization(void) {
    return moduleData.saveOrganization ? moduleData.saveOrganization : SAVE_ORGANIZATION_DEFAULT;
}

const char *filesystem_getSaveIdentity(void) {
    return moduleData.saveIdentity ? moduleData.saveIdentity : SAVE_IDENTITY_DEFAULT;
}

/* The same rule setIdentity() has always applied to its folder name: one
 * plain path component, which is all SDL_GetPrefPath() takes too. */
static bool is_plain_name(const char *name) {
    return name != NULL && name[0] != '\0' && strcmp(name, ".") != 0 && strcmp(name, "..") != 0 &&
           strchr(name, '/') == NULL && strchr(name, '\\') == NULL;
}

bool filesystem_setSaveIdentity(const char *organization, const char *identity) {
    if (organization != NULL && !is_plain_name(organization)) {
        clove_error("Error: the save organization '%s' is not a plain folder name\n", organization);
        return false;
    }
    if (identity != NULL && !is_plain_name(identity)) {
        clove_error("Error: the save identity '%s' is not a plain folder name\n", identity);
        return false;
    }
    if (organization != NULL) {
        char *copy = copy_string(organization);
        if (!copy) {
            return false;
        }
        free(moduleData.saveOrganization);
        moduleData.saveOrganization = copy;
    }
    if (identity != NULL) {
        char *copy = copy_string(identity);
        if (!copy) {
            return false;
        }
        free(moduleData.saveIdentity);
        moduleData.saveIdentity = copy;
    }
    return true;
}

#ifdef USE_PHYSFS
/* Readable too, and ahead of the game's own files, so a saved file shadows a
 * shipped default of the same name (setIdentity() mounts the same way). An
 * earlier save directory goes away first. */
static bool mountSaveDirectory(const char *dir) {
    if (moduleData.mountedSaveDir && strcmp(moduleData.mountedSaveDir, dir) != 0) {
        PHYSFS_unmount(moduleData.mountedSaveDir);
        free(moduleData.mountedSaveDir);
        moduleData.mountedSaveDir = NULL;
    }
    if (moduleData.mountedSaveDir == NULL) {
        if (!PHYSFS_mount(dir, NULL, 0)) {
            clove_error("Error: cannot read the save directory %s: %s\n", dir,
                        PHYSFS_getLastError());
            return false;
        }
        moduleData.mountedSaveDir = copy_string(dir);
    }
    return true;
}
#endif

bool filesystem_useSaveDirectory(void) {
#ifdef USE_PHYSFS
    /* SDL_GetPrefPath() creates the directory if it is missing and ends it
     * with a separator: <user data>/<organization>/<identity>/. On iOS that
     * is <app container>/Library/Application Support/<org>/<identity>/,
     * which is writable, backed up, and survives app updates -- unlike the
     * app bundle, which a device does not let the app write at all. */
    char *dir = SDL_GetPrefPath(filesystem_getSaveOrganization(), filesystem_getSaveIdentity());
    if (dir == NULL) {
        clove_error("Error: no save directory: %s\n", SDL_GetError());
        return false;
    }

    bool ok = PHYSFS_setWriteDir(dir) != 0;
    if (!ok) {
        clove_error("Error: cannot write to the save directory %s: %s\n", dir,
                    PHYSFS_getLastError());
    } else if (!mountSaveDirectory(dir)) {
        PHYSFS_setWriteDir(NULL);
        ok = false;
    }
    SDL_free(dir);
    if (ok) {
        moduleData.hasIdentitySet = true;
    }
    return ok;
#else
    clove_error("the save directory needs PhysFS.");
    return false;
#endif
}

bool filesystem_hasWriteDirectory(void) {
#ifdef USE_PHYSFS
    return PHYSFS_isInit() && PHYSFS_getWriteDir() != NULL;
#else
    return false;
#endif
}

bool filesystem_contain(const char* a, const char* b) {
    return strstr(a,b) != NULL;
}
/*
 * This functions checks to see if two strings are the same
 * If you pass a number to argument 'l' then clove will
 * dheck for equality untill the point of 'l' value
 */
bool filesystem_equals(const char* a, const char* b, int l) {
    if (l > 0) {
        if(strncmp(a, b, l) == 0)
            return true;
    } else {
        if (strcmp(a, b) == 0)
            return true;
    }
    return false;
}

bool filesystem_exists(const char* name)
{
#ifndef USE_PHYSFS
    FILE* file = fopen(name,"r");
    if(!file){
        return 0;
    }

    fclose(file);
    return 1;

#else
    return PHYSFS_exists(name);
#endif

}

bool filesystem_getInfo(const char* path, struct FileInfo *info)
{
	#ifndef USE_PHYSFS
	clove_error("filesystem:isFile is supported just with PHYSFS");
	return 0;
	#endif
    if (!PHYSFS_isInit()) {
        clove_error("PHYSFS is not initialized");
        return false;
    }
	PHYSFS_Stat stat = {};
	if (!PHYSFS_stat(path, &stat)) {
		clove_error("Couldn't fetch information about path %s\n", path);
        return false;
	}
	info->modtime = stat.modtime;
	info->accesstime = stat.accesstime;
	info->createtime = stat.createtime;
	info->size = stat.filesize;

	if (stat.filetype == PHYSFS_FILETYPE_REGULAR) {
		info->type = FileType_REGULAR;
	} else if (stat.filetype == PHYSFS_FILETYPE_SYMLINK) {
		info->type = FileType_DIRECTORY;
	} else if (stat.filetype == PHYSFS_FILETYPE_DIRECTORY) {
		info->type = FileType_DIRECTORY;
	} else {
		info->type = FileType_OTHER;
	}
    return true;
}

int filesystem_write(const char* name, const char* data)
{

#ifdef USE_PHYSFS
    PHYSFS_File* file;
    file = PHYSFS_openWrite(name);
    if(! file) {
        clove_error(PHYSFS_getLastError());
        return -1;
    }

    int write_size = PHYSFS_write(file, data, sizeof(char), strlen(data));
    if (write_size == -1) {
        clove_error(PHYSFS_getLastError());
        return -2;
    }

    PHYSFS_close(file);

    return write_size;

#else
    FILE* file = fopen(name, "w");
    if(!file){
        clove_error("Couldn't open filename %s\n", name);
        return -1;
    }

    fseek(file,0,SEEK_END);
    long size = ftell(file);
    rewind(file);

    int wrote = fprintf(file, data);
    if (wrote < 0) {
        fclose(file);
        clove_error("Couldn't write to filename %s\n", name);
        return -2;
    }
    fclose(file);

    return size;
#endif
}

int filesystem_append(const char* name, const char* data) {

#ifdef USE_PHYSFS

    PHYSFS_File* file;
    file = PHYSFS_openAppend(name);
    if(! file) {
        clove_error(PHYSFS_getLastError());
        return -1;
    }
    int append_size = PHYSFS_write(file, data, sizeof(char), strlen(data));
    if (append_size == -1) {
        PHYSFS_close(file);
        clove_error(PHYSFS_getLastError());
        return -2;
    }
    PHYSFS_close(file);

    return append_size;

#else

    FILE* file = fopen(name, "a");
    if (!file) {
        clove_error("Couldn't open file %s for appending\n", name);
        return -1;
    }

    fseek(file,0,SEEK_END);
    long size = ftell(file);
    rewind(file);

    int appended = fprintf(file, data);
    if (appended < 0) {
        clove_error("Couldn't write to file %s for appending\n", name);
        fclose(file);
        return -2;
    }
    fclose(file);

    return size;
#endif

}

const char* filesystem_getWorkingDirectory(void) {
    /* The process's own cwd -- which is where CLove loaded main.fh from, and
     * so where a game's relative paths resolve. Note that this is *not* what
     * filesystem_getCurrentDirectory() below returns: that one has always
     * answered PhysFS's base directory, the directory the executable lives in,
     * despite the name. */
    static char buffer[4096];
    if (getcwd(buffer, sizeof(buffer)) == NULL) { return NULL; }
    return buffer;
}

const char* filesystem_getCurrentDirectory() {
/*
#ifndef CLOVE_WEB
    char buffer[1024];
    const char* dir = getcwd(buffer, sizeof(buffer));
    if (dir != NULL)
        return dir;
#endif
    clove_error("Error, Could not get the current directory \n");
*/
    return PHYSFS_getBaseDir();
}

/**
 * mode can be:
 * 0, wether or not the file exist
 * 2, write only
 * 4, read only
 * 6, read and write
 * default is 0
 */
bool filesystem_state(const char* file, int mode) {
    //TODO Look into this
#ifndef CLOVE_WEB
    if (access(file, mode) != -1)
        return true;
#endif
    return false;
}

int filesystem_read(char const* filename, char** output) {

#ifdef USE_PHYSFS

    PHYSFS_File* file;
    file = PHYSFS_openRead(filename);
    if (!file)
        return -1;
    PHYSFS_sint64 size = PHYSFS_fileLength(file);
    if (size < 0 || size > INT_MAX) {
        PHYSFS_close(file);
        return -1;
    }

    *output = malloc((size_t) size + 1);
    if (*output == NULL) {
        PHYSFS_close(file);
        return -1;
    }

    PHYSFS_sint64 count = PHYSFS_readBytes(file, *output, (PHYSFS_uint64)size);
    if (!PHYSFS_close(file) || count != size) {
        free(*output);
        *output = NULL;
        return -1;
    }
    (*output)[count] = '\0';
    return (int)count;

#else
    FILE* infile = fopen(filename, "r");
    if(!infile) {
        return -1;
    }

    fseek(infile, 0, SEEK_END);
    long size = ftell(infile);
    rewind(infile);

    *output = malloc((size_t) size + 1);
    if (*output == NULL) {
        fclose(infile);
        return -1;
    }

    size_t read = fread(*output, 1, (size_t) size, infile);
    fclose(infile);
    (*output)[read] = '\0';

    return (int) read;
#endif
}


bool filesystem_mkDir(const char* path)
{
#ifdef USE_PHYSFS
    return PHYSFS_mkdir(path) != 0;
#else
    /*
#ifdef CLOVE_UNIX
    int result = mkdir(path, 0755);
    if (result == 0) return true;
    if (result == -1) {
        clove_error("Couldn't make new directory %s\n", path);
        return false;
    }
#endif
#ifdef CLOVE_WINDOWS
    bool rez = CreateDirectory(path, NULL);
    if (!rez) {
        clove_error("Couldn't make new directory %s\n", path);
    }
    return rez;
#endif*/
    return false;
#endif
}

bool filesystem_isDir(const char* dir)
{
#ifdef USE_PHYSFS
    return PHYSFS_isDirectory(dir);
#else

    clove_error("isDir feature is supported by enabling physfs.");
    return false;
#endif
}

bool filesystem_isSymLink(const char* name)
{
#ifdef USE_PHYSFS
    return PHYSFS_isSymbolicLink(name) != 0;
#else

    clove_error("isDir feature is supported by enabling physfs.");
    return false;
#endif
}


bool filesystem_setSource(const char* source)
{
    if (source == NULL || source[0] == '\0') {
        clove_error("love.filesystem.setSource: expected a path\n");
        return false;
    }

#ifdef USE_PHYSFS
    // PHYSFS_mount(newDir, mountPoint, appendToPath). The arguments used to
    // be the other way round: it mounted the *previous* source and passed the
    // new one as the mount point -- an absolute host path, which is not a
    // valid place inside the virtual filesystem. So setSource() never mounted
    // what it was given, and could take PhysFS somewhere it aborts.
    if (! PHYSFS_mount(source, NULL, 1))
    {
        clove_error("couldn't mount source: %s (%s)\n", source, PHYSFS_getLastError());
        return false;
    }
#endif

    // The caller's string is theirs: a script's string can be collected the
    // moment the call returns, and moduleData.source used to keep it.
    char* copy = malloc(strlen(source) + 1);
    if (copy == NULL) {
        clove_error("love.filesystem.setSource: out of memory\n");
        return false;
    }
    strcpy(copy, source);

    free(moduleData.source);
    moduleData.source = copy;
    return true;
}

const char* filesystem_getSource() {
    if (moduleData.source == NULL) {
        // SDL3's SDL_GetBasePath() hands back a string SDL owns and never
        // frees on your behalf -- unlike SDL2's, which was the caller's to
        // free. moduleData.source is free()d by setSource(), so it has to be
        // a copy of ours either way.
        const char* base = SDL_GetBasePath();
        if (base == NULL) {
            return "";
        }
        char* copy = malloc(strlen(base) + 1);
        if (copy == NULL) {
            return "";
        }
        strcpy(copy, base);
        moduleData.source = copy;
    }
    return moduleData.source;
}

static bool plain_name(const char *name) {
    return *name && strcmp(name, ".") && strcmp(name, "..") && !strpbrk(name, "/\\:");
}

bool filesystem_setAppIdentity(const char *app, const char *org) {
    if (!plain_name(app) || !plain_name(org))
        return false;
    const char *dir = PHYSFS_getPrefDir(org, app);
    if (!dir || !PHYSFS_mount(dir, NULL, 0))
        return false;
    if (!PHYSFS_setWriteDir(dir)) {
        if (!PHYSFS_unmount(dir))
            SDL_Log("Could not unmount application directory %s", dir);
        return false;
    }
    moduleData.hasIdentitySet = true;
    return true;
}

bool filesystem_setIdentity(const char* name)
{
#ifdef USE_PHYSFS
    if (name == NULL || name[0] == '\0') {
        clove_error("Error in filesystem set identity: the identity must be a folder name\n");
        return false;
    }

#ifdef CLOVE_IOS
    /* The desktop branch below writes to <user dir>/<name>, the user's home
     * directory -- on iOS that is the root of the app's container, which is
     * not a place an app is meant to write. So here the identity names the
     * save directory instead: SDL_GetPrefPath(organization, name), the
     * directory love.filesystem.getSaveDirectory() then reports. */
    return filesystem_setSaveIdentity(NULL, name) && filesystem_useSaveDirectory();
#endif

    // PhysFS rejects "." and anything with a separator in it as an unsafe
    // filename, and the message it gives back ("filename is illegal or
    // insecure") does not say which of the two calls below produced it.
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0
            || strchr(name, '/') != NULL || strchr(name, '\\') != NULL) {
        clove_error("Error in filesystem set identity: '%s' is not a plain folder name\n", name);
        return false;
    }

    const char* save_dir = filesystem_getUsrDir();

    if (! PHYSFS_setWriteDir(save_dir)) {
        clove_error("Error in fileystem set identity %s", PHYSFS_getLastError());
        return false;
    }

    if (! filesystem_mkDir(name)) {
        PHYSFS_setWriteDir(NULL);
        clove_error("Error in fileystem set identity, cannot mkdir, %s",PHYSFS_getLastError());
        return false;
    }

    // setWriteDir and mount both take a real path on disk, not a name
    // relative to the write directory -- which is what they used to be given,
    // so this function could never get past its third step and every game
    // with an identity failed to boot.
    size_t len = strlen(save_dir) + strlen(name) + 2;
    char* full = malloc(len);
    if (!full) {
        PHYSFS_setWriteDir(NULL);
        clove_error("Error in filesystem set identity: out of memory\n");
        return false;
    }
    snprintf(full, len, "%s%s%s", save_dir,
             (save_dir[0] != '\0' && save_dir[strlen(save_dir) - 1] == '/') ? "" : "/", name);

    if (! PHYSFS_setWriteDir(full)) {
        clove_error("Error in fileystem set identity, cannot set write dir, %s",PHYSFS_getLastError());
        free(full);
        return false;
    }

    if (! PHYSFS_mount(full, NULL, 0)) {
        PHYSFS_setWriteDir(NULL);
        clove_error("Error in fileystem set identity,cannot mount, %s", PHYSFS_getLastError());
        free(full);
        return false;
    }

    free(full);
    moduleData.hasIdentitySet = true;
    return true;
#else
    clove_error("identity feature is supported by enabling physfs.");
    return false;
#endif
}

bool filesystem_mount(const char* path, const char* mountPoint, int appendToPath)
{

#ifdef USE_PHYSFS
    return PHYSFS_mount(path, mountPoint, appendToPath) != 0;
#else
    clove_error("mouting feature is supported by enabling physfs.");
    return false;
#endif
}

bool filesystem_unmount(const char* path)
{
#ifdef USE_PHYSFS
    const char* getMountPoint = PHYSFS_getMountPoint(path);
    if (!getMountPoint) {
        clove_error("no mouting point for: %s\n", path);
        return false;
    }
    return PHYSFS_removeFromSearchPath(path) != 0;
#else
    clove_error("unmouting feature is supported by enabling physfs.");
    return false;
#endif
}

char** filesystem_enumerate(const char* path)
{
#ifdef USE_PHYSFS
    if (!moduleData.hasIdentitySet)
        return NULL;
    return PHYSFS_enumerateFiles(path);
#else
    clove_error("enumerate feature is supported by enabling physfs.");
    return NULL;
#endif
}

void filesystem_freeEnumerate(char** list)
{
    if (!list) { return; }
#ifdef USE_PHYSFS
    PHYSFS_freeList(list);
#endif
}

/* --- real directory listing ------------------------------------------------
 *
 * PhysFS only enumerates what has been mounted, so a file picker that is meant
 * to browse the machine cannot use filesystem_enumerate(). This walks the
 * actual filesystem with readdir()/FindFirstFile().
 */

static int dir_entry_cmp(const void *a, const void *b) {
    const struct DirEntry *x = a;
    const struct DirEntry *y = b;
    /* directories first, so a picker's list reads the way a file manager does */
    if (x->is_dir != y->is_dir) { return x->is_dir ? -1 : 1; }
    {
        const char *p = x->name;
        const char *q = y->name;
        while (*p && *q) {
            int cp = tolower((unsigned char) *p);
            int cq = tolower((unsigned char) *q);
            if (cp != cq) { return cp < cq ? -1 : 1; }
            p++;
            q++;
        }
        if (*p == *q) { return 0; }
        return *p ? 1 : -1;
    }
}

static bool dir_entry_push(struct DirEntry **list, int *count, int *cap,
                           const char *name, bool is_dir) {
    if (*count == *cap) {
        int grown = *cap ? *cap * 2 : 32;
        struct DirEntry *bigger = realloc(*list, (size_t) grown * sizeof(struct DirEntry));
        if (!bigger) { return false; }
        *list = bigger;
        *cap = grown;
    }

    size_t len = strlen(name);
    char *copy = malloc(len + 1);
    if (!copy) { return false; }
    memcpy(copy, name, len + 1);

    (*list)[*count].name = copy;
    (*list)[*count].is_dir = is_dir;
    (*count)++;
    return true;
}

void filesystem_freeDirectoryList(struct DirEntry* entries, int count) {
    if (!entries) { return; }
    for (int i = 0; i < count; i++) { free(entries[i].name); }
    free(entries);
}

struct DirEntry* filesystem_listDirectory(const char* path, int* count) {
    if (count) { *count = 0; }
    if (!path || !count) { return NULL; }

    struct DirEntry *list = NULL;
    int n = 0;
    int cap = 0;
    bool ok = true;

#ifdef CLOVE_WINDOWS
    size_t len = strlen(path);
    char *pattern = malloc(len + 3);
    if (!pattern) { return NULL; }
    memcpy(pattern, path, len);
    /* "C:\\dir" -> "C:\\dir\\*", "C:\\" -> "C:\\*" */
    if (len > 0 && path[len - 1] != '\\' && path[len - 1] != '/') {
        pattern[len++] = '\\';
    }
    pattern[len++] = '*';
    pattern[len] = '\0';

    WIN32_FIND_DATAA found;
    HANDLE handle = FindFirstFileA(pattern, &found);
    free(pattern);
    if (handle == INVALID_HANDLE_VALUE) { return NULL; }

    do {
        if (strcmp(found.cFileName, ".") == 0 || strcmp(found.cFileName, "..") == 0) {
            continue;
        }
        bool is_dir = (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (!dir_entry_push(&list, &n, &cap, found.cFileName, is_dir)) {
            ok = false;
            break;
        }
    } while (FindNextFileA(handle, &found));
    FindClose(handle);
#else
    DIR *dir = opendir(path);
    if (!dir) { return NULL; }

    size_t base_len = strlen(path);
    bool needs_slash = base_len > 0 && path[base_len - 1] != '/';

    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }

        /* d_type is not filled in on every filesystem, and it says "symlink"
         * rather than what the link points at -- stat() settles both. */
        bool is_dir = false;
        size_t name_len = strlen(entry->d_name);
        char *full = malloc(base_len + needs_slash + name_len + 1);
        if (!full) { ok = false; break; }
        memcpy(full, path, base_len);
        if (needs_slash) { full[base_len] = '/'; }
        memcpy(full + base_len + needs_slash, entry->d_name, name_len + 1);

        struct stat st;
        if (stat(full, &st) == 0) { is_dir = S_ISDIR(st.st_mode); }
        free(full);

        if (!dir_entry_push(&list, &n, &cap, entry->d_name, is_dir)) {
            ok = false;
            break;
        }
    }
    closedir(dir);
#endif

    if (!ok) {
        filesystem_freeDirectoryList(list, n);
        return NULL;
    }

    if (n > 1) { qsort(list, (size_t) n, sizeof(struct DirEntry), dir_entry_cmp); }
    *count = n;
    return list;
}

const char* filesystem_getHomeDirectory(void) {
#ifdef CLOVE_WINDOWS
    const char *home = getenv("USERPROFILE");
    if (home) { return home; }
    return getenv("HOMEPATH");
#else
    return getenv("HOME");
#endif
}

const char* filesystem_getUsrDir()
{
#ifdef USE_PHYSFS
    return PHYSFS_getUserDir();
#else
    clove_error("getUsrDir feature is supported by enabling physfs.");
    return NULL;
#endif
}

bool filesystem_remove(const char* name) {
#ifdef USE_PHYSFS
    // write(), read() and exists() all speak PhysFS, relative to the write
    // directory. remove() from <stdio.h> speaks the real filesystem, relative
    // to the process's working directory -- so this used to look somewhere
    // else entirely. And remove() returns 0 for success, which was being
    // handed back as the bool, so the answer was inverted on top of that.
    return PHYSFS_delete(name) != 0;
#else
    return remove(name) == 0;
#endif
}

bool filesystem_rename(const char *old_name, const char *new_name) {
#ifdef USE_PHYSFS
    // PhysFS has no rename, so this is a copy and a delete -- which is what
    // renaming inside the write directory amounts to. rename() from <stdio.h>
    // would have addressed a different filesystem, and returns 0 for success.
    char* data = NULL;
    int size = filesystem_read(old_name, &data);
    if (size < 0) {
        return false;
    }

    bool ok = filesystem_write(new_name, data) >= 0;
    free(data);

    if (!ok) {
        return false;
    }

    return PHYSFS_delete(old_name) != 0;
#else
    return rename(old_name, new_name) == 0;
#endif
}

