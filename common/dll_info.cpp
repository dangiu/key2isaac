#include "dll_info.h"

#include <windows.h>
#include <string.h>

namespace {

std::wstring Utf8ToWide(const char* s, int len)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, len, nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s, len, w.data(), n);
    return w;
}

// FileVersion, or empty if the file is not ours (ProductName is not key2isaac).
std::wstring OurVersion(const std::wstring& path)
{
    DWORD handle = 0, size = GetFileVersionInfoSizeW(path.c_str(), &handle);
    if (!size) return L"";
    std::vector<uint8_t> data(size);
    if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data())) return L"";
    wchar_t* product = nullptr;
    wchar_t* version = nullptr;
    UINT len = 0;
    if (!VerQueryValueW(data.data(), L"\\StringFileInfo\\040904b0\\ProductName", (void**)&product, &len) ||
        wcscmp(product, L"key2isaac") != 0)
        return L"";
    if (!VerQueryValueW(data.data(), L"\\StringFileInfo\\040904b0\\FileVersion", (void**)&version, &len)) return L"?";
    return version;
}

}  // namespace

DllInfo ReadDllInfo(const std::wstring& path)
{
    DllInfo info;
    info.version = OurVersion(path);
    if (info.version.empty()) return info;

    // Mapped for its resources only: nothing in it runs, and a 32-bit DLL maps in a 64-bit process.
    HMODULE dll = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
    if (!dll) return info;
    HRSRC res = FindResourceW(dll, MAKEINTRESOURCEW(KEY2ISAAC_RES_GAME_BUILDS), RT_RCDATA);
    HGLOBAL loaded = res ? LoadResource(dll, res) : nullptr;
    auto p = loaded ? (const uint8_t*)LockResource(loaded) : nullptr;
    const uint8_t* end = p ? p + SizeofResource(dll, res) : nullptr;
    while (p && end - p >= 8)
    {
        SupportedBuild b;
        memcpy(&b.timeDateStamp, p, 4);
        memcpy(&b.sizeOfImage, p + 4, 4);
        if (!b.timeDateStamp) break;
        p += 8;
        auto nul = (const uint8_t*)memchr(p, 0, end - p);
        if (!nul) break;
        b.name = Utf8ToWide((const char*)p, (int)(nul - p));
        info.builds.push_back(b);
        p = nul + 1;
    }
    FreeLibrary(dll);
    return info;
}

const SupportedBuild* FindSupportedBuild(const DllInfo& dll, uint32_t timeDateStamp, uint32_t sizeOfImage)
{
    for (const SupportedBuild& b : dll.builds)
        if (b.timeDateStamp == timeDateStamp && b.sizeOfImage == sizeOfImage) return &b;
    return nullptr;
}

std::wstring SupportedBuildNames(const DllInfo& dll)
{
    std::wstring names;
    for (const SupportedBuild& b : dll.builds) names += (names.empty() ? L"" : L", ") + b.name;
    return names.empty() ? L"no game version" : names;
}
