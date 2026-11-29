// key2isaac setup: chooses the player keyboards (takes them away from Windows by putting Windows'
// own WinUSB driver on them, or gives them back) and installs the game DLL into Isaac's folder.
// Runs elevated (see setup.manifest): changing a device's driver needs admin rights.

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
enum Id { IdList = 100, IdAdd, IdGiveBack, IdCancel, IdChangeFolder, IdInstall, IdRemove };
enum class Mode { Idle, WaitTarget, WaitOther, Working };

struct App
{
    HWND hwnd = nullptr;
    HWND heading1, intro, list, add, giveBack, prompt, cancel;
    HWND heading2, folderText, changeFolder, gameStatus, install, remove, footer;
    HFONT font = nullptr, bold = nullptr;
    UINT dpi = 96;

    Mode mode = Mode::Idle;
    std::wstring targetId, targetName;  // the keyboard being added
    std::vector<UsbDeviceInfo> keyboards;
    std::wstring folder;
    GameStatus game;
} g;

int S(int px) { return MulDiv(px, (int)g.dpi, 96); }

void SetText(HWND h, const std::wstring& text) { SetWindowTextW(h, text.c_str()); }

int Ask(const std::wstring& text, UINT flags = MB_YESNO | MB_ICONQUESTION)
{
    return MessageBoxW(g.hwnd, text.c_str(), L"key2isaac", flags);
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

// ---- Layout and state -------------------------------------------------------------------

void CreateFonts()
{
    if (g.font) DeleteObject(g.font);
    if (g.bold) DeleteObject(g.bold);
    NONCLIENTMETRICSW m = { sizeof m };
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof m, &m, 0, g.dpi);
    g.font = CreateFontIndirectW(&m.lfMessageFont);
    m.lfMessageFont.lfWeight = FW_SEMIBOLD;
    m.lfMessageFont.lfHeight = m.lfMessageFont.lfHeight * 6 / 5;
    g.bold = CreateFontIndirectW(&m.lfMessageFont);
    EnumChildWindows(g.hwnd, [](HWND child, LPARAM) -> BOOL {
        bool heading = child == g.heading1 || child == g.heading2;
        SendMessageW(child, WM_SETFONT, (WPARAM)(heading ? g.bold : g.font), TRUE);
        return TRUE;
    }, 0);
}

constexpr int kClientWidth = 640, kClientHeight = 560;

void Layout()
{
    const int m = 16, w = kClientWidth - 2 * m;
    auto place = [](HWND h, int x, int y, int cx, int cy) { MoveWindow(h, S(x), S(y), S(cx), S(cy), TRUE); };
    place(g.heading1, m, 12, w, 26);
    place(g.intro, m, 40, w, 36);
    place(g.list, m, 80, w, 120);
    place(g.add, m, 210, 180, 30);
    place(g.giveBack, m + 190, 210, 180, 30);
    place(g.prompt, m, 250, w - 110, 60);
    place(g.cancel, kClientWidth - m - 100, 250, 100, 30);
    place(g.heading2, m, 326, w, 26);
    place(g.folderText, m, 358, w - 110, 22);
    place(g.changeFolder, kClientWidth - m - 100, 354, 100, 30);
    place(g.gameStatus, m, 392, w, 52);
    place(g.install, m, 448, 180, 30);
    place(g.remove, m + 190, 448, 180, 30);
    place(g.footer, m, 492, w, 56);

    int cols[] = { 300, 170, 100 };
    for (int i = 0; i < 3; i++) ListView_SetColumnWidth(g.list, i, S(cols[i]));
}

