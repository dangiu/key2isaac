#include "usb.h"

#include <setupapi.h>
#include <cfgmgr32.h>
#include <devpropdef.h>
#include <winioctl.h>
// winusbio.h (from winusb.h) #defines LowSpeed, which usbioctl.h uses as a field name.
#pragma push_macro("LowSpeed")
#undef LowSpeed
#include <usbioctl.h>
#pragma pop_macro("LowSpeed")
#include <stdio.h>
#include <wchar.h>

// GUID_DEVINTERFACE_USB_DEVICE: registered by the hub for every device it enumerates, whatever the
// function driver (libusb's WinUSB backend opens the same path).
static const GUID kUsbDeviceInterface =
    { 0xA5DCBF10, 0x6530, 0x11D2, { 0x90, 0x1F, 0x00, 0xC0, 0x4F, 0xB9, 0x51, 0xED } };
// GUID_DEVINTERFACE_USB_HUB
static const GUID kUsbHubInterface =
    { 0xF18A0E88, 0xC30C, 0x11D0, { 0x88, 0x15, 0x00, 0xA0, 0xC9, 0x06, 0xBE, 0xD8 } };
// DEVPKEY_Device_BusReportedDeviceDesc: the product string the device reported, kept whatever
// driver Windows gives it (the description becomes "WinUsb Device" on WinUSB).
static const DEVPROPKEY kBusReportedName =
    { { 0x540B947E, 0x8B40, 0x45BC, { 0xA8, 0xA2, 0x6A, 0x0B, 0x89, 0x4C, 0xBD, 0xA2 } }, 4 };

namespace {

std::wstring RegistryString(HDEVINFO set, SP_DEVINFO_DATA* dev, DWORD prop)
{
    wchar_t buf[512] = {};
    if (!SetupDiGetDeviceRegistryPropertyW(set, dev, prop, nullptr, (BYTE*)buf, sizeof buf - sizeof(wchar_t), nullptr))
        return L"";
    return buf;
}

std::wstring PropertyString(HDEVINFO set, SP_DEVINFO_DATA* dev, const DEVPROPKEY& key)
{
    wchar_t buf[512] = {};
    DEVPROPTYPE type = 0;
    if (!SetupDiGetDevicePropertyW(set, dev, &key, &type, (BYTE*)buf, sizeof buf - sizeof(wchar_t), nullptr, 0) ||
        type != DEVPROP_TYPE_STRING)
        return L"";
    return buf;
}

uint16_t HexAfter(const std::wstring& s, const wchar_t* tag)
{
    size_t at = s.find(tag);
    return at == std::wstring::npos ? 0 : (uint16_t)wcstoul(s.c_str() + at + wcslen(tag), nullptr, 16);
}

template <class F> void ForEachUsbDevice(F visit)
{
    HDEVINFO set = SetupDiGetClassDevsW(&kUsbDeviceInterface, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return;
    SP_DEVICE_INTERFACE_DATA ifd = { sizeof ifd };
    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(set, nullptr, &kUsbDeviceInterface, i, &ifd); i++)
    {
        union { SP_DEVICE_INTERFACE_DETAIL_DATA_W d; uint8_t raw[2048]; } detail;
        detail.d.cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        SP_DEVINFO_DATA dev = { sizeof dev };
        if (!SetupDiGetDeviceInterfaceDetailW(set, &ifd, &detail.d, sizeof detail, nullptr, &dev)) continue;

        UsbDeviceInfo d;
        wchar_t id[MAX_DEVICE_ID_LEN] = {};
        if (!SetupDiGetDeviceInstanceIdW(set, &dev, id, MAX_DEVICE_ID_LEN, nullptr)) continue;
        d.instanceId = id;
        d.path = detail.d.DevicePath;
        d.service = RegistryString(set, &dev, SPDRP_SERVICE);
        d.location = RegistryString(set, &dev, SPDRP_LOCATION_INFORMATION);
        d.name = PropertyString(set, &dev, kBusReportedName);
        if (d.name.empty()) d.name = RegistryString(set, &dev, SPDRP_DEVICEDESC);
        d.vid = HexAfter(d.instanceId, L"VID_");
        d.pid = HexAfter(d.instanceId, L"PID_");
        if (!visit(d)) break;
    }
    SetupDiDestroyDeviceInfoList(set);
}

bool HidClassRequest(WINUSB_INTERFACE_HANDLE h, uint8_t request, uint16_t value, uint8_t iface)
{
    WINUSB_SETUP_PACKET sp = {};
    sp.RequestType = 0x21;  // host to device, class, interface
    sp.Request = request;
    sp.Value = value;
    sp.Index = iface;
    ULONG done = 0;
    return WinUsb_ControlTransfer(h, sp, nullptr, 0, &done, nullptr) != FALSE;
}

}  // namespace

