#include "game_folder.h"

#include <stdio.h>
#include <string.h>
#include <vector>

#include "../../common/dll_info.h"

namespace {

const wchar_t kGameSubfolder[] = L"steamapps\\common\\The Binding of Isaac Rebirth";
const wchar_t kSettingsKey[] = L"Software\\key2isaac";
const wchar_t kDll[] = L"\\xinput1_4.dll";
const wchar_t kBackup[] = L"\\xinput1_4.dll.key2isaac-backup";

bool Exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

std::wstring RegString(HKEY root, const wchar_t* key, const wchar_t* value)
{
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD size = sizeof buf - sizeof(wchar_t);
    if (RegGetValueW(root, key, value, RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS) return L"";
    return buf;
}

std::wstring Utf8ToWide(const std::string& s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

// Steam's library folders: its own folder plus every "path" in steamapps\libraryfolders.vdf.
std::vector<std::wstring> SteamLibraries()
{
    std::vector<std::wstring> libs;
    std::wstring steam = RegString(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath");
    if (steam.empty()) return libs;
    for (auto& c : steam) if (c == L'/') c = L'\\';
    libs.push_back(steam);

    HANDLE f = CreateFileW((steam + L"\\steamapps\\libraryfolders.vdf").c_str(), GENERIC_READ, FILE_SHARE_READ,
                           nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return libs;
    std::string text(1 << 16, '\0');
    DWORD got = 0;
    ReadFile(f, text.data(), (DWORD)text.size(), &got, nullptr);
    CloseHandle(f);
    text.resize(got);

    // Lines look like:   "path"		"D:\\SteamLibrary"
    for (size_t at = text.find("\"path\""); at != std::string::npos; at = text.find("\"path\"", at + 6))
    {
        size_t open = text.find('"', at + 6);
        if (open == std::string::npos) break;
        std::string value;
        size_t i = open + 1;
        for (; i < text.size() && text[i] != '"'; i++)
        {
            if (text[i] == '\\' && i + 1 < text.size()) i++;  // \\ -> \ (VDF escapes)
            value += text[i];
        }
        if (!value.empty()) libs.push_back(Utf8ToWide(value));
        at = i;
    }
    return libs;
}

std::wstring PackagedDllPath()
{
    wchar_t exe[MAX_PATH * 2] = {};
    DWORD n = GetModuleFileNameW(nullptr, exe, ARRAYSIZE(exe));
    std::wstring folder(exe, n);
    return folder.substr(0, folder.find_last_of(L'\\')) + kDll;
}

// The game build, from isaac-ng.exe's PE header, if the packaged DLL supports it.
std::wstring GameBuildName(const std::wstring& folder, const DllInfo& packaged)
{
    HANDLE f = CreateFileW((folder + L"\\isaac-ng.exe").c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return L"";
    uint8_t head[4096] = {};
    DWORD got = 0;
    ReadFile(f, head, sizeof head, &got, nullptr);
    CloseHandle(f);
    auto dos = (const IMAGE_DOS_HEADER*)head;
    if (got < sizeof(IMAGE_DOS_HEADER) || dos->e_magic != IMAGE_DOS_SIGNATURE ||
        dos->e_lfanew <= 0 || dos->e_lfanew + sizeof(IMAGE_NT_HEADERS32) > got)
        return L"";
    auto nt = (const IMAGE_NT_HEADERS32*)(head + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_I386) return L"";
    const SupportedBuild* b = FindSupportedBuild(packaged, nt->FileHeader.TimeDateStamp, nt->OptionalHeader.SizeOfImage);
    return b ? b->name : L"";
}

bool ReadWholeFile(const std::wstring& path, std::vector<uint8_t>* bytes)
{
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size = {};
    DWORD got = 0;
    bool ok = GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart < (64 << 20);
    if (ok)
    {
        bytes->resize((size_t)size.QuadPart);
        ok = ReadFile(f, bytes->data(), (DWORD)bytes->size(), &got, nullptr) && got == bytes->size();
    }
    CloseHandle(f);
    return ok;
}

// Writes the bytes of the DLL rather than copying the file: CopyFile would also copy its
// Zone.Identifier stream (the "downloaded from the internet" mark it got from the zip).
bool WriteDll(const std::wstring& path, const std::vector<uint8_t>& bytes, std::wstring* message)
{
    std::wstring temp = path + L".new";
    HANDLE f = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) { *message = L"Cannot write to the game folder."; return false; }
    DWORD written = 0;
    BOOL ok = WriteFile(f, bytes.data(), (DWORD)bytes.size(), &written, nullptr) && written == bytes.size();
    CloseHandle(f);
    if (ok && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
    DWORD error = GetLastError();
    DeleteFileW(temp.c_str());
    *message = error == ERROR_ACCESS_DENIED || error == ERROR_SHARING_VIOLATION
        ? L"The DLL in the game folder is in use. Close the game and try again."
        : L"Cannot write the DLL into the game folder.";
    return false;
}

}  // namespace

const wchar_t kPackagedDllMissing[] =
    L"xinput1_4.dll is not next to key2isaac.exe. Extract the whole zip, then run it from there.";

bool IsGameFolder(const std::wstring& folder) { return !folder.empty() && Exists(folder + L"\\isaac-ng.exe"); }

std::wstring FindGameFolder()
{
    std::wstring saved = RegString(HKEY_CURRENT_USER, kSettingsKey, L"GameFolder");
    if (IsGameFolder(saved)) return saved;
    for (const std::wstring& lib : SteamLibraries())
    {
        std::wstring folder = lib + L"\\" + kGameSubfolder;
        if (IsGameFolder(folder)) return folder;
    }
    return L"";
}

void SaveGameFolder(const std::wstring& folder)
{
    RegSetKeyValueW(HKEY_CURRENT_USER, kSettingsKey, L"GameFolder", REG_SZ, folder.c_str(),
                    (DWORD)((folder.size() + 1) * sizeof(wchar_t)));
}

DllInfo PackagedDll() { return ReadDllInfo(PackagedDllPath()); }

GameStatus GetGameStatus(const std::wstring& folder, const DllInfo& packaged)
{
    GameStatus s;
    s.gameFound = IsGameFolder(folder);
    if (!s.gameFound) return s;
    s.gameBuild = GameBuildName(folder, packaged);
    std::wstring dll = folder + kDll;
    if (Exists(dll))
    {
        s.modVersion = ReadDllInfo(dll).version;
        s.modInstalled = !s.modVersion.empty();
        s.otherDllPresent = !s.modInstalled;
    }
    return s;
}

bool InstallMod(const std::wstring& folder, std::wstring* message)
{
    std::wstring source = PackagedDllPath();
    std::vector<uint8_t> bytes;
    if (ReadDllInfo(source).version.empty() || !ReadWholeFile(source, &bytes))
    {
        *message = kPackagedDllMissing;
        return false;
    }
    GameStatus s = GetGameStatus(folder, DllInfo{});
    if (!s.gameFound) { *message = L"isaac-ng.exe is not in that folder."; return false; }
    std::wstring dll = folder + kDll, backup = folder + kBackup;
    if (s.otherDllPresent && !MoveFileExW(dll.c_str(), backup.c_str(), MOVEFILE_REPLACE_EXISTING))
    {
        *message = L"Cannot move the existing xinput1_4.dll aside. Close the game and try again.";
        return false;
    }
    if (!WriteDll(dll, bytes, message))
    {
        if (s.otherDllPresent) MoveFileExW(backup.c_str(), dll.c_str(), 0);
        return false;
    }
    *message = s.otherDllPresent
        ? L"Installed. The xinput1_4.dll that was there is kept as xinput1_4.dll.key2isaac-backup."
        : L"Installed.";
    return true;
}

bool RemoveMod(const std::wstring& folder, std::wstring* message)
{
    GameStatus s = GetGameStatus(folder, DllInfo{});
    std::wstring dll = folder + kDll, backup = folder + kBackup;
    if (!s.modInstalled) { *message = L"key2isaac is not installed in this folder."; return true; }
    if (!DeleteFileW(dll.c_str()))
    {
        *message = L"Cannot delete xinput1_4.dll. Close the game and try again.";
        return false;
    }
    if (Exists(backup) && MoveFileExW(backup.c_str(), dll.c_str(), 0))
        *message = L"Removed, and put back the xinput1_4.dll that was there before.";
    else
        *message = L"Removed.";
    return true;
}
