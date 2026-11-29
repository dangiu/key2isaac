#include "driver.h"

#include <windows.h>
#include <setupapi.h>
#include <cfgmgr32.h>
#include <newdev.h>
#include <objbase.h>
#include <stdio.h>
#include <vector>

namespace {

// The "USBDevice" setup class, winusb.inf's class.
const GUID kUsbDeviceClass = { 0x88BAE032, 0x5A81, 0x49F0, { 0xBC, 0x3D, 0xA4, 0xFF, 0x13, 0x82, 0x16, 0xD6 } };

std::wstring InboxWinUsbInf()
{
    wchar_t dir[MAX_PATH];
    GetWindowsDirectoryW(dir, MAX_PATH);
    return std::wstring(dir) + L"\\INF\\winusb.inf";
}

std::wstring ErrorText(DWORD error)
{
    wchar_t* text = nullptr;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                   nullptr, error, 0, (wchar_t*)&text, 0, nullptr);
    std::wstring s = text ? text : L"";
    LocalFree(text);
    while (!s.empty() && (s.back() == L'\n' || s.back() == L'\r' || s.back() == L'.')) s.pop_back();
    wchar_t code[32];
    swprintf_s(code, L" (0x%08lX)", error);
    return s + code;
}

std::wstring RegistryString(HDEVINFO set, SP_DEVINFO_DATA* d, DWORD prop)
{
    wchar_t buf[512] = {};
    SetupDiGetDeviceRegistryPropertyW(set, d, prop, nullptr, (BYTE*)buf, sizeof buf - sizeof(wchar_t), nullptr);
    return buf;
}

// The INF the device's current driver came from (winusb.inf, oem12.inf, ...).
std::wstring DriverInf(HDEVINFO set, SP_DEVINFO_DATA* d)
{
    HKEY key = SetupDiOpenDevRegKey(set, d, DICS_FLAG_GLOBAL, 0, DIREG_DRV, KEY_READ);
    if (key == INVALID_HANDLE_VALUE) return L"";
    wchar_t inf[MAX_PATH] = {};
    DWORD size = sizeof inf - sizeof(wchar_t);
    RegQueryValueExW(key, L"InfPath", nullptr, nullptr, (BYTE*)inf, &size);
    RegCloseKey(key);
    return inf;
}

bool SetClass(HDEVINFO set, SP_DEVINFO_DATA* d, const GUID& cls)
{
    wchar_t text[64];
    StringFromGUID2(cls, text, 64);
    return SetupDiSetDeviceRegistryPropertyW(set, d, SPDRP_CLASSGUID, (const BYTE*)text,
                                             (DWORD)((wcslen(text) + 1) * sizeof(wchar_t))) != FALSE;
}

// winusb.inf's generic "WinUsb Device" driver node, found by its section name (the description
// is localised).
bool FindWinUsbNode(HDEVINFO set, SP_DEVINFO_DATA* d, const std::wstring& inf, SP_DRVINFO_DATA_W* node)
{
    SP_DEVINSTALL_PARAMS_W p = { sizeof p };
    if (!SetupDiGetDeviceInstallParamsW(set, d, &p)) return false;
    wcscpy_s(p.DriverPath, inf.c_str());
    p.Flags |= DI_ENUMSINGLEINF;
    p.FlagsEx |= DI_FLAGSEX_ALLOWEXCLUDEDDRVS;
    if (!SetupDiSetDeviceInstallParamsW(set, d, &p)) return false;
    if (!SetupDiBuildDriverInfoList(set, d, SPDIT_CLASSDRIVER)) return false;

    std::vector<uint8_t> buf(8192);
    auto detail = (SP_DRVINFO_DETAIL_DATA_W*)buf.data();
    for (DWORD i = 0;; i++)
    {
        SP_DRVINFO_DATA_W info = { sizeof info };
        if (!SetupDiEnumDriverInfoW(set, d, SPDIT_CLASSDRIVER, i, &info)) return false;
        detail->cbSize = sizeof(SP_DRVINFO_DETAIL_DATA_W);
        if (!SetupDiGetDriverInfoDetailW(set, d, &info, detail, (DWORD)buf.size(), nullptr)) continue;
        if (_wcsicmp(detail->SectionName, L"WINUSB") == 0)
        {
            *node = info;
            return true;
        }
    }
}

void Rescan()
{
    DEVINST root;
    if (CM_Locate_DevNodeW(&root, nullptr, CM_LOCATE_DEVNODE_NORMAL) == CR_SUCCESS)
        CM_Reenumerate_DevNode(root, CM_REENUMERATE_SYNCHRONOUS);
}

}  // namespace

