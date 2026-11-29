// key2x for The Binding of Isaac: Repentance+ — keyboard 2 as a native second keyboard.
//
// Loaded as xinput1_4.dll from the game folder (the game loads XInput by name while setting up
// input, and xinput1_4 is not a KnownDLL, so the copy next to isaac-ng.exe wins). Every XInput
// call is forwarded to the real system DLL. A worker thread adds keyboard 2 to the game's input
// manager and reads it over WinUSB; no other program or driver (no ViGEmBus) is involved.

#include <windows.h>
#include <xinput.h>
#include <stdint.h>
#include <string.h>
#include <wchar.h>

#include "game.h"
#include "key_state.h"
#include "keymap.h"
#include "log.h"
#include "settings.h"
#include "usb_keyboard.h"

#define KEY2X_ISAAC_VERSION "0.1.0-proto"

// ---- XInput forwarding -----------------------------------------------------------------

static HMODULE RealXInput()
{
    static HMODULE real = [] {
        wchar_t path[MAX_PATH];
        GetSystemDirectoryW(path, MAX_PATH);  // System32; WOW64 redirects a 32-bit process to SysWOW64
        wcscat_s(path, L"\\xinput1_4.dll");
        HMODULE h = LoadLibraryW(path);
        if (!h) Log("xinput: cannot load %ls (%lu)", path, GetLastError());
        return h;
    }();
    return real;
}

template <WORD Ordinal> static FARPROC Real()
{
    static FARPROC f = RealXInput() ? GetProcAddress(RealXInput(), MAKEINTRESOURCEA(Ordinal)) : nullptr;
    return f;
}

#define FORWARD(ordinal, name, params, args)                                        \
    extern "C" DWORD WINAPI name params                                             \
    {                                                                               \
        auto f = (DWORD(WINAPI*) params)Real<ordinal>();                            \
        return f ? f args : ERROR_DEVICE_NOT_CONNECTED;                             \
    }

FORWARD(2, Fwd_XInputGetState, (DWORD i, XINPUT_STATE* s), (i, s))
FORWARD(3, Fwd_XInputSetState, (DWORD i, XINPUT_VIBRATION* v), (i, v))
FORWARD(4, Fwd_XInputGetCapabilities, (DWORD i, DWORD fl, XINPUT_CAPABILITIES* c), (i, fl, c))
FORWARD(7, Fwd_XInputGetBatteryInformation, (DWORD i, BYTE t, XINPUT_BATTERY_INFORMATION* b), (i, t, b))
FORWARD(8, Fwd_XInputGetKeystroke, (DWORD i, DWORD r, PXINPUT_KEYSTROKE k), (i, r, k))
FORWARD(10, Fwd_XInputGetAudioDeviceIds, (DWORD i, LPWSTR a, UINT* ac, LPWSTR b, UINT* bc), (i, a, ac, b, bc))
// Undocumented, by ordinal only.
FORWARD(100, Fwd_XInputGetStateEx, (DWORD i, XINPUT_STATE* s), (i, s))
FORWARD(101, Fwd_XInputWaitForGuideButton, (DWORD i, DWORD fl, void* p), (i, fl, p))
FORWARD(102, Fwd_XInputCancelGuideButtonWait, (DWORD i), (i))
FORWARD(103, Fwd_XInputPowerOffController, (DWORD i), (i))
FORWARD(104, Fwd_XInputGetBaseBusInformation, (DWORD i, void* p), (i, p))
FORWARD(108, Fwd_XInputGetCapabilitiesEx, (DWORD a, DWORD i, DWORD fl, void* c), (a, i, fl, c))

extern "C" void WINAPI Fwd_XInputEnable(BOOL enable)
{
    auto f = (void(WINAPI*)(BOOL))Real<5>();
    if (f) f(enable);
}

// ---- Keyboard 2 --------------------------------------------------------------------------

__declspec(noreturn) static void ReadKeyboard2(uint16_t vid, uint16_t pid)
{
    UsbKeyboard kb;
    BootReportDiff diff;
    char why[300], lastWhy[300] = "";
    int keysLogged = 0;
    for (;;)
    {
        if (!kb.Open(vid, pid, why, sizeof why))
        {
            if (strcmp(why, lastWhy) != 0)
            {
                Log("usb: keyboard 2 not ready: %s (retrying every second)", why);
                strcpy_s(lastWhy, why);
            }
            Sleep(1000);
            continue;
        }
        lastWhy[0] = 0;
        Log("usb: keyboard 2 open: %ls, interface %u, endpoint 0x%02X", kb.Path(), kb.Interface(), kb.Endpoint());
        diff.Reset();

        uint8_t report[8];
        DWORD error = 0;
        while (kb.Read(report, &error))
            diff.Apply(report, [&](uint8_t usage, bool down) {
                int key = HidUsageToGlfw(usage);
                KeyStateSet(key, down);
                if (keysLogged < 20)  // enough to confirm keys arrive, without flooding the log
                {
                    keysLogged++;
                    Log("usb: usage 0x%02X -> GLFW key %d %s%s", usage, key, down ? "down" : "up",
                        keysLogged == 20 ? " (no more keys logged)" : "");
                }
            });
        Log("usb: reading keyboard 2 failed (error %lu); waiting for it to come back", error);
        kb.Close();
        KeyStateReleaseAll();
        Sleep(500);
    }
}

static DWORD WINAPI Worker(void*)
{
    char why[300];
    if (!GameIsSupported(why, sizeof why))
    {
        Log("game: not touching the game: %s. XInput still works.", why);
        return 0;
    }
    Log("game: %s", why);

    uint16_t vid, pid;
    if (!ReadKeyboard2Setting(&vid, &pid, why, sizeof why))
    {
        Log("settings: %s", why);
        return 0;
    }
    Log("settings: keyboard 2 is USB %04X:%04X", vid, pid);

    if (!WaitForInputManager(120000)) return 0;
    if (!AddKeyboard2()) return 0;
    ReadKeyboard2(vid, pid);
}

static bool IsIsaac()
{
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const wchar_t* name = wcsrchr(exe, L'\\');
    return _wcsicmp(name ? name + 1 : exe, L"isaac-ng.exe") == 0;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, void*)
{
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(self);

    wchar_t log[MAX_PATH];
    GetModuleFileNameW(self, log, MAX_PATH);
    wchar_t* slash = wcsrchr(log, L'\\');
    wcscpy_s(slash ? slash + 1 : log, MAX_PATH - (slash ? slash + 1 - log : 0), L"key2x-isaac.log");
    LogOpen(log);

    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    Log("key2x-isaac " KEY2X_ISAAC_VERSION " loaded into %ls", exe);
    if (!IsIsaac()) return TRUE;  // only forward XInput

    // The game keeps pointers into this DLL (keyboard 2's vtable); never unload it.
    HMODULE pinned;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                       (LPCWSTR)&DllMain, &pinned);
    KeyStateInit();
    // Started now, runs once the loader lock is released and the game has finished input setup.
    HANDLE t = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
    return TRUE;
}
