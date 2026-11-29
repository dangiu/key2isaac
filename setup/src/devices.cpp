#include "devices.h"

#include <cfgmgr32.h>
#include <vector>

namespace {

std::wstring IdOf(DEVINST node)
{
    wchar_t id[MAX_DEVICE_ID_LEN] = {};
    return CM_Get_Device_IDW(node, id, MAX_DEVICE_ID_LEN, 0) == CR_SUCCESS ? id : L"";
}

std::wstring Property(DEVINST node, ULONG prop)
{
    wchar_t buf[512] = {};
    ULONG size = sizeof buf - sizeof(wchar_t);
    return CM_Get_DevNode_Registry_PropertyW(node, prop, nullptr, buf, &size, 0) == CR_SUCCESS ? buf : L"";
}

bool StartsWithI(const std::wstring& s, const wchar_t* prefix)
{
    return _wcsnicmp(s.c_str(), prefix, wcslen(prefix)) == 0;
}

bool ContainsI(std::wstring s, std::wstring part)
{
    for (auto& c : s) c = towupper(c);
    for (auto& c : part) c = towupper(c);
    return s.find(part) != std::wstring::npos;
}

void CollectFunctions(DEVINST node, std::vector<std::wstring>* out, int depth)
{
    if (depth > 8) return;
    DEVINST child;
    if (CM_Get_Child(&child, node, 0) != CR_SUCCESS) return;
    do
    {
        std::wstring cls = Property(child, CM_DRP_CLASS);
        const wchar_t* what = _wcsicmp(cls.c_str(), L"Keyboard") == 0 ? L"keyboard"
                            : _wcsicmp(cls.c_str(), L"Mouse") == 0 ? L"mouse"
                            : _wcsicmp(cls.c_str(), L"MEDIA") == 0 || _wcsicmp(cls.c_str(), L"AudioEndpoint") == 0 ? L"audio"
                            : _wcsicmp(cls.c_str(), L"Camera") == 0 || _wcsicmp(cls.c_str(), L"Image") == 0 ? L"camera"
                            : nullptr;
        if (what)
        {
            bool seen = false;
            for (auto& s : *out) seen |= s == what;
            if (!seen) out->push_back(what);
        }
        CollectFunctions(child, out, depth + 1);
    } while (CM_Get_Sibling(&child, child, 0) == CR_SUCCESS);
}

}  // namespace

bool UsbDeviceOfRawKeyboard(HANDLE rawInputDevice, std::wstring* usbInstanceId, std::wstring* keyboardInstanceId)
{
    wchar_t name[1024];
    UINT chars = 1024;
    if (GetRawInputDeviceInfoW(rawInputDevice, RIDI_DEVICENAME, name, &chars) == (UINT)-1) return false;

    // \\?\HID#VID_046D&PID_C52B&MI_00#8&3a5636e8&0&0000#{884b96c3-...} -> HID\VID_046D&PID_C52B&MI_00\8&3a5636e8&0&0000
    std::wstring id = name;
    if (StartsWithI(id, L"\\\\?\\") || StartsWithI(id, L"\\??\\")) id = id.substr(4);
    size_t guid = id.rfind(L"#{");
    if (guid != std::wstring::npos) id.resize(guid);
    for (auto& c : id) if (c == L'#') c = L'\\';
    *keyboardInstanceId = id;

    DEVINST node;
    if (CM_Locate_DevNodeW(&node, (DEVINSTID_W)id.c_str(), CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS) return false;
    for (int depth = 0; depth < 16; depth++)
    {
        std::wstring nodeId = IdOf(node);
        if (StartsWithI(nodeId, L"USB\\") && !ContainsI(nodeId, L"&MI_"))
        {
            *usbInstanceId = nodeId;
            return true;
        }
        if (CM_Get_Parent(&node, node, 0) != CR_SUCCESS) return false;
    }
    return false;
}

bool IsAtOrBelow(const std::wstring& instanceId, const std::wstring& ancestorId)
{
    DEVINST node;
    if (CM_Locate_DevNodeW(&node, (DEVINSTID_W)instanceId.c_str(), CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS) return false;
    for (int depth = 0; depth < 32; depth++)
    {
        if (_wcsicmp(IdOf(node).c_str(), ancestorId.c_str()) == 0) return true;
        if (CM_Get_Parent(&node, node, 0) != CR_SUCCESS) return false;
    }
    return false;
}

std::wstring DeviceFunctions(const std::wstring& instanceId)
{
    DEVINST node;
    if (CM_Locate_DevNodeW(&node, (DEVINSTID_W)instanceId.c_str(), CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS) return L"";
    std::vector<std::wstring> functions;
    CollectFunctions(node, &functions, 0);
    std::wstring text;
    for (auto& f : functions) text += (text.empty() ? L"" : L", ") + f;
    return text;
}

std::wstring DeviceName(const std::wstring& instanceId)
{
    DEVINST node;
    if (CM_Locate_DevNodeW(&node, (DEVINSTID_W)instanceId.c_str(), CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS) return instanceId;
    std::wstring name = Property(node, CM_DRP_FRIENDLYNAME);
    if (name.empty()) name = Property(node, CM_DRP_DEVICEDESC);
    return name.empty() ? instanceId : name;
}
