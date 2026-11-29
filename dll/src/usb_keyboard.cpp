#include "usb_keyboard.h"

#include <setupapi.h>
#include <stdio.h>
#include <wchar.h>

// GUID_DEVINTERFACE_USB_DEVICE: the USB hub registers it for every device it enumerates, so it
// finds a device whatever its function driver is (libusb's WinUSB backend opens the same path).
static const GUID kUsbDeviceInterface =
    { 0xA5DCBF10, 0x6530, 0x11D2, { 0x90, 0x1F, 0x00, 0xC0, 0x4F, 0xB9, 0x51, 0xED } };

namespace {

struct BootInterface
{
    bool found = false;
    uint8_t iface = 0, endpoint = 0, position = 0;  // position: index among the interfaces
    uint16_t maxPacket = 8;
};

// Walks a configuration descriptor for a boot keyboard interface (class 3, subclass 1,
// protocol 1, alternate setting 0) with an interrupt IN endpoint.
BootInterface FindBootKeyboard(const uint8_t* cfg, ULONG len)
{
    BootInterface r;
    int position = -1;
    bool inBootKb = false;
    for (ULONG off = 0; off + 2 <= len && cfg[off] > 0; off += cfg[off])
    {
        uint8_t type = cfg[off + 1];
        if (type == 4 && off + 9 <= len)  // interface
        {
            if (cfg[off + 3] == 0) position++;
            inBootKb = cfg[off + 3] == 0 && cfg[off + 5] == 3 && cfg[off + 6] == 1 && cfg[off + 7] == 1;
            if (inBootKb) { r.iface = cfg[off + 2]; r.position = (uint8_t)position; }
        }
        else if (type == 5 && inBootKb && off + 7 <= len)  // endpoint
        {
            uint8_t addr = cfg[off + 2], attr = cfg[off + 3];
            if ((addr & 0x80) && (attr & 3) == 3)
            {
                r.found = true;
                r.endpoint = addr;
                r.maxPacket = (uint16_t)(cfg[off + 4] | cfg[off + 5] << 8);
                return r;
            }
        }
    }
    return r;
}

bool HidClassRequest(WINUSB_INTERFACE_HANDLE h, uint8_t request, uint16_t value, uint8_t iface)
{
    WINUSB_SETUP_PACKET sp = {};
    sp.RequestType = 0x21;  // host to device, class, interface
    sp.Request = request;
    sp.Value = value;
    sp.Index = iface;
    sp.Length = 0;
    ULONG done = 0;
    return WinUsb_ControlTransfer(h, sp, nullptr, 0, &done, nullptr) != FALSE;
}

}  // namespace

