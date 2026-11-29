// Offline checks, no game running:
//   1. maps a copy of isaac-ng.exe as an image and runs the DLL's build/RTTI/vtable check on it;
//   2. loads bin\xinput1_4.dll into this (non-Isaac) process and calls XInput through it.
//   offline_test.exe <isaac-ng.exe> <xinput1_4.dll>
#include <windows.h>
#include <xinput.h>
#include <stdio.h>

#include "../src/game.h"

void Log(const char*, ...) {}  // game.cpp logs; nothing to log to here

int wmain(int argc, wchar_t** argv)
{
    if (argc < 3) { printf("usage: offline_test <isaac-ng.exe> <xinput1_4.dll>\n"); return 2; }
    int failures = 0;

    HMODULE exe = LoadLibraryExW(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!exe) { printf("FAIL map %ls: %lu\n", argv[1], GetLastError()); return 1; }
    char why[300];
    bool ok = CheckGameImage((uintptr_t)exe, false, why, sizeof why);
    printf("%s game check (image at %p): %s\n", ok ? "PASS" : "FAIL", (void*)exe, why);
    failures += !ok;

    HMODULE proxy = LoadLibraryW(argv[2]);
    if (!proxy) { printf("FAIL load %ls: %lu\n", argv[2], GetLastError()); return 1; }
    auto getState = (DWORD(WINAPI*)(DWORD, XINPUT_STATE*))GetProcAddress(proxy, "XInputGetState");
    auto getCapsEx = (DWORD(WINAPI*)(DWORD, DWORD, DWORD, void*))GetProcAddress(proxy, MAKEINTRESOURCEA(108));
    auto enable = (void(WINAPI*)(BOOL))GetProcAddress(proxy, "XInputEnable");
    if (!getState || !getCapsEx || !enable) { printf("FAIL exports missing\n"); return 1; }
    for (DWORD i = 0; i < 4; i++)
    {
        XINPUT_STATE s = {};
        DWORD r = getState(i, &s);
        unsigned char caps[64] = {};
        DWORD rc = getCapsEx(1, i, 0, caps);
        bool sane = (r == ERROR_SUCCESS || r == ERROR_DEVICE_NOT_CONNECTED) &&
                    (rc == ERROR_SUCCESS || rc == ERROR_DEVICE_NOT_CONNECTED);
        printf("%s pad %lu: XInputGetState=%lu XInputGetCapabilitiesEx=%lu\n", sane ? "PASS" : "FAIL", i, r, rc);
        failures += !sane;
    }
    enable(TRUE);
    printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