void UpdateButtons()
{
    bool idle = g.mode == Mode::Idle;
    bool waiting = g.mode == Mode::WaitTarget || g.mode == Mode::WaitOther;
    EnableWindow(g.add, idle);
    EnableWindow(g.giveBack, idle && ListView_GetNextItem(g.list, -1, LVNI_SELECTED) >= 0);
    ShowWindow(g.cancel, waiting ? SW_SHOW : SW_HIDE);
    EnableWindow(g.changeFolder, idle);
    EnableWindow(g.install, idle && g.game.gameFound);
    EnableWindow(g.remove, idle && g.game.modInstalled);
    SetText(g.install, g.game.modInstalled ? (g.game.modVersion == KEY2ISAAC_VERSION_W ? L"Reinstall" : L"Update")
                                           : L"Install into the game");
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
    g.game = GetGameStatus(g.folder);
    SetText(g.folderText, g.game.gameFound ? g.folder : L"Not found. Choose the folder that has isaac-ng.exe in it.");
    std::wstring text;
    if (g.game.gameFound)
    {
        text = g.game.gameBuild.empty()
            ? L"This version of the game is not supported yet: the mod would stay inactive until key2isaac is updated."
            : L"Game version: " + g.game.gameBuild + L" (supported).";
        text += L"\n";
        if (g.game.modInstalled && g.game.modVersion == KEY2ISAAC_VERSION_W)
            text += L"key2isaac " + g.game.modVersion + L" is installed.";
        else if (g.game.modInstalled)
            text += L"key2isaac " + g.game.modVersion + L" is installed; this is " KEY2ISAAC_VERSION_W L". Update it.";
        else if (g.game.otherDllPresent)
            text += L"Another xinput1_4.dll is in the game folder (from another mod?). Installing keeps it as a backup.";
        else
            text += L"key2isaac is not installed in the game.";
    }
    SetText(g.gameStatus, text);
    UpdateButtons();
}

void SetIdlePrompt()
{
    SetText(g.prompt, g.keyboards.empty()
        ? L"No player keyboards yet. Plug in a USB keyboard for another player and add it."
        : L"Each player keyboard is one more player in Isaac (up to 3, plus the main keyboard).");
}

// ---- Adding a keyboard: identify it by a key press, then a key on the one that stays --------

void StartIdentify()
{
    if (g.keyboards.size() >= KEY2ISAAC_MAX_KEYBOARDS)
    {
        Ask(L"Isaac has 4 players: the main keyboard plus up to 3 player keyboards.", MB_OK | MB_ICONINFORMATION);
        return;
    }
    RAWINPUTDEVICE rid = { 0x01, 0x06, RIDEV_INPUTSINK, g.hwnd };  // keyboards, even when not focused
    if (!RegisterRawInputDevices(&rid, 1, sizeof rid))
    {
        Ask(L"Cannot listen to keyboards (RegisterRawInputDevices failed).", MB_OK | MB_ICONERROR);
        return;
    }
    g.mode = Mode::WaitTarget;
    SetText(g.prompt, L"Press any key on the keyboard you want to give to another player.");
    UpdateButtons();
}

void StopIdentify()
{
    RAWINPUTDEVICE rid = { 0x01, 0x06, RIDEV_REMOVE, nullptr };
    RegisterRawInputDevices(&rid, 1, sizeof rid);
}

DWORD WINAPI Job(void* param);

struct JobArgs { HWND hwnd; std::wstring id; bool install; };
struct JobResult { bool ok; bool install; std::wstring message; };

void StartJob(const std::wstring& id, bool install)
{
    g.mode = Mode::Working;
    SetText(g.prompt, install ? L"Taking the keyboard away from Windows..." : L"Giving the keyboard back to Windows...");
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
    else { g.mode = Mode::Idle; SetIdlePrompt(); UpdateButtons(); }
}

void OnKeyPress(HANDLE device)
{
    std::wstring usbId, keyboardId;
    bool usb = UsbDeviceOfRawKeyboard(device, &usbId, &keyboardId);
    if (g.mode == Mode::WaitTarget)
    {
        if (!usb)
        {
            SetText(g.prompt, L"That keyboard is not a USB keyboard (Bluetooth, or built into a laptop?), so the game "
                              L"mod cannot read it. Press a key on a USB keyboard, or Cancel.");
            return;
        }
        UsbDeviceInfo info;
        std::wstring name = FindUsbDevice(usbId, &info) ? info.name : DeviceName(usbId);
        if (!HasBootKeyboard(usbId))
        {
            SetText(g.prompt, L"\"" + name + L"\" does not offer the standard keyboard mode the mod reads, so it "
                              L"cannot be a player keyboard. Press a key on another keyboard, or Cancel.");
            return;
        }
        g.targetId = usbId;
        g.targetName = name;
        g.mode = Mode::WaitOther;
        SetText(g.prompt, L"Got it: \"" + name + L"\". Now press a key on your main keyboard (the one you "
                          L"keep for Windows), so you are not left without one.");
    }
    else if (g.mode == Mode::WaitOther)
    {
        if (usb && IsAtOrBelow(keyboardId, g.targetId))
        {
            SetText(g.prompt, L"That is \"" + g.targetName + L"\" again. Press a key on your main keyboard (a "
                              L"different one), or Cancel.");
            return;
        }
        StopIdentify();
        ConfirmAdd();
    }
}

