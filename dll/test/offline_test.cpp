// Offline checks, no game running:
//   1. loads xinput1_4.dll into this (non-Isaac) process: all exports exist, and XInput calls go
//      through to the system DLL;
//   2. if an isaac-ng.exe is given, maps it as an image and runs the DLL's build/RTTI/vtable check
//      on it. CI has no game exe, so it runs step 1 only.
//   offline_test.exe <xinput1_4.dll> [isaac-ng.exe]
#include <windows.h>
#include <xinput.h>
#include <stdio.h>

#include "../src/game.h"

void Log(const char*, ...) {}  // game.cpp logs; nothing to log to here

int wmain(int argc, wchar_t** argv)
{
    if (argc < 2) { printf("usage: offline_test <xinput1_4.dll> [isaac-ng.exe]\n"); return 2; }
    int failures = 0;

    HMODULE proxy = LoadLibraryW(argv[1]);
    if (!proxy) { printf("FAIL load %ls: %lu\n", argv[1], GetLastError()); return 1; }
    const char* names[] = { "XInputGetState", "XInputSetState", "XInputGetCapabilities", "XInputEnable",
                            "XInputGetBatteryInformation", "XInputGetKeystroke", "XInputGetAudioDeviceIds" };
    const WORD ordinals[] = { 100, 101, 102, 103, 104, 108 };
    for (const char* n : names)
        if (!GetProcAddress(proxy, n)) { printf("FAIL export %s missing\n", n); failures++; }
    for (WORD o : ordinals)
        if (!GetProcAddress(proxy, MAKEINTRESOURCEA(o))) { printf("FAIL export @%u missing\n", o); failures++; }
    if (failures) return 1;
    printf("PASS all %zu named and %zu ordinal exports\n", sizeof names / sizeof names[0], sizeof ordinals / sizeof ordinals[0]);

    auto getState = (DWORD(WINAPI*)(DWORD, XINPUT_STATE*))GetProcAddress(proxy, "XInputGetState");
    auto getCapsEx = (DWORD(WINAPI*)(DWORD, DWORD, DWORD, void*))GetProcAddress(proxy, MAKEINTRESOURCEA(108));
    auto enable = (void(WINAPI*)(BOOL))GetProcAddress(proxy, "XInputEnable");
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

    if (argc > 2)
    {
        HMODULE exe = LoadLibraryExW(argv[2], nullptr, DONT_RESOLVE_DLL_REFERENCES);
        if (!exe) { printf("FAIL map %ls: %lu\n", argv[2], GetLastError()); return 1; }
        char why[300];
        bool ok = CheckGameImage((uintptr_t)exe, false, why, sizeof why);
        printf("%s game check (image at %p): %s\n", ok ? "PASS" : "FAIL", (void*)exe, why);
        failures += !ok;
    }
    else
        printf("SKIP game check (no isaac-ng.exe given)\n");

    printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
