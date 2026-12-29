// SPDX-License-Identifier: MIT
// MTP object handles for files and folders on the SD card (adapted from
// ounce-mtp by asuasu, MIT). Portable: newlib dirent on Switch, Win32 find
// API on the desktop harness (MinGW's UCRT has no dirent.h).
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dirent.h>
#endif
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "mtp_objects.h"
#include "mtp_log.h"

static Obj* g_objs;          // handle h lives at g_objs[h - 1]
static uint32_t g_count, g_cap;
static uint32_t* g_table;    // open addressing: handle or 0
static uint32_t g_tableSize; // power of two
static uint32_t g_tableUsed;
static char g_root[512];

static uint32_t hashKey(uint32_t parent, const char* name) {
    uint32_t h = 2166136261u ^ parent;
    for (const unsigned char* p = (const unsigned char*)name; *p; p++) h = (h ^ *p) * 16777619u;
    return h;
}

static void tableInsert(uint32_t handle);

static void tableGrow(void) {
    uint32_t oldSize = g_tableSize;
    uint32_t* old = g_table;
    g_tableSize = oldSize ? oldSize * 2 : 4096;
    g_table = calloc(g_tableSize, sizeof(uint32_t));
    g_tableUsed = 0;
    for (uint32_t i = 0; i < oldSize; i++)
        if (old[i] && g_objs[old[i] - 1].valid) tableInsert(old[i]);
    free(old);
}

static void tableInsert(uint32_t handle) {
    if ((g_tableUsed + 1) * 2 > g_tableSize) tableGrow();
    const Obj* o = &g_objs[handle - 1];
    uint32_t i = hashKey(o->parent, o->name) & (g_tableSize - 1);
    while (g_table[i]) i = (i + 1) & (g_tableSize - 1);
    g_table[i] = handle;
    g_tableUsed++;
}

static uint32_t tableFind(uint32_t parent, const char* name) {
    if (!g_tableSize) return 0;
    uint32_t i = hashKey(parent, name) & (g_tableSize - 1);
    while (g_table[i]) {
        const Obj* o = &g_objs[g_table[i] - 1];
        if (o->valid && o->parent == parent && strcmp(o->name, name) == 0) return g_table[i];
        i = (i + 1) & (g_tableSize - 1);
    }
    return 0;
}

void objInit(const char* rootPath) {
    snprintf(g_root, sizeof(g_root), "%s", rootPath);
    // Drop trailing slashes so objPath does not build "sdmc://a" (keep bare "/").
    size_t n = strlen(g_root);
    while (n > 1 && (g_root[n - 1] == '/' || g_root[n - 1] == '\\')) g_root[--n] = 0;
}

void objReset(void) {
    for (uint32_t i = 0; i < g_count; i++) free(g_objs[i].name);
    free(g_objs);
    free(g_table);
    g_objs = NULL;
    g_table = NULL;
    g_count = g_cap = g_tableSize = g_tableUsed = 0;
}

const Obj* objGet(uint32_t handle) {
    if (handle == 0 || handle > g_count) return NULL;
    const Obj* o = &g_objs[handle - 1];
    return o->valid ? o : NULL;
}

bool objPath(uint32_t handle, char* out, int outSize) {
    // Collect the chain of names from the object up to the root.
    const char* parts[64];
    int n = 0;
    for (uint32_t h = handle; h != OBJ_ROOT; ) {
        const Obj* o = objGet(h);
        if (!o || n == 64) return false;
        parts[n++] = o->name;
        h = o->parent;
    }
    int len = snprintf(out, outSize, "%s", g_root);
    if (len < 0 || len >= outSize) { out[0] = 0; return false; }
    if (n == 0) len += snprintf(out + len, outSize - len, "/");
    for (int i = n - 1; i >= 0 && len < outSize; i--)
        len += snprintf(out + len, outSize - len, "/%s", parts[i]);
    if (len >= outSize) { out[0] = 0; return false; }
    return true;
}

uint32_t objIntern(uint32_t parent, const char* name, bool isDir) {
    uint32_t h = tableFind(parent, name);
    if (h) { g_objs[h - 1].isDir = isDir; return h; }
    if (g_count == g_cap) {
        uint32_t cap = g_cap ? g_cap * 2 : 1024;
        Obj* n = realloc(g_objs, cap * sizeof(Obj));
        if (!n) return 0;
        g_objs = n;
        g_cap = cap;
    }
    Obj* o = &g_objs[g_count++];
    o->parent = parent;
    o->name = strdup(name);
    o->isDir = isDir;
    o->valid = true;
    tableInsert(g_count);
    return g_count;
}

