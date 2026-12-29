// SPDX-License-Identifier: MIT
// MTP object handles for files and folders (adapted from ounce-mtp by asuasu,
// MIT; the game-saves mode of the original is not included: the storage is the
// SD card). Handles are assigned lazily, the first time a folder is listed,
// and stay valid until the app exits or the MTP server is restarted.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define OBJ_ROOT      0u           // parent of top-level objects
#define OBJ_PATH_MAX  1024

typedef struct {
    uint32_t parent;   // handle of the parent folder, OBJ_ROOT at the top
    char*    name;
    bool     isDir;
    bool     valid;
} Obj;

void        objInit(const char* rootPath);   // "sdmc:" on Switch, a folder on the host
/// Forget every handle (the storage keeps its root path).
void        objReset(void);
const Obj*  objGet(uint32_t handle);          // NULL if unknown/deleted
/// Full path ("sdmc:/a/b"); OBJ_ROOT gives the root ("sdmc:/").
bool        objPath(uint32_t handle, char* out, int outSize);
/// Find or create the handle of `name` in `parent`.
uint32_t    objIntern(uint32_t parent, const char* name, bool isDir);
/// List a folder (OBJ_ROOT for the top level) and return its children's handles.
/// Returns the number of handles, or -1. *out is malloc'd; free it.
int         objList(uint32_t parent, bool recursive, uint32_t** out);
void        objRename(uint32_t handle, const char* newName);
void        objMove(uint32_t handle, uint32_t newParent);
/// Mark `handle` and everything under it as deleted.
void        objForget(uint32_t handle);
bool        objIsHidden(uint32_t parent, const char* name);
/// out = dir + "/" + name. False (and no path) if it does not fit.
bool        objJoin(char* out, int outSize, const char* dir, const char* name);