bool UsbKeyboard::Open(uint16_t vid, uint16_t pid, char* why, size_t whyLen)
{
    Close();
    wchar_t needle[32];
    swprintf_s(needle, L"vid_%04x&pid_%04x", vid, pid);
    _snprintf_s(why, whyLen, _TRUNCATE, "no USB device %04X:%04X is plugged in", vid, pid);

    HDEVINFO set = SetupDiGetClassDevsW(&kUsbDeviceInterface, nullptr, nullptr,
                                        DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE)
    {
        _snprintf_s(why, whyLen, _TRUNCATE, "SetupDiGetClassDevs failed (%lu)", GetLastError());
        return false;
    }

    bool opened = false;
    SP_DEVICE_INTERFACE_DATA ifd = { sizeof ifd };
    for (DWORD i = 0; !opened && SetupDiEnumDeviceInterfaces(set, nullptr, &kUsbDeviceInterface, i, &ifd); i++)
    {
        union { SP_DEVICE_INTERFACE_DETAIL_DATA_W d; uint8_t raw[1100]; } detail;
        detail.d.cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        SP_DEVINFO_DATA dev = { sizeof dev };
        if (!SetupDiGetDeviceInterfaceDetailW(set, &ifd, &detail.d, sizeof detail, nullptr, &dev)) continue;

        wchar_t lower[512];
        wcsncpy_s(lower, detail.d.DevicePath, _TRUNCATE);
        _wcslwr_s(lower);
        if (!wcsstr(lower, needle)) continue;

        wchar_t service[64] = {};
        SetupDiGetDeviceRegistryPropertyW(set, &dev, SPDRP_SERVICE, nullptr, (BYTE*)service, sizeof service - 2, nullptr);
        if (_wcsicmp(service, L"WinUSB") != 0)
        {
            _snprintf_s(why, whyLen, _TRUNCATE,
                        "%04X:%04X is plugged in but on driver '%ls', not WinUSB (run: key2x driver install)",
                        vid, pid, service[0] ? service : L"?");
            continue;
        }

        m_file = CreateFileW(detail.d.DevicePath, GENERIC_READ | GENERIC_WRITE,
                             FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                             FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, nullptr);
        if (m_file == INVALID_HANDLE_VALUE)
        {
            DWORD e = GetLastError();
            _snprintf_s(why, whyLen, _TRUNCATE, e == ERROR_ACCESS_DENIED
                        ? "%04X:%04X is in use by another program (is key2x running? close it while playing)"
                        : "%04X:%04X: CreateFile failed (%lu)", vid, pid, e);
            continue;
        }
        if (!WinUsb_Initialize(m_file, &m_usb))
        {
            _snprintf_s(why, whyLen, _TRUNCATE, "%04X:%04X: WinUsb_Initialize failed (%lu)", vid, pid, GetLastError());
            Close();
            continue;
        }

        uint8_t cfg[1024];
        ULONG len = 0;
        if (!WinUsb_GetDescriptor(m_usb, 2 /* configuration */, 0, 0, cfg, sizeof cfg, &len))
        {
            _snprintf_s(why, whyLen, _TRUNCATE, "%04X:%04X: reading the configuration descriptor failed (%lu)",
                        vid, pid, GetLastError());
            Close();
            continue;
        }
        BootInterface kb = FindBootKeyboard(cfg, len);
        if (!kb.found)
        {
            _snprintf_s(why, whyLen, _TRUNCATE, "%04X:%04X has no boot keyboard interface", vid, pid);
            Close();
            continue;
        }
        if (kb.position == 0) m_kb = m_usb;
        else if (!WinUsb_GetAssociatedInterface(m_usb, (UCHAR)(kb.position - 1), &m_kb))
        {
            _snprintf_s(why, whyLen, _TRUNCATE, "%04X:%04X: opening interface %u failed (%lu)",
                        vid, pid, kb.iface, GetLastError());
            Close();
            continue;
        }
        m_iface = kb.iface;
        m_endpoint = kb.endpoint;
        m_maxPacket = kb.maxPacket < 8 ? 8 : kb.maxPacket;

        if (!HidClassRequest(m_kb, 0x0B /* SET_PROTOCOL */, 0 /* boot */, m_iface))
        {
            _snprintf_s(why, whyLen, _TRUNCATE, "%04X:%04X: SET_PROTOCOL(boot) failed (%lu)", vid, pid, GetLastError());
            Close();
            continue;
        }
        HidClassRequest(m_kb, 0x0A /* SET_IDLE */, 0, m_iface);  // optional; some devices stall it

        m_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        wcsncpy_s(m_path, detail.d.DevicePath, _TRUNCATE);
        opened = true;
    }
    SetupDiDestroyDeviceInfoList(set);
    if (opened) why[0] = 0;
    return opened;
}

bool UsbKeyboard::Read(uint8_t report[8], DWORD* error)
{
    uint8_t buf[64];
    ULONG want = m_maxPacket <= sizeof buf ? m_maxPacket : (ULONG)sizeof buf;
    for (;;)
    {
        OVERLAPPED ov = {};
        ov.hEvent = m_event;
        ResetEvent(m_event);
        ULONG got = 0;
        if (!WinUsb_ReadPipe(m_kb, m_endpoint, buf, want, nullptr, &ov) && GetLastError() != ERROR_IO_PENDING)
        {
            *error = GetLastError();
            return false;
        }
        if (!WinUsb_GetOverlappedResult(m_kb, &ov, &got, TRUE))
        {
            *error = GetLastError();
            return false;
        }
        if (got < 8) continue;
        if (buf[2] == 0x01) continue;  // ErrorRollOver: too many keys; keep the previous state
        for (int i = 0; i < 8; i++) report[i] = buf[i];
        return true;
    }
}

void UsbKeyboard::Close()
{
    if (m_kb && m_kb != m_usb) WinUsb_Free(m_kb);
    if (m_usb) WinUsb_Free(m_usb);
    if (m_file != INVALID_HANDLE_VALUE) CloseHandle(m_file);
    if (m_event) CloseHandle(m_event);
    m_kb = m_usb = nullptr;
    m_file = INVALID_HANDLE_VALUE;
    m_event = nullptr;
}
