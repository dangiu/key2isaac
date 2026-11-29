// key2isaac: extra USB keyboards as native keyboards in The Binding of Isaac: Repentance+.
//
// Loaded as xinput1_4.dll from the game folder (the game loads XInput by name while setting up
// input, and xinput1_4 is not a KnownDLL, so the copy next to isaac-ng.exe wins). Every XInput
// call is forwarded to the real system DLL. A worker thread adds each player keyboard to the
// game's input manager and reads it over WinUSB; no other program or driver is involved.

#include <windows.h>
#include <xinput.h>
#include <stdint.h>
#include <string.h>
#include <wchar.h>

#include <memory>
#include <string>
#include <vector>

#include "../../common/keymap.h"
#include "../../common/usb.h"
#include "../../common/version.h"
#include "game.h"
#include "key_state.h"
#include "log.h"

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

// ---- Player keyboards --------------------------------------------------------------------
//
// Every USB device on WinUSB with a boot keyboard interface is a player keyboard (the setup
// utility put it there). The scanner looks for them every couple of seconds; each one gets a
// slot, a reader thread while it is plugged in, and, the first time it opens, a game keyboard.
// A slot stays with its device for the whole session, so a keyboard that is unplugged and
// plugged back in gets its game keyboard (and its player) back.

struct PlayerKeyboard
{
    std::wstring instanceId;  // empty = free; assigned by the scanner thread only
    volatile LONG reading;    // a reader thread owns the device
    bool inGame;              // its game keyboard exists (touched by its reader thread only)
    KeyState keys;
    char lastWhy[300];
    int keysLogged;
};
static PlayerKeyboard g_players[KEY2ISAAC_MAX_KEYBOARDS];

struct ReaderArgs { PlayerKeyboard* player; int number; UsbDeviceInfo device; };

static DWORD WINAPI ReadPlayerKeyboard(void* param)
{
    std::unique_ptr<ReaderArgs> args((ReaderArgs*)param);
    PlayerKeyboard& p = *args->player;
    const int number = args->number;

    UsbKeyboard kb;
    char why[300];
    if (!kb.Open(args->device, why, sizeof why))
    {
        if (strcmp(why, p.lastWhy) != 0)  // the scanner retries; say it once
        {
            Log("usb: keyboard %d cannot be opened: %s; retrying", number, why);
            strcpy_s(p.lastWhy, why);
        }
        InterlockedExchange(&p.reading, 0);
        return 0;
    }
    p.lastWhy[0] = 0;
    Log("usb: keyboard %d open (interface %u, endpoint 0x%02X)", number, kb.Interface(), kb.Endpoint());

    if (!p.inGame && !(p.inGame = AddGameKeyboard(&p.keys, number)))
        Log("game: could not add keyboard %d to the game", number);

    BootReportDiff diff;
    uint8_t report[8];
    DWORD error = 0;
    while (kb.Read(report, &error))
        diff.Apply(report, [&](uint8_t usage, bool down) {
            int key = HidUsageToGlfw(usage);
            p.keys.Set(key, down);
            if (p.keysLogged < 10)  // enough to confirm keys arrive, without flooding the log
            {
                p.keysLogged++;
                Log("usb: keyboard %d: usage 0x%02X -> GLFW key %d %s%s", number, usage, key, down ? "down" : "up",
                    p.keysLogged == 10 ? " (no more keys logged)" : "");
            }
        });
    Log("usb: keyboard %d stopped (error %lu); waiting for it to come back", number, error);
    kb.Close();
    p.keys.ReleaseAll();
    InterlockedExchange(&p.reading, 0);
    return 0;
}

__declspec(noreturn) static void ScanForPlayerKeyboards()
{
    std::vector<std::wstring> notKeyboards;  // on WinUSB for something else: never opened
    bool loggedFull = false;
    for (;;)
    {
        for (const UsbDeviceInfo& d : ListUsbDevices())
        {
            if (!d.OnWinUsb()) continue;
            bool skip = false;
            for (auto& id : notKeyboards) skip |= _wcsicmp(id.c_str(), d.instanceId.c_str()) == 0;
            if (skip) continue;

            int slot = -1, free = -1;
            for (int i = 0; i < KEY2ISAAC_MAX_KEYBOARDS; i++)
            {
                if (_wcsicmp(g_players[i].instanceId.c_str(), d.instanceId.c_str()) == 0) slot = i;
                else if (g_players[i].instanceId.empty() && free < 0) free = i;
            }
            if (slot < 0)
            {
                std::vector<uint8_t> cfg;
                if (!ReadConfigDescriptorFromHub(d.instanceId, &cfg)) continue;  // try again next scan
                if (!FindBootKeyboard(cfg.data(), cfg.size()).found)
                {
                    notKeyboards.push_back(d.instanceId);
                    Log("usb: ignoring %ls (%ls): on WinUSB, but not a keyboard", d.name.c_str(), d.instanceId.c_str());
                    continue;
                }
                if (free < 0)
                {
                    if (!loggedFull)
                        Log("usb: more than %d player keyboards are plugged in; ignoring %ls",
                            KEY2ISAAC_MAX_KEYBOARDS, d.name.c_str());
                    loggedFull = true;
                    continue;
                }
                slot = free;
                g_players[slot].instanceId = d.instanceId;
                Log("usb: keyboard %d is %ls %04X:%04X at %ls (%ls)", slot + 2, d.name.c_str(), d.vid, d.pid,
                    d.location.c_str(), d.instanceId.c_str());
            }
            if (InterlockedCompareExchange(&g_players[slot].reading, 1, 0) != 0) continue;
            auto args = new ReaderArgs{ &g_players[slot], slot + 2, d };
            HANDLE t = CreateThread(nullptr, 0, ReadPlayerKeyboard, args, 0, nullptr);
            if (t) CloseHandle(t);
            else { delete args; InterlockedExchange(&g_players[slot].reading, 0); }
        }
        Sleep(2000);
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
    if (!WaitForInputManager(120000)) return 0;
    ScanForPlayerKeyboards();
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
    wcscpy_s(slash ? slash + 1 : log, MAX_PATH - (slash ? slash + 1 - log : 0), L"key2isaac.log");
    LogOpen(log);

    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    Log("key2isaac " KEY2ISAAC_VERSION " loaded into %ls", exe);
    if (!IsIsaac()) return TRUE;  // only forward XInput

    // The game keeps pointers into this DLL (our keyboards' vtable); never unload it.
    HMODULE pinned;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                       (LPCWSTR)&DllMain, &pinned);
    // Started now, runs once the loader lock is released and the game has finished input setup.
    HANDLE t = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
    if (t) CloseHandle(t);
    return TRUE;
}
