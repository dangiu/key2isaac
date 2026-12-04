// What the setup utility knows about a key2isaac game DLL, read from the file without running it
// (the DLL is 32-bit, the setup 64-bit): its version and the game builds it supports.
#pragma once

// RCDATA resource in the DLL listing the game builds it supports. dll.rc builds it from
// dll/src/game_builds.h. One record per build: DWORD timeDateStamp, DWORD sizeOfImage, then the
// name (UTF-8, NUL-terminated); a DWORD 0 ends the list.
#define KEY2ISAAC_RES_GAME_BUILDS 201

#ifndef RC_INVOKED

#include <stdint.h>
#include <string>
#include <vector>

struct SupportedBuild
{
    std::wstring name;  // "Repentance+ v1.9.7"
    uint32_t timeDateStamp, sizeOfImage;
};

struct DllInfo
{
    std::wstring version;                // FileVersion; empty if the file is missing or not key2isaac's
    std::vector<SupportedBuild> builds;  // the game builds it supports
};

DllInfo ReadDllInfo(const std::wstring& path);

// The supported build with this PE timestamp and image size, or nullptr.
const SupportedBuild* FindSupportedBuild(const DllInfo& dll, uint32_t timeDateStamp, uint32_t sizeOfImage);

// "Repentance+ v1.9.7, Repentance+ v1.9.8"
std::wstring SupportedBuildNames(const DllInfo& dll);

#endif  // RC_INVOKED