bool InstallWinUsb(const std::wstring& instanceId, std::wstring* message)
{
    std::wstring inf = InboxWinUsbInf();
    if (GetFileAttributesW(inf.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        *message = inf + L" is missing, so Windows' own WinUSB driver is not available.";
        return false;
    }

    HDEVINFO set = SetupDiCreateDeviceInfoList(nullptr, nullptr);
    if (set == INVALID_HANDLE_VALUE) { *message = L"SetupDiCreateDeviceInfoList: " + ErrorText(GetLastError()); return false; }
    struct Free { HDEVINFO s; ~Free() { SetupDiDestroyDeviceInfoList(s); } } free{ set };

    SP_DEVINFO_DATA d = { sizeof d };
    if (!SetupDiOpenDeviceInfoW(set, instanceId.c_str(), nullptr, 0, &d))
    {
        *message = L"The keyboard is not plugged in any more.";
        return false;
    }
    if (_wcsicmp(RegistryString(set, &d, SPDRP_SERVICE).c_str(), L"WinUSB") == 0)
    {
        *message = L"It is already a player keyboard.";
        return true;
    }

    // A class driver list only holds drivers of the device's own setup class, and winusb.inf is
    // class USBDevice. Like Device Manager's "pick a class" step, switch the class first, and put
    // it back if the install doesn't happen.
    GUID original = d.ClassGuid;
    bool classChanged = false;
    if (!IsEqualGUID(original, kUsbDeviceClass))
    {
        if (!SetClass(set, &d, kUsbDeviceClass))
        {
            *message = L"Changing the device class failed: " + ErrorText(GetLastError());
            return false;
        }
        classChanged = true;
    }

    bool installed = false;
    SP_DRVINFO_DATA_W node;
    BOOL reboot = FALSE;
    if (!FindWinUsbNode(set, &d, inf, &node))
        *message = L"Windows' winusb.inf offers no WinUSB driver for this device.";
    else if (!DiInstallDevice(nullptr, set, &d, &node, DIIDFLAG_NOFINISHINSTALLUI, &reboot))
        *message = L"Installing WinUSB failed: " + ErrorText(GetLastError());
    else
        installed = true;

    if (!installed)
    {
        if (classChanged) SetClass(set, &d, original);  // best effort; the old driver stays either way
        return false;
    }
    *message = reboot ? L"Done. Windows asks for a restart to finish." : L"Done.";
    return true;
}

bool RestoreDriver(const std::wstring& instanceId, std::wstring* message)
{
    HDEVINFO set = SetupDiCreateDeviceInfoList(nullptr, nullptr);
    if (set == INVALID_HANDLE_VALUE) { *message = L"SetupDiCreateDeviceInfoList: " + ErrorText(GetLastError()); return false; }
    struct Free { HDEVINFO s; ~Free() { SetupDiDestroyDeviceInfoList(s); } } free{ set };

    SP_DEVINFO_DATA d = { sizeof d };
    if (!SetupDiOpenDeviceInfoW(set, instanceId.c_str(), nullptr, 0, &d))
    {
        *message = L"The keyboard is not plugged in. Plug it in (into the same USB port) and try again.";
        return false;
    }
    if (_wcsicmp(RegistryString(set, &d, SPDRP_SERVICE).c_str(), L"WinUSB") != 0)
    {
        *message = L"Windows already uses it as a normal device.";
        return true;
    }
    std::wstring inf = DriverInf(set, &d);

    BOOL reboot = FALSE;
    if (!DiUninstallDevice(nullptr, set, &d, 0, &reboot))
    {
        *message = L"Removing WinUSB failed: " + ErrorText(GetLastError());
        return false;
    }

    std::wstring note;
    if (_wcsnicmp(inf.c_str(), L"oem", 3) == 0)  // a WinUSB package from Zadig: delete it too
        note = SetupUninstallOEMInfW(inf.c_str(), SUOI_FORCEDELETE, nullptr)
            ? L" Also deleted the WinUSB driver package " + inf + L" (from Zadig)."
            : L" Could not delete the driver package " + inf + L"; Windows may put WinUSB back. "
              L"Delete it with: pnputil /delete-driver " + inf + L" /uninstall";
    Rescan();
    *message = std::wstring(L"Done. Windows uses it normally again.") + note +
               (reboot ? L" Windows asks for a restart to finish." : L"");
    return true;
}
