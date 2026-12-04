// Offline checks, no game running:
//   1. reads the DLL's version and game-builds resources the way the setup utility does: they
//      match common/version.h and dll/src/game_builds.h;
//   2. loads xinput1_4.dll into this (non-Isaac) process: all exports exist, and XInput calls go
//      through to the system DLL;
//   3. if an isaac-ng.exe is given, maps it as an image and runs the DLL's build/RTTI/vtable check
//      on it. CI has no game exe, so it skips this one.
//   offline_test.exe <xinput1_4.dll> [isaac-ng.exe]
//
//   offline_test.exe --builds <xinput1_4.dll>
// prints the game versions the DLL supports, one per line (CI puts them in the release).
#include <windows.h>
#include <xinput.h>
#include <stdio.h>

#include "../../common/dll_info.h"
#include "../../common/version.h"
#include "../src/game.h"
#include "../src/game_builds.h"

void Log(const char*, ...) {}  // game.cpp logs; nothing to log to here

int wmain(int argc, wchar_t** argv)
{
    if (argc == 3 && wcscmp(argv[1], L"--builds") == 0)
    {
        DllInfo info = ReadDllInfo(argv[2]);
        for (const SupportedBuild& b : info.builds)
        {
            char name[256];
            WideCharToMultiByte(CP_UTF8, 0, b.name.c_str(), -1, name, sizeof name, nullptr, nullptr);
            printf("%s\n", name);
        }
        return info.builds.empty() ? 1 : 0;
    }
    if (argc < 2) { printf("usage: offline_test <xinput1_4.dll> [isaac-ng.exe] | --builds <xinput1_4.dll>\n"); return 2; }
    int failures = 0;

    // What the setup utility reads from the DLL without loading it
    DllInfo info = ReadDllInfo(argv[1]);
    bool sameVersion = info.version == KEY2ISAAC_VERSION_W;
    bool sameBuilds = info.builds.size() == ARRAYSIZE(kGameBuilds);
    for (size_t i = 0; sameBuilds && i < info.builds.size(); i++)
    {
        wchar_t name[256];
        MultiByteToWideChar(CP_UTF8, 0, kGameBuilds[i].name, -1, name, ARRAYSIZE(name));
        sameBuilds = info.builds[i].name == name && info.builds[i].timeDateStamp == kGameBuilds[i].timeDateStamp &&
                     info.builds[i].sizeOfImage == kGameBuilds[i].sizeOfImage;
    }
    printf("%s version resource: %ls\n", sameVersion ? "PASS" : "FAIL", info.version.c_str());
    printf("%s game builds resource: %ls\n", sameBuilds ? "PASS" : "FAIL", SupportedBuildNames(info).c_str());
    failures += !sameVersion + !sameBuilds;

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
