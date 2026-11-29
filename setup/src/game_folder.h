// The Isaac folder, and the key2isaac DLL in it.
#pragma once

#include <windows.h>
#include <string>

// The game folder: the one chosen before (saved), else found through Steam's libraries.
// Empty if not found.
std::wstring FindGameFolder();

// Remembers a folder the user picked.
void SaveGameFolder(const std::wstring& folder);

bool IsGameFolder(const std::wstring& folder);

struct GameStatus
{
    bool gameFound = false;
    std::wstring gameBuild;        // "Repentance+ v1.9.7", or empty if this build is unknown
    bool modInstalled = false;     // our xinput1_4.dll is there
    std::wstring modVersion;       // its version
    bool otherDllPresent = false;  // an xinput1_4.dll that is not ours (another mod?)
};
GameStatus GetGameStatus(const std::wstring& folder);

// Writes the DLL this utility carries into the folder. An xinput1_4.dll that is not ours is
// kept as xinput1_4.dll.key2isaac-backup and put back by RemoveMod.
bool InstallMod(const std::wstring& folder, std::wstring* message);
bool RemoveMod(const std::wstring& folder, std::wstring* message);
