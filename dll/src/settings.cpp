#include "settings.h"

#include <windows.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool ReadKeyboard2Setting(uint16_t* vid, uint16_t* pid, char* why, size_t whyLen)
{
    wchar_t path[MAX_PATH];
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, path)))
    {
        _snprintf_s(why, whyLen, _TRUNCATE, "cannot find %%APPDATA%%");
        return false;
    }
    wcscat_s(path, L"\\key2x\\settings.json");

    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE)
    {
        _snprintf_s(why, whyLen, _TRUNCATE, "%ls not found: choose keyboard 2 in key2x first", path);
        return false;
    }
    char text[8192] = {};
    DWORD got = 0;
    ReadFile(f, text, sizeof text - 1, &got, nullptr);
    CloseHandle(f);

    // A full JSON parser is not worth it for one value: find "vidPid", then the next string.
    const char* p = strstr(text, "\"vidPid\"");
    if (p) p = strchr(p + 8, ':');
    if (p) p = strchr(p, '"');
    unsigned v = 0, d = 0;
    if (!p || sscanf_s(p + 1, "%4x:%4x", &v, &d) != 2)
    {
        _snprintf_s(why, whyLen, _TRUNCATE, "%ls has no device.vidPid: choose keyboard 2 in key2x first", path);
        return false;
    }
    *vid = (uint16_t)v;
    *pid = (uint16_t)d;
    return true;
}