void OnRawInput(HRAWINPUT input)
{
    uint8_t buf[256];
    UINT size = sizeof buf;
    if (GetRawInputData(input, RID_INPUT, buf, &size, sizeof(RAWINPUTHEADER)) == (UINT)-1) return;
    auto raw = (RAWINPUT*)buf;
    if (raw->header.dwType != RIM_TYPEKEYBOARD || !raw->header.hDevice) return;  // injected input has no device
    if (raw->data.keyboard.Flags & RI_KEY_BREAK) return;                       // a release
    OnKeyPress(raw->header.hDevice);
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
        Ask(L"This version of the game is not supported yet. The mod would only pass controller input through "
            L"and do nothing else. Install anyway?") != IDYES)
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

HWND Control(const wchar_t* cls, const wchar_t* text, DWORD style, int id = 0)
{
    return CreateWindowExW(0, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, g.hwnd,
                           (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
}

void CreateControls()
{
    g.heading1 = Control(L"STATIC", L"Player keyboards", 0);
    g.intro = Control(L"STATIC", L"Keyboards for the other players. Windows does not use them (they don't type) "
                                 L"until you give them back here; in Isaac each one is a keyboard for another player.", 0);
    g.list = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | LVS_NOSORTHEADER,
                             0, 0, 0, 0, g.hwnd, (HMENU)IdList, GetModuleHandleW(nullptr), nullptr);
    ListView_SetExtendedListViewStyle(g.list, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    const wchar_t* headers[] = { L"Keyboard", L"USB port", L"VID:PID" };
    for (int i = 0; i < 3; i++)
    {
        LVCOLUMNW c = { LVCF_TEXT | LVCF_WIDTH };
        c.pszText = (wchar_t*)headers[i];
        c.cx = 100;
        ListView_InsertColumn(g.list, i, &c);
    }
    g.add = Control(L"BUTTON", L"Add a keyboard...", WS_TABSTOP | BS_PUSHBUTTON, IdAdd);
    g.giveBack = Control(L"BUTTON", L"Give back to Windows", WS_TABSTOP | BS_PUSHBUTTON, IdGiveBack);
    g.prompt = Control(L"STATIC", L"", 0);
    g.cancel = Control(L"BUTTON", L"Cancel", WS_TABSTOP | BS_PUSHBUTTON, IdCancel);
    g.heading2 = Control(L"STATIC", L"The Binding of Isaac: Repentance+", 0);
    g.folderText = Control(L"STATIC", L"", SS_PATHELLIPSIS);
    g.changeFolder = Control(L"BUTTON", L"Change...", WS_TABSTOP | BS_PUSHBUTTON, IdChangeFolder);
    g.gameStatus = Control(L"STATIC", L"", 0);
    g.install = Control(L"BUTTON", L"Install into the game", WS_TABSTOP | BS_PUSHBUTTON, IdInstall);
    g.remove = Control(L"BUTTON", L"Remove from the game", WS_TABSTOP | BS_PUSHBUTTON, IdRemove);
    g.footer = Control(L"STATIC",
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
    case WM_CTLCOLORSTATIC:
        SetBkMode((HDC)wp, TRANSPARENT);
        return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    case WM_COMMAND:
        switch (LOWORD(wp))
        {
        case IdAdd: StartIdentify(); break;
        case IdGiveBack: GiveBackSelected(); break;
        case IdCancel: StopIdentify(); g.mode = Mode::Idle; SetIdlePrompt(); UpdateButtons(); break;
        case IdChangeFolder: ChangeFolder(); break;
        case IdInstall: InstallIntoGame(); break;
        case IdRemove: RemoveFromGame(); break;
        }
        return 0;
    case WM_NOTIFY:
        if (((NMHDR*)lp)->idFrom == IdList && ((NMHDR*)lp)->code == LVN_ITEMCHANGED) UpdateButtons();
        return 0;
    case WM_INPUT:
        if (g.mode == Mode::WaitTarget || g.mode == Mode::WaitOther) OnRawInput((HRAWINPUT)lp);
        return DefWindowProcW(hwnd, msg, wp, lp);
    case WM_APP_JOB_DONE:
    {
        auto result = (JobResult*)lp;
        g.mode = Mode::Idle;
        RefreshKeyboards();
        std::wstring text = result->message;
        if (result->ok && result->install)
            text += L" If Isaac is running, the keyboard joins the game within a few seconds.";
        SetText(g.prompt, text);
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
        StopIdentify();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, wchar_t*, int show)
{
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
        if (IsDialogMessageW(hwnd, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    CoUninitialize();
    return 0;
}