bool objIsHidden(uint32_t parent, const char* name) {
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) return true;
    // System data (saves, installed content): never exposed for deletion.
    return parent == OBJ_ROOT && strcasecmp(name, "Nintendo") == 0;
}

typedef struct { uint32_t* v; int n, cap; } Vec;

static void vecPush(Vec* v, uint32_t x) {
    if (v->n == v->cap) {
        uint32_t cap = v->cap ? (uint32_t)v->cap * 2 : 256;
        uint32_t* nv = realloc(v->v, cap * sizeof(uint32_t));
        if (!nv) return;
        v->v = nv;
        v->cap = (int)cap;
    }
    v->v[v->n++] = x;
}

static bool listOne(uint32_t parent, Vec* out, Vec* dirs) {
    char path[OBJ_PATH_MAX];
    if (!objPath(parent, path, sizeof(path))) return false;
#ifdef _WIN32
    // MinGW's UCRT runtime has no dirent.h; use the Win32 find API instead.
    char pattern[OBJ_PATH_MAX + 4];
    snprintf(pattern, sizeof(pattern), "%s%s*", path, "/");
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        if (GetLastError() != ERROR_FILE_NOT_FOUND) logFsDiag("readdir", path, NULL);
        return false;
    }
    do {
        if (objIsHidden(parent, fd.cFileName)) continue;
        bool isDir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        uint32_t ch = objIntern(parent, fd.cFileName, isDir);
        if (!ch) continue;
        vecPush(out, ch);
        if (isDir && dirs) vecPush(dirs, ch);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return true;
#else
    DIR* d = opendir(path);
    if (!d) { logFsDiag("readdir", path, NULL); return false; }
    struct dirent* e;
    errno = 0;
    while ((e = readdir(d))) {
        if (objIsHidden(parent, e->d_name)) continue;
        bool isDir = e->d_type == DT_DIR;
        if (e->d_type == DT_UNKNOWN) {
            char child[OBJ_PATH_MAX];
            struct stat st;
            isDir = objJoin(child, sizeof(child), path, e->d_name) &&
                    stat(child, &st) == 0 && S_ISDIR(st.st_mode);
        }
        uint32_t ch = objIntern(parent, e->d_name, isDir);
        if (!ch) continue;
        vecPush(out, ch);
        if (isDir && dirs) vecPush(dirs, ch);
    }
    if (errno && errno != ENOENT) logFsDiag("readdir", path, NULL);
    closedir(d);
    return true;
#endif
}

int objList(uint32_t parent, bool recursive, uint32_t** out) {
    if (parent != OBJ_ROOT) {
        const Obj* o = objGet(parent);
        if (!o || !o->isDir) return -1;
    }
    Vec res = { 0 }, todo = { 0 };
    if (!listOne(parent, &res, recursive ? &todo : NULL)) { free(res.v); return -1; }
    for (int i = 0; recursive && i < todo.n; i++) listOne(todo.v[i], &res, &todo);
    free(todo.v);
    *out = res.v;
    return res.n;
}

void objRename(uint32_t handle, const char* newName) {
    if (!objGet(handle)) return;
    Obj* o = &g_objs[handle - 1];
    char* copy = strdup(newName);
    if (!copy) return;
    free(o->name);
    o->name = copy;
    tableInsert(handle); // the old slot no longer matches and is skipped
}

void objMove(uint32_t handle, uint32_t newParent) {
    if (!objGet(handle)) return;
    g_objs[handle - 1].parent = newParent;
    tableInsert(handle);
}

static bool isUnder(uint32_t h, uint32_t ancestor) {
    for (int depth = 0; h != OBJ_ROOT && depth < 64; depth++) {
        if (h == ancestor) return true;
        if (h == 0 || h > g_count) return false;
        h = g_objs[h - 1].parent;
    }
    return false;
}

void objForget(uint32_t handle) {
    if (!objGet(handle)) return;
    bool dir = g_objs[handle - 1].isDir;
    if (dir) {
        for (uint32_t h = 1; h <= g_count; h++)
            if (h != handle && g_objs[h - 1].valid && isUnder(h, handle)) g_objs[h - 1].valid = false;
    }
    g_objs[handle - 1].valid = false;
}

bool objJoin(char* out, int outSize, const char* dir, const char* name) {
    size_t dl = strlen(dir);
    const char* sep = dl && (dir[dl - 1] == '/' || dir[dl - 1] == '\\') ? "" : "/";
    int n = snprintf(out, outSize, "%s%s%s", dir, sep, name);
    if (n < 0 || n >= outSize) { out[0] = 0; return false; }
    return true;
}
