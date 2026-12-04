// key2isaac setup: installs the game DLL into Isaac's folder and chooses the player keyboards (takes
// them away from Windows by putting Windows' own WinUSB driver on them, or gives them back).
// Runs elevated (see setup.manifest): changing a device's driver needs admin rights.
//
// The window is a checklist of the two things playing needs, each green when done, red when not:
//   1. key2isaac installed in the game
//   2. at least one player keyboard (on WinUSB)
// Adding a keyboard opens an always-on-top popup that listens to key presses, with its own
// checklist (a key on the new player keyboard, then one on the main keyboard) and a Cancel button
// that only the mouse can press, since every key press counts as a step.

#include <windows.h>
#include <commctrl.h>
#include <shobjidl.h>
#include <stdio.h>
#include <string>
#include <vector>

#include "../../common/usb.h"
#include "../../common/version.h"
#include "devices.h"
#include "driver.h"
#include "game_folder.h"
#include "resource.h"

namespace {

constexpr UINT WM_APP_JOB_DONE = WM_APP + 1;
constexpr UINT_PTR kRefreshTimer = 1;
enum Id { IdList = 100, IdAdd, IdGiveBack, IdChangeFolder, IdInstall, IdRemove, IdStep1, IdStep2, IdPopupCancel };
enum class Mode { Idle, WaitTarget, WaitOther, Working };

struct App
{
    HWND hwnd = nullptr;
    HWND step1, folderText, changeFolder, gameStatus, install, remove;
    HWND step2, intro, list, add, giveBack, prompt, footer;
    HFONT font = nullptr, bold = nullptr, icons = nullptr, big = nullptr;
    bool promptBig = false;  // the prompt is the big green "done" line
    UINT dpi = 96;

    // The "add a keyboard" popup, while it is open
    HWND popup = nullptr, popStep1, popStep2, popMessage, popCancel;
    HANDLE pressedDevice = nullptr;  // a key went down on it; the step counts when it comes back up

