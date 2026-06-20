#include <windows.h>
#include <stdlib.h>
#include <shlwapi.h>
#include <stdio.h>
#include "loader.hpp"
#include "log.h"

#pragma comment(lib, "shlwapi.lib")

bool getDllPath(char *path, int size)
{
    HMODULE     hm;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)&getDllPath, &hm)) {
        return false;
    }
    if (!GetModuleFileNameA(hm, path, size)) {
        return false;
    }

    return true;
}

bool getAppDirectory(char *path, int size)
{
    char *      div;
    bool        ok;

    ok = getDllPath(path, size);
    if (!ok) {
        return false;
    }

    div = strrchr(path, '\\');
    if (div != NULL) {
        *div = '\0';
    }
    return true;
}

void getAbsoluteName(const char * name, char *output, int size)
{
    char path[MAX_PATH];
    bool ok;

    if (!PathIsRelativeA(name)) {
        goto use_orig;
    }

    ok = getAppDirectory(path, sizeof(path));
    if (!ok) {
        goto use_orig;
    }

    snprintf(output, size, "%s\\%s", path, name);
    return;

use_orig:
    snprintf(output, size, "%s", name);

}

HMODULE tryLoadDll(const char *name)
{
    char                path[512];
    char                dllPath[512];
    HMODULE             hmodule;

    hmodule = LoadLibraryA(name);
    if (hmodule) {
        return hmodule;
    }

    if (!getAppDirectory(path, sizeof(path))) {
        return nullptr;
    }
    log_verbose("App path %s\n", path);
    snprintf(dllPath, sizeof(dllPath), "%s\\%s", path, name);

    hmodule = LoadLibraryA(dllPath);
    return hmodule;
}