std::vector<UsbDeviceInfo> ListUsbDevices()
{
    std::vector<UsbDeviceInfo> all;
    ForEachUsbDevice([&](const UsbDeviceInfo& d) { all.push_back(d); return true; });
    return all;
}

bool FindUsbDevice(const std::wstring& instanceId, UsbDeviceInfo* out)
{
    bool found = false;
    ForEachUsbDevice([&](const UsbDeviceInfo& d) {
        if (_wcsicmp(d.instanceId.c_str(), instanceId.c_str()) != 0) return true;
        *out = d;
        found = true;
        return false;
    });
    return found;
}

BootKeyboardInterface FindBootKeyboard(const uint8_t* cfg, size_t len)
{
    BootKeyboardInterface r;
    int position = -1;
    bool inBootKb = false;
    for (size_t off = 0; off + 2 <= len && cfg[off] > 0; off += cfg[off])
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

bool ReadConfigDescriptorFromHub(const std::wstring& instanceId, std::vector<uint8_t>* out)
{
    DEVINST dev = 0, hub = 0;
    if (CM_Locate_DevNodeW(&dev, (DEVINSTID_W)instanceId.c_str(), CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS) return false;
    if (CM_Get_Parent(&hub, dev, 0) != CR_SUCCESS) return false;
    ULONG port = 0, size = sizeof port;  // for a USB device, the address is its port on the hub
    if (CM_Get_DevNode_Registry_PropertyW(dev, CM_DRP_ADDRESS, nullptr, &port, &size, 0) != CR_SUCCESS) return false;
    wchar_t hubId[MAX_DEVICE_ID_LEN];
    if (CM_Get_Device_IDW(hub, hubId, MAX_DEVICE_ID_LEN, 0) != CR_SUCCESS) return false;

    std::wstring hubPath;
    HDEVINFO set = SetupDiGetClassDevsW(&kUsbHubInterface, hubId, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return false;
    SP_DEVICE_INTERFACE_DATA ifd = { sizeof ifd };
    if (SetupDiEnumDeviceInterfaces(set, nullptr, &kUsbHubInterface, 0, &ifd))
    {
        union { SP_DEVICE_INTERFACE_DETAIL_DATA_W d; uint8_t raw[2048]; } detail;
        detail.d.cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (SetupDiGetDeviceInterfaceDetailW(set, &ifd, &detail.d, sizeof detail, nullptr, nullptr))
            hubPath = detail.d.DevicePath;
    }
    SetupDiDestroyDeviceInfoList(set);
    if (hubPath.empty()) return false;

    HANDLE h = CreateFileW(hubPath.c_str(), GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    // GET_DESCRIPTOR(configuration 0): first the 9-byte header for wTotalLength, then all of it.
    auto request = [&](uint16_t length, std::vector<uint8_t>* data) {
        std::vector<uint8_t> buf(sizeof(USB_DESCRIPTOR_REQUEST) + length);
        auto req = (USB_DESCRIPTOR_REQUEST*)buf.data();
        req->ConnectionIndex = port;
        req->SetupPacket.bmRequest = 0x80;
        req->SetupPacket.bRequest = 6;  // GET_DESCRIPTOR
        req->SetupPacket.wValue = (USB_CONFIGURATION_DESCRIPTOR_TYPE << 8) | 0;
        req->SetupPacket.wIndex = 0;
        req->SetupPacket.wLength = length;
        DWORD got = 0;
        if (!DeviceIoControl(h, IOCTL_USB_GET_DESCRIPTOR_FROM_NODE_CONNECTION, buf.data(), (DWORD)buf.size(),
                             buf.data(), (DWORD)buf.size(), &got, nullptr) || got <= sizeof(USB_DESCRIPTOR_REQUEST))
            return false;
        data->assign(buf.begin() + sizeof(USB_DESCRIPTOR_REQUEST), buf.begin() + got);
        return true;
    };
    std::vector<uint8_t> header;
    bool ok = request(9, &header) && header.size() >= 4;
    if (ok)
    {
        uint16_t total = (uint16_t)(header[2] | header[3] << 8);
        ok = total >= 9 && request(total, out);
    }
    CloseHandle(h);
    return ok;
}

bool HasBootKeyboard(const std::wstring& instanceId)
{
    std::vector<uint8_t> cfg;
    return ReadConfigDescriptorFromHub(instanceId, &cfg) && FindBootKeyboard(cfg.data(), cfg.size()).found;
}

std::vector<UsbDeviceInfo> ListPlayerKeyboards()
{
    std::vector<UsbDeviceInfo> keyboards;
    for (const UsbDeviceInfo& d : ListUsbDevices())
        if (d.OnWinUsb() && HasBootKeyboard(d.instanceId)) keyboards.push_back(d);
    return keyboards;
}

bool UsbKeyboard::Open(const UsbDeviceInfo& device, char* why, size_t whyLen)
{
    Close();
    auto fail = [&](const char* what, DWORD error) {
        _snprintf_s(why, whyLen, _TRUNCATE, "%s (error %lu)", what, error);
        Close();
        return false;
    };

    m_file = CreateFileW(device.path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                         nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, nullptr);
    if (m_file == INVALID_HANDLE_VALUE)
    {
        DWORD e = GetLastError();
        return fail(e == ERROR_ACCESS_DENIED ? "in use by another program" : "cannot open it", e);
    }
    if (!WinUsb_Initialize(m_file, &m_usb)) return fail("WinUsb_Initialize failed", GetLastError());

    uint8_t cfg[1024];
    ULONG len = 0;
    if (!WinUsb_GetDescriptor(m_usb, USB_CONFIGURATION_DESCRIPTOR_TYPE, 0, 0, cfg, sizeof cfg, &len))
        return fail("reading its configuration descriptor failed", GetLastError());
    BootKeyboardInterface kb = FindBootKeyboard(cfg, len);
    if (!kb.found) return fail("it has no boot keyboard interface", 0);
    if (kb.position == 0) m_kb = m_usb;
    else if (!WinUsb_GetAssociatedInterface(m_usb, (UCHAR)(kb.position - 1), &m_kb))
        return fail("opening its keyboard interface failed", GetLastError());
    m_iface = kb.iface;
    m_endpoint = kb.endpoint;
    m_maxPacket = kb.maxPacket < 8 ? 8 : kb.maxPacket;

    if (!HidClassRequest(m_kb, 0x0B /* SET_PROTOCOL */, 0 /* boot */, m_iface))
        return fail("SET_PROTOCOL(boot) failed", GetLastError());
    HidClassRequest(m_kb, 0x0A /* SET_IDLE */, 0, m_iface);  // optional; some devices stall it

    m_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!m_event) return fail("CreateEvent failed", GetLastError());
    why[0] = 0;
    return true;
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
