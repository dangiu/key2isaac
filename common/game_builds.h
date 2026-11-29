// The game builds the DLL knows. One entry per isaac-ng.exe build; re/PORTING.md says how to fill
// in a new one. Shared with the setup utility, which tells the user whether their game is supported.
#pragma once

#include <stdint.h>

struct GameBuild
{
    const char* name;
    uint32_t timeDateStamp, sizeOfImage;  // PE header: identifies the build
    // RVAs (Ghidra address - 0x400000; the exe is ASLR-enabled)
    uint32_t manager;             // KAGE::Input::Manager, a static object
    uint32_t managerVtable;
    uint32_t keyboardVtable;      // KAGE::Input::InputDeviceKeyboard
    uint32_t keyboardBaseVtable;  // KAGE::Input::InputDeviceKeyboardBase
    uint32_t refCountVtable;      // ReferenceCount<KAGE::Input::InputDeviceKeyboard>
    uint32_t operatorNew;         // void* __cdecl (size_t)
    uint32_t deviceBaseCtor;      // InputDeviceBase::InputDeviceBase, __thiscall
    uint32_t refCountCtor;        // ReferenceCountBase ctor, __thiscall
    uint32_t window;              // GLFWwindow* (keyboard Initialize asserts it is set)
    uint32_t keyboardInitialize;  // expected keyboard vtable[1]
    uint32_t keyboardUpdate;      // expected keyboard vtable[30]
    uint32_t addDevice;           // expected manager vtable[27]
};

inline constexpr GameBuild kGameBuilds[] = {
    { "Repentance+ v1.9.7", 0x6B0775BF, 0x954000,
      0x880068, 0x7C3350, 0x7C68E4, 0x7C0E14, 0x7A7258,
      0x628DD0, 0x637E90, 0x00DE80, 0x89FA0C,
      0x68C710, 0x68C940, 0x63AFC0 },
};

inline const GameBuild* FindGameBuild(uint32_t timeDateStamp, uint32_t sizeOfImage)
{
    for (const GameBuild& b : kGameBuilds)
        if (b.timeDateStamp == timeDateStamp && b.sizeOfImage == sizeOfImage) return &b;
    return nullptr;
}