    Mode mode = Mode::Idle;
    std::wstring targetId, targetName;  // the keyboard being added
    std::vector<UsbDeviceInfo> keyboards;
    std::wstring folder;
    DllInfo packaged;  // the xinput1_4.dll next to this exe
    GameStatus game;
} g;

int S(int px) { return MulDiv(px, (int)g.dpi, 96); }

void SetText(HWND h, const std::wstring& text) { SetWindowTextW(h, text.c_str()); }

// Message boxes belong to the popup while it is open, so they show above it.
int Ask(const std::wstring& text, UINT flags = MB_YESNO | MB_ICONQUESTION)
{
    return MessageBoxW(g.popup ? g.popup : g.hwnd, text.c_str(), L"key2isaac", flags);
}

// "Port_#0008.Hub_#0001" -> "port 8, hub 1"
std::wstring ReadableLocation(const std::wstring& location)
{
    int port = 0, hub = 0;
    if (swscanf_s(location.c_str(), L"Port_#%d.Hub_#%d", &port, &hub) == 2)
        return L"port " + std::to_wstring(port) + L", hub " + std::to_wstring(hub);
    return location;
}

// A USB device without a serial number gets an instance ID made up from its port
// (USB\VID_046D&PID_C52B\6&60f291f&0&8); one with a serial number is named by it.
bool InstanceFollowsPort(const std::wstring& instanceId)
{
    size_t slash = instanceId.rfind(L'\\');
    return slash != std::wstring::npos && instanceId.find(L'&', slash) != std::wstring::npos;
}

// ---- Checklist rows: owner-drawn statics, green with a check mark when done, red with a cross not --

HWND Control(HWND parent, const wchar_t* cls, const wchar_t* text, DWORD style, int id = 0)
{
    return CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, parent,
                           (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
}

HWND StepRow(HWND parent, int id) { return Control(parent, L"STATIC", L"", SS_OWNERDRAW, id); }

void SetStep(HWND row, bool done, const std::wstring& text)
{
    SetWindowLongPtrW(row, GWLP_USERDATA, done ? 1 : 0);
    SetText(row, text);
    InvalidateRect(row, nullptr, TRUE);
}

void FillColor(HDC dc, const RECT& r, COLORREF color)
{
    HBRUSH brush = CreateSolidBrush(color);
    FillRect(dc, &r, brush);
    DeleteObject(brush);
}

void DrawStep(const DRAWITEMSTRUCT* d)
{
    bool done = GetWindowLongPtrW(d->hwndItem, GWLP_USERDATA) != 0;
    const COLORREF fill = done ? RGB(223, 246, 221) : RGB(253, 231, 233);
    const COLORREF ink = done ? RGB(16, 124, 16) : RGB(196, 43, 28);
    HDC dc = d->hDC;
    RECT r = d->rcItem;
    FillColor(dc, r, fill);
    RECT bar = r;
    bar.right = bar.left + S(4);
    FillColor(dc, bar, ink);

    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ old = SelectObject(dc, g.icons);
    SetTextColor(dc, ink);
    RECT icon = r;
    icon.left += S(14);
    icon.right = icon.left + S(20);
    DrawTextW(dc, done ? L"\xE73E" : L"\xE711", 1, &icon, DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);  // CheckMark, Cancel

    wchar_t text[512];
    GetWindowTextW(d->hwndItem, text, ARRAYSIZE(text));
    SelectObject(dc, g.bold);
    SetTextColor(dc, RGB(32, 32, 32));
    RECT t = r;
    t.left = icon.right + S(10);
    t.right -= S(8);
    DrawTextW(dc, text, -1, &t, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(dc, old);
}

// ---- Layout and state -------------------------------------------------------------------

void SetFonts(HWND parent)
{
    if (!parent) return;
    EnumChildWindows(parent, [](HWND child, LPARAM) -> BOOL {
        SendMessageW(child, WM_SETFONT, (WPARAM)g.font, TRUE);
        return TRUE;
    }, 0);
}

void CreateFonts()
{
    for (HFONT f : { g.font, g.bold, g.icons, g.big })
        if (f) DeleteObject(f);
    NONCLIENTMETRICSW m = { sizeof m };
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof m, &m, 0, g.dpi);
    g.font = CreateFontIndirectW(&m.lfMessageFont);
    LOGFONTW lf = m.lfMessageFont;
    lf.lfWeight = FW_BOLD;
    lf.lfHeight = lf.lfHeight * 3 / 2;
    g.big = CreateFontIndirectW(&lf);
    lf = m.lfMessageFont;
    lf.lfWeight = FW_SEMIBOLD;
    lf.lfHeight = lf.lfHeight * 6 / 5;
    g.bold = CreateFontIndirectW(&lf);
    lf.lfWeight = FW_NORMAL;
    lf.lfCharSet = DEFAULT_CHARSET;  // else the font mapper may prefer a text font over the symbol one
    lf.lfPitchAndFamily = DEFAULT_PITCH;
    wcscpy_s(lf.lfFaceName, L"Segoe MDL2 Assets");  // Windows 10 and 11
    g.icons = CreateFontIndirectW(&lf);
    SetFonts(g.hwnd);
    SetFonts(g.popup);
    if (g.promptBig) SendMessageW(g.prompt, WM_SETFONT, (WPARAM)g.big, TRUE);
}

// The line under the keyboard list: normal text, or big, bold and green once a keyboard is added.
const wchar_t kDonePlay[] = L"Done! You can close this program, start Isaac and play.";
const wchar_t kDoneInstallNext[] = L"Done! Now install key2isaac into the game (step 1).";

void SetPrompt(const std::wstring& text, bool big = false)
{
    g.promptBig = big;
    SendMessageW(g.prompt, WM_SETFONT, (WPARAM)(big ? g.big : g.font), FALSE);
    SetText(g.prompt, text);
    InvalidateRect(g.hwnd, nullptr, TRUE);  // the static is transparent: repaint what is behind it
}

constexpr int kClientWidth = 640, kClientHeight = 552;

void Layout()
{
    const int m = 16, w = kClientWidth - 2 * m;
    auto place = [](HWND h, int x, int y, int cx, int cy) { MoveWindow(h, S(x), S(y), S(cx), S(cy), TRUE); };
    place(g.step1, m, 12, w, 36);
    place(g.folderText, m + 4, 60, w - 114, 22);
    place(g.changeFolder, kClientWidth - m - 100, 56, 100, 30);
    place(g.gameStatus, m + 4, 92, w - 4, 40);
    place(g.install, m + 4, 136, 180, 30);
    place(g.remove, m + 194, 136, 180, 30);
    place(g.step2, m, 184, w, 36);
    place(g.intro, m + 4, 228, w - 4, 36);
    place(g.list, m + 4, 268, w - 4, 110);
    place(g.add, m + 4, 388, 180, 30);
    place(g.giveBack, m + 194, 388, 180, 30);
    place(g.prompt, m + 4, 428, w - 4, 48);
    place(g.footer, m, 484, w, 56);

    int cols[] = { 296, 170, 100 };
    for (int i = 0; i < 3; i++) ListView_SetColumnWidth(g.list, i, S(cols[i]));
}

// The version Install puts in the game: the packaged DLL's (this exe's own if the DLL is missing,
// which the status line reports).
std::wstring AvailableVersion() { return g.packaged.version.empty() ? KEY2ISAAC_VERSION_W : g.packaged.version; }

bool ModUpToDate() { return g.game.modInstalled && g.game.modVersion == AvailableVersion(); }

void UpdateSteps()
{
    SetStep(g.step1, ModUpToDate(), ModUpToDate() ? L"1.  key2isaac is installed in the game"
                                    : g.game.modInstalled ? L"1.  Update key2isaac in the game"
                                    : L"1.  Install key2isaac into the game");
    size_t n = g.keyboards.size();
    SetStep(g.step2, n > 0, n == 0 ? L"2.  Set up a keyboard for another player"
                          : n == 1 ? L"2.  A keyboard for another player is available"
                          : L"2.  Keyboards for " + std::to_wstring(n) + L" other players are available");
}

void UpdateButtons()
{
    bool idle = g.mode == Mode::Idle;
    EnableWindow(g.add, idle);
    EnableWindow(g.giveBack, idle && ListView_GetNextItem(g.list, -1, LVNI_SELECTED) >= 0);
    EnableWindow(g.changeFolder, idle);
    EnableWindow(g.install, idle && g.game.gameFound && !g.packaged.version.empty());
    EnableWindow(g.remove, idle && g.game.modInstalled);
    SetText(g.install, ModUpToDate() ? L"Reinstall" : g.game.modInstalled ? L"Update" : L"Install into the game");
    UpdateSteps();
}

void RefreshKeyboards()
{
    g.keyboards = ListPlayerKeyboards();
    ListView_DeleteAllItems(g.list);
    for (int i = 0; i < (int)g.keyboards.size(); i++)
    {
        const UsbDeviceInfo& k = g.keyboards[i];
        wchar_t vidpid[16];
        swprintf_s(vidpid, L"%04X:%04X", k.vid, k.pid);
        std::wstring location = ReadableLocation(k.location);
        LVITEMW item = { LVIF_TEXT };
        item.iItem = i;
        item.pszText = (wchar_t*)k.name.c_str();
        ListView_InsertItem(g.list, &item);
        ListView_SetItemText(g.list, i, 1, location.data());
        ListView_SetItemText(g.list, i, 2, vidpid);
    }
    UpdateButtons();
}

void RefreshGame()
{
    g.packaged = PackagedDll();
    g.game = GetGameStatus(g.folder, g.packaged);
    SetText(g.folderText, g.game.gameFound ? g.folder : L"Isaac not found. Choose the folder that has isaac-ng.exe in it.");
    std::wstring text;
    if (g.packaged.version.empty())
        text = kPackagedDllMissing;
    else if (g.game.gameFound)
        text = g.game.gameBuild.empty()
            ? L"This game version is not supported yet. key2isaac supports " + SupportedBuildNames(g.packaged) + L"."
            : L"Game version: " + g.game.gameBuild + L" (supported).";
    if (g.game.gameFound)
    {
        text += L"\n";
        if (ModUpToDate())
            text += L"key2isaac " + g.game.modVersion + L" is installed.";
        else if (g.game.modInstalled)
            text += L"key2isaac " + g.game.modVersion + L" is installed; this is " + AvailableVersion() + L". Update it.";
        else if (g.game.otherDllPresent)
            text += L"Another xinput1_4.dll is in the game folder (from another mod?). Installing keeps it as a backup.";
        else
            text += L"key2isaac is not installed in the game.";
    }
    SetText(g.gameStatus, text);
    if (g.promptBig && ModUpToDate())
    {
        wchar_t prompt[128];
        GetWindowTextW(g.prompt, prompt, ARRAYSIZE(prompt));
        if (wcscmp(prompt, kDoneInstallNext) == 0) SetPrompt(kDonePlay, true);  // step 1 is done now too
    }
    UpdateButtons();
}

void SetIdlePrompt()
{
    SetPrompt(g.keyboards.empty()
        ? L"No player keyboards yet. Plug in a USB keyboard for another player and add it."
        : L"Each player keyboard is one more player in Isaac (up to 3, plus the main keyboard).");
}

// ---- Adding a keyboard: a popup that waits for a key on it, then a key on the one that stays ------

constexpr int kPopupWidth = 500, kPopupHeight = 214;
constexpr DWORD kPopupStyle = WS_POPUP | WS_CAPTION, kPopupExStyle = WS_EX_TOPMOST | WS_EX_DLGMODALFRAME;
const wchar_t kPopupClass[] = L"key2isaac.add";

void LayoutPopup()
{
    const int m = 16, w = kPopupWidth - 2 * m;
    auto place = [](HWND h, int x, int y, int cx, int cy) { MoveWindow(h, S(x), S(y), S(cx), S(cy), TRUE); };
    place(g.popStep1, m, 16, w, 36);
    place(g.popStep2, m, 60, w, 36);
    place(g.popMessage, m + 4, 106, w - 4, 52);
    place(g.popCancel, kPopupWidth - m - 100, 168, 100, 30);
}

// Every key press in the popup is a step, so the Cancel button ignores the keyboard (Space or
// Enter on the main keyboard must not press it).
LRESULT CALLBACK MouseOnlyButton(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR)
{
    if (msg == WM_KEYDOWN || msg == WM_KEYUP || msg == WM_CHAR) return 0;
    return DefSubclassProc(h, msg, wp, lp);
}

void StopListening()
{
    RAWINPUTDEVICE rid = { 0x01, 0x06, RIDEV_REMOVE, nullptr };
    RegisterRawInputDevices(&rid, 1, sizeof rid);
    g.pressedDevice = nullptr;
}

void CloseAddPopup()
{
    StopListening();
    if (!g.popup) return;
    EnableWindow(g.hwnd, TRUE);  // before the popup goes, so the main window gets activated
    HWND popup = g.popup;
    g.popup = nullptr;
    DestroyWindow(popup);
}

void CancelAdd()
{
    CloseAddPopup();
    g.mode = Mode::Idle;
    SetIdlePrompt();
    UpdateButtons();
}

void OpenAddPopup()
{
    if (g.keyboards.size() >= KEY2ISAAC_MAX_KEYBOARDS)
    {
        Ask(L"Isaac has 4 players: the main keyboard plus up to 3 player keyboards.", MB_OK | MB_ICONINFORMATION);
        return;
    }
    RECT r = { 0, 0, S(kPopupWidth), S(kPopupHeight) };
    AdjustWindowRectExForDpi(&r, kPopupStyle, FALSE, kPopupExStyle, g.dpi);
    RECT main;
    GetWindowRect(g.hwnd, &main);
    int cx = r.right - r.left, cy = r.bottom - r.top;
    int x = (main.left + main.right - cx) / 2, y = (main.top + main.bottom - cy) / 2;
    // WM_CREATE fills in g.popup and its controls
    CreateWindowExW(kPopupExStyle, kPopupClass, L"Add a player keyboard", kPopupStyle, x, y, cx, cy,
                    g.hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!g.popup) return;

    RAWINPUTDEVICE rid = { 0x01, 0x06, RIDEV_INPUTSINK, g.popup };  // keyboards, even when not focused
    if (!RegisterRawInputDevices(&rid, 1, sizeof rid))
    {
        CloseAddPopup();
        Ask(L"Cannot listen to keyboards (RegisterRawInputDevices failed).", MB_OK | MB_ICONERROR);
        return;
    }
    g.mode = Mode::WaitTarget;
    UpdateButtons();
    EnableWindow(g.hwnd, FALSE);
    ShowWindow(g.popup, SW_SHOW);
    SetForegroundWindow(g.popup);
}

DWORD WINAPI Job(void* param);

struct JobArgs { HWND hwnd; std::wstring id; bool install; };
struct JobResult { bool ok; bool install; std::wstring message; };

void StartJob(const std::wstring& id, bool install)
{
    g.mode = Mode::Working;
    std::wstring text = install ? L"Taking the keyboard away from Windows..." : L"Giving the keyboard back to Windows...";
    SetPrompt(text);
    if (g.popup)
    {
        SetText(g.popMessage, text);
        EnableWindow(g.popCancel, FALSE);
    }
    UpdateButtons();
    HANDLE t = CreateThread(nullptr, 0, Job, new JobArgs{ g.hwnd, id, install }, 0, nullptr);
    if (t) CloseHandle(t);
}

DWORD WINAPI Job(void* param)
{
    auto args = (JobArgs*)param;
    auto result = new JobResult{ false, args->install, L"" };
    result->ok = args->install ? InstallWinUsb(args->id, &result->message) : RestoreDriver(args->id, &result->message);
    PostMessageW(args->hwnd, WM_APP_JOB_DONE, 0, (LPARAM)result);
    delete args;
    return 0;
}

void ConfirmAdd()
{
    std::wstring uses = DeviceFunctions(g.targetId);
    std::wstring text = L"Make \"" + g.targetName + L"\" a player keyboard?\n\n"
        L"Windows stops using it" + (uses.empty() ? L"" : L" (now it is: " + uses + L")") +
        L" until you give it back here. In Isaac it is a keyboard for another player.\n\n" +
        (InstanceFollowsPort(g.targetId)
            ? L"This applies to the USB port it is in now: plugged into another port, it works in Windows as usual."
            : L"It stays a player keyboard in any USB port.");
    if (Ask(text) == IDYES) StartJob(g.targetId, true);
    else CancelAdd();
}

void OnKeyPress(HANDLE device)
{
    std::wstring usbId, keyboardId;
    bool usb = UsbDeviceOfRawKeyboard(device, &usbId, &keyboardId);
    if (g.mode == Mode::WaitTarget)
    {
        if (!usb)
        {
            SetText(g.popMessage, L"That keyboard is not a USB keyboard (Bluetooth, or built into a laptop?), so the "
                                  L"game mod cannot read it. Press a key on a USB keyboard.");
            return;
        }
        UsbDeviceInfo info;
        std::wstring name = FindUsbDevice(usbId, &info) ? info.name : DeviceName(usbId);
        if (!HasBootKeyboard(usbId))
        {
            SetText(g.popMessage, L"\"" + name + L"\" does not offer the standard keyboard mode the mod reads, so it "
                                  L"cannot be a player keyboard. Press a key on another keyboard.");
            return;
        }
        g.targetId = usbId;
        g.targetName = name;
        g.mode = Mode::WaitOther;
        SetStep(g.popStep1, true, L"1.  Player keyboard: " + name);
        SetText(g.popMessage, L"Now a key on your main keyboard, the one you keep for Windows, so you are not "
                              L"left without one.");
    }
    else if (g.mode == Mode::WaitOther)
    {
        if (usb && IsAtOrBelow(keyboardId, g.targetId))
        {
            SetText(g.popMessage, L"That is \"" + g.targetName + L"\" again. Press a key on your main keyboard (a "
                                  L"different one).");
            return;
        }
        StopListening();
        SetStep(g.popStep2, true, L"2.  Main keyboard found");
        SetText(g.popMessage, L"");
        UpdateWindow(g.popup);
        ConfirmAdd();
    }
}

// A step counts when the key comes back up, so the key is no longer down (or repeating) when
// the next thing, such as the confirmation, shows up. A key that was already down when the
// popup opened (Enter on "Add a keyboard...") does not count.
void OnRawInput(HRAWINPUT input)
{
    uint8_t buf[256];
    UINT size = sizeof buf;
    if (GetRawInputData(input, RID_INPUT, buf, &size, sizeof(RAWINPUTHEADER)) == (UINT)-1) return;
    auto raw = (RAWINPUT*)buf;
    if (raw->header.dwType != RIM_TYPEKEYBOARD || !raw->header.hDevice) return;  // injected input has no device
    HANDLE device = raw->header.hDevice;
    if (!(raw->data.keyboard.Flags & RI_KEY_BREAK))
    {
        g.pressedDevice = device;
        return;
    }
    if (device != g.pressedDevice) return;
    g.pressedDevice = nullptr;
    OnKeyPress(device);
}

LRESULT CALLBACK PopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
        g.popup = hwnd;
        g.popStep1 = StepRow(hwnd, IdStep1);
        g.popStep2 = StepRow(hwnd, IdStep2);
        g.popMessage = Control(hwnd, L"STATIC", L"Use the mouse to cancel: here every key press counts as a step.", 0);
        g.popCancel = Control(hwnd, L"BUTTON", L"Cancel", BS_PUSHBUTTON, IdPopupCancel);  // no tab stop
        SetWindowSubclass(g.popCancel, MouseOnlyButton, 0, 0);
        SetStep(g.popStep1, false, L"1.  Press a key on the keyboard for the other player");
        SetStep(g.popStep2, false, L"2.  Then press a key on your main keyboard");
        SetFonts(hwnd);
        LayoutPopup();
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE) SetFocus(hwnd);  // never the Cancel button
        return 0;
    case WM_DRAWITEM:
        if (((DRAWITEMSTRUCT*)lp)->CtlType == ODT_STATIC) DrawStep((DRAWITEMSTRUCT*)lp);
        return TRUE;
    case WM_CTLCOLORSTATIC:
        SetBkMode((HDC)wp, TRANSPARENT);
        return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    case WM_COMMAND:
        if (LOWORD(wp) == IdPopupCancel && g.mode != Mode::Working) CancelAdd();
        return 0;
    case WM_INPUT:
        if (g.mode == Mode::WaitTarget || g.mode == Mode::WaitOther) OnRawInput((HRAWINPUT)lp);
        return DefWindowProcW(hwnd, msg, wp, lp);
    case WM_CLOSE:
        return 0;  // only the Cancel button closes it (Alt+F4 is a key press)
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void GiveBackSelected()
{
    int i = ListView_GetNextItem(g.list, -1, LVNI_SELECTED);
    if (i < 0 || i >= (int)g.keyboards.size()) return;
    const UsbDeviceInfo& k = g.keyboards[i];
    if (Ask(L"Give \"" + k.name + L"\" back to Windows?\n\nIt types in Windows again, and Isaac no longer sees it.") == IDYES)
        StartJob(k.instanceId, false);
}

// ---- Game folder --------------------------------------------------------------------------

void ChangeFolder()
{
    IFileOpenDialog* dialog = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return;
    DWORD options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    dialog->SetTitle(L"The folder with isaac-ng.exe (The Binding of Isaac Rebirth)");
    IShellItem* item = nullptr;
    wchar_t* path = nullptr;
    if (SUCCEEDED(dialog->Show(g.hwnd)) && SUCCEEDED(dialog->GetResult(&item)) &&
        SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
    {
        if (IsGameFolder(path))
        {
            g.folder = path;
            SaveGameFolder(g.folder);
            RefreshGame();
        }
        else
            Ask(L"isaac-ng.exe is not in that folder.", MB_OK | MB_ICONWARNING);
        CoTaskMemFree(path);
    }
    if (item) item->Release();
    dialog->Release();
}

void InstallIntoGame()
{
    if (g.game.gameBuild.empty() &&
        Ask(L"This version of the game is not supported yet (key2isaac supports " + SupportedBuildNames(g.packaged) +
            L"). The mod would only pass controller input through and do nothing else. Install anyway?") != IDYES)
        return;
    std::wstring message;
    bool ok = InstallMod(g.folder, &message);
    Ask(message, MB_OK | (ok ? MB_ICONINFORMATION : MB_ICONERROR));
    RefreshGame();
}

void RemoveFromGame()
{
    std::wstring message;
    bool ok = RemoveMod(g.folder, &message);
    Ask(message, MB_OK | (ok ? MB_ICONINFORMATION : MB_ICONERROR));
    RefreshGame();
}

// ---- Window ---------------------------------------------------------------------------------

void CreateControls()
{
    HWND p = g.hwnd;
    g.step1 = StepRow(p, IdStep1);
    g.folderText = Control(p, L"STATIC", L"", SS_PATHELLIPSIS);
    g.changeFolder = Control(p, L"BUTTON", L"Change...", WS_TABSTOP | BS_PUSHBUTTON, IdChangeFolder);
    g.gameStatus = Control(p, L"STATIC", L"", 0);
    g.install = Control(p, L"BUTTON", L"Install into the game", WS_TABSTOP | BS_PUSHBUTTON, IdInstall);
    g.remove = Control(p, L"BUTTON", L"Remove from the game", WS_TABSTOP | BS_PUSHBUTTON, IdRemove);

    g.step2 = StepRow(p, IdStep2);
    g.intro = Control(p, L"STATIC", L"Keyboards currently on WinUSB, Windows' own driver. Windows does not type with "
                                    L"them; in Isaac each one is a keyboard for another player. Give one back to type with it again.", 0);
    g.list = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER,
                             0, 0, 0, 0, p, (HMENU)IdList, GetModuleHandleW(nullptr), nullptr);
    ListView_SetExtendedListViewStyle(g.list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    const wchar_t* headers[] = { L"Keyboard", L"USB port", L"VID:PID" };
    for (int i = 0; i < 3; i++)
    {
        LVCOLUMNW c = { LVCF_TEXT | LVCF_WIDTH };
        c.pszText = (wchar_t*)headers[i];
        c.cx = 100;
        ListView_InsertColumn(g.list, i, &c);
    }
    g.add = Control(p, L"BUTTON", L"Add a keyboard...", WS_TABSTOP | BS_PUSHBUTTON, IdAdd);
    g.giveBack = Control(p, L"BUTTON", L"Give back to Windows", WS_TABSTOP | BS_PUSHBUTTON, IdGiveBack);
    g.prompt = Control(p, L"STATIC", L"", 0);
    g.footer = Control(p, L"STATIC",
        L"In the game, player keyboards use Isaac's keyboard controls; press Enter on one to join. If a player "
        L"keyboard is player 1, pause with P: Esc does not work there. Restarting (hold R) only works on the main keyboard.", 0);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_CREATE:
        g.hwnd = hwnd;
        g.dpi = GetDpiForWindow(hwnd);
        CreateControls();
        CreateFonts();
        Layout();
        RefreshKeyboards();
        SetIdlePrompt();
        g.folder = FindGameFolder();
        RefreshGame();
        return 0;
    case WM_DPICHANGED:
    {
        g.dpi = HIWORD(wp);
        auto r = (RECT*)lp;
        SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        CreateFonts();
        Layout();
        return 0;
    }
    case WM_DRAWITEM:
        if (((DRAWITEMSTRUCT*)lp)->CtlType == ODT_STATIC) DrawStep((DRAWITEMSTRUCT*)lp);
        return TRUE;
    case WM_CTLCOLORSTATIC:
        SetBkMode((HDC)wp, TRANSPARENT);
        if ((HWND)lp == g.prompt && g.promptBig) SetTextColor((HDC)wp, RGB(16, 124, 16));
        return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    case WM_COMMAND:
        switch (LOWORD(wp))
        {
        case IdAdd: OpenAddPopup(); break;
        case IdGiveBack: GiveBackSelected(); break;
        case IdChangeFolder: ChangeFolder(); break;
        case IdInstall: InstallIntoGame(); break;
        case IdRemove: RemoveFromGame(); break;
        }
        return 0;
    case WM_NOTIFY:
        if (((NMHDR*)lp)->idFrom == IdList && ((NMHDR*)lp)->code == LVN_ITEMCHANGED) UpdateButtons();
        return 0;
    case WM_APP_JOB_DONE:
    {
        auto result = (JobResult*)lp;
        CloseAddPopup();
        g.mode = Mode::Idle;
        RefreshKeyboards();
        if (result->ok && result->install)
        {
            // "Done." unless Windows wants a restart, which matters more than what comes next
            std::wstring text = result->message != L"Done." ? result->message
                : ModUpToDate() ? kDonePlay
                : kDoneInstallNext;
            SetPrompt(text, true);
        }
        else
            SetPrompt(result->message);
        if (!result->ok) Ask(result->message + L"\n\nNothing was changed.", MB_OK | MB_ICONERROR);
        delete result;
        UpdateButtons();
        return 0;
    }
    case WM_DEVICECHANGE:
        SetTimer(hwnd, kRefreshTimer, 700, nullptr);  // devices come and go in bursts
        return TRUE;
    case WM_TIMER:
        if (wp == kRefreshTimer)
        {
            KillTimer(hwnd, kRefreshTimer);
            if (g.mode != Mode::Working) RefreshKeyboards();
        }
        return 0;
    case WM_DESTROY:
        CloseAddPopup();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, wchar_t*, int show)
{
    // DLLs loaded at run time come from System32 only, never from this exe's folder, which holds
    // the game's 32-bit xinput1_4.dll (and, being a download folder, whatever else is there).
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    INITCOMMONCONTROLSEX icc = { sizeof icc, ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    WNDCLASSEXW wc = { sizeof wc };
    wc.lpfnWndProc = WndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = L"key2isaac";
    wc.hIcon = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                 GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
    wc.hIconSm = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    RegisterClassExW(&wc);

    WNDCLASSEXW popup = wc;
    popup.lpfnWndProc = PopupProc;
    popup.lpszClassName = kPopupClass;
    RegisterClassExW(&popup);

    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    UINT dpi = GetDpiForSystem();
    RECT r = { 0, 0, MulDiv(kClientWidth, dpi, 96), MulDiv(kClientHeight, dpi, 96) };
    AdjustWindowRectExForDpi(&r, style, FALSE, WS_EX_CONTROLPARENT, dpi);
    HWND hwnd = CreateWindowExW(WS_EX_CONTROLPARENT, wc.lpszClassName, L"key2isaac " KEY2ISAAC_VERSION_W, style,
                                CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top,
                                nullptr, nullptr, instance, nullptr);
    ShowWindow(hwnd, show);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        // The popup is not a dialog: its keys are steps, never navigation
        if (IsDialogMessageW(hwnd, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    CoUninitialize();
    return 0;
}
