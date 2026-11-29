// USB devices and player keyboards, shared by the DLL (x86) and the setup utility (x64).
//
// A "player keyboard" is a USB device that is on Windows' WinUSB driver and has a boot keyboard
// interface: a keyboard someone took away from Windows on purpose (with the setup utility) so that
// a player can use it in the game. Nothing else ever puts a keyboard on WinUSB, so no list of
// chosen keyboards is needed: the driver assignment is the setting.
#pragma once

#include <windows.h>
#include <winusb.h>
#include <stdint.h>
#include <string>
#include <vector>

// A whole USB device (a composite device's parent, not one of its interfaces).
struct UsbDeviceInfo
{
    std::wstring instanceId;  // USB\VID_046D&PID_C52B\6&60F291F&0&8
    std::wstring path;        // device interface path, for CreateFile
    std::wstring service;     // function driver: WinUSB, usbccgp, HidUsb, ...
    std::wstring name;        // product name the device reports, else Windows' description
    std::wstring location;    // e.g. Port_#0008.Hub_#0001
    uint16_t vid = 0, pid = 0;

    bool OnWinUsb() const { return _wcsicmp(service.c_str(), L"WinUSB") == 0; }
};

// The present USB devices.
std::vector<UsbDeviceInfo> ListUsbDevices();

// The device with this instance ID, if present.
bool FindUsbDevice(const std::wstring& instanceId, UsbDeviceInfo* out);

struct BootKeyboardInterface
{
    bool found = false;
    uint8_t iface = 0, endpoint = 0;
    uint8_t position = 0;  // index among the device's interfaces (WinUSB's associated-interface index + 1)
    uint16_t maxPacket = 8;
};

// Looks for a boot keyboard interface (class 3, subclass 1, protocol 1) with an interrupt IN
// endpoint in a configuration descriptor.
BootKeyboardInterface FindBootKeyboard(const uint8_t* cfg, size_t len);

// Reads the device's configuration descriptor through its hub, without opening the device: works
// whatever its driver is and whoever has it open.
bool ReadConfigDescriptorFromHub(const std::wstring& instanceId, std::vector<uint8_t>* out);

// Has a boot keyboard interface (asks the hub).
bool HasBootKeyboard(const std::wstring& instanceId);

// The player keyboards that are plugged in.
std::vector<UsbDeviceInfo> ListPlayerKeyboards();

// A player keyboard, opened through WinUSB and switched to boot protocol.
class UsbKeyboard
{
public:
    ~UsbKeyboard() { Close(); }

    // On failure, why[] says why in words.
    bool Open(const UsbDeviceInfo& device, char* why, size_t whyLen);

    // Blocks until the next 8-byte boot report. false = device error (unplugged, ...).
    bool Read(uint8_t report[8], DWORD* error);

    void Close();

    uint8_t Interface() const { return m_iface; }
    uint8_t Endpoint() const { return m_endpoint; }

private:
    HANDLE m_file = INVALID_HANDLE_VALUE;
    WINUSB_INTERFACE_HANDLE m_usb = nullptr;  // first interface
    WINUSB_INTERFACE_HANDLE m_kb = nullptr;   // the boot keyboard interface (may be m_usb)
    HANDLE m_event = nullptr;
    uint8_t m_iface = 0, m_endpoint = 0;
    uint16_t m_maxPacket = 8;
};

// Turns successive boot reports into key changes: (HID usage, down).
class BootReportDiff
{
public:
    template <class F> void Apply(const uint8_t* cur, F onKey)
    {
        uint8_t changed = (uint8_t)(m_prev[0] ^ cur[0]);
        for (int bit = 0; bit < 8; bit++)
            if (changed & (1 << bit)) onKey((uint8_t)(0xE0 + bit), (cur[0] & (1 << bit)) != 0);
        for (int i = 2; i < 8; i++)
            if (m_prev[i] > 0x01 && !Has(cur, m_prev[i])) onKey(m_prev[i], false);
        for (int i = 2; i < 8; i++)
            if (cur[i] > 0x01 && !Has(m_prev, cur[i])) onKey(cur[i], true);
        for (int i = 0; i < 8; i++) m_prev[i] = cur[i];
    }
    void Reset() { for (auto& b : m_prev) b = 0; }

private:
    static bool Has(const uint8_t* r, uint8_t u)
    {
        for (int i = 2; i < 8; i++) if (r[i] == u) return true;
        return false;
    }
    uint8_t m_prev[8] = {};
};
