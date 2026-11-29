// Keyboard 2: a USB keyboard on Windows' WinUSB driver (put there by `key2x driver install`),
// read in boot protocol through winusb.dll, the same way key2x reads it with libusb.
#pragma once

#include <windows.h>
#include <winusb.h>
#include <stdint.h>

class UsbKeyboard
{
public:
    ~UsbKeyboard() { Close(); }

    // Opens the first present VID:PID device that is on WinUSB and has a boot keyboard
    // interface, switches it to boot protocol. On failure, why[] says why in words.
    bool Open(uint16_t vid, uint16_t pid, char* why, size_t whyLen);

    // Blocks until the next report. false = device error (unplugged, ...): Close and reopen.
    bool Read(uint8_t report[8], DWORD* error);

    void Close();

    const wchar_t* Path() const { return m_path; }
    uint8_t Interface() const { return m_iface; }
    uint8_t Endpoint() const { return m_endpoint; }

private:
    HANDLE m_file = INVALID_HANDLE_VALUE;
    WINUSB_INTERFACE_HANDLE m_usb = nullptr;    // first interface
    WINUSB_INTERFACE_HANDLE m_kb = nullptr;     // the boot keyboard interface (may be m_usb)
    HANDLE m_event = nullptr;
    uint8_t m_iface = 0, m_endpoint = 0;
    uint16_t m_maxPacket = 8;
    wchar_t m_path[512] = {};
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
