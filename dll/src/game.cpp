// Everything here mirrors what the game itself does; see the reverse-engineering notes
// (re/input-internals.md, re/PORTING.md) for where each offset comes from.
//
// How the game builds its keyboard (KAGE::Input::ManagerBase::Init, 0x00a39950):
//   dev = new(0x798); InputDeviceBase::InputDeviceBase(dev); dev->vtable = KeyboardBase;
//   two empty std::list (key / char listeners) at +0x788 / +0x790; id = -2;
//   dev->vtable = InputDeviceKeyboard; dev->Initialize(0);
//   manager->AddDevice(RefHandle{dev, new ReferenceCount<InputDeviceKeyboard>(dev)});
// Gamepads are built the same way and added from the game's hot-plug thread, so adding a
// device from a thread other than the main one is something the game already does.
//
// Every frame the manager (under its mutex) calls each device's Update (vtable slot 30).
// The keyboard's Update copies its live key array (+0x370, one byte per GLFW key, written by
// the GLFW key callback) into the frame arrays the bindings read. Keyboard 2 gets a copy of
// the keyboard vtable whose Update first fills +0x370 from key_state, then calls the original.
// Everything else (bindings from inputconfigs.dat "Keyboard", menus, joining co-op with
// JOINMULTIPLAYER, Ctrl/Shift) is the game's own keyboard code.

#include "game.h"

#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "key_state.h"
#include "log.h"

namespace {

// Addresses are RVAs (Ghidra address - 0x400000): the exe is ASLR-enabled.
struct Build
{
    const char* name;
    DWORD timeDateStamp, sizeOfImage;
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

const Build kBuilds[] = {
    { "Repentance+ v1.9.7", 0x6B0775BF, 0x954000,
      0x880068, 0x7C3350, 0x7C68E4, 0x7C0E14, 0x7A7258,
      0x628DD0, 0x637E90, 0x00DE80, 0x89FA0C,
      0x68C710, 0x68C940, 0x63AFC0 },
};

// InputDeviceBase / InputDeviceKeyboard layout
constexpr size_t kKeyboardSize = 0x798;
constexpr size_t kFlags = 0x08;           // uint16; bit 0 = has a slot (became active)
constexpr size_t kControllerId = 0x0C;
constexpr size_t kLiveKeys = 0x370;       // uint8[349], indexed by GLFW key code
constexpr size_t kKeyListeners = 0x788;   // std::list {head node, size}
constexpr size_t kCharListeners = 0x790;
constexpr size_t kListNodeSize = 0x10;
constexpr int kVtInitialize = 1;
constexpr int kVtUpdate = 30;
constexpr int kKeyboardVtableSize = 40;

// Manager layout
constexpr size_t kManagerFlags = 0x04;    // bit 0 = Init done, bit 1 = hot-plug thread running
constexpr size_t kManagerKeyboard = 0x20; // RefHandle to keyboard 1 (the GLFW one)
constexpr int kVtAddDevice = 27;
constexpr size_t kRefCountSize = 0x18;
constexpr int kRefCountObject = 5;        // ReferenceCount<T>: T* at [5]

struct RefHandle { void* object; void* counter; };

typedef void* (__cdecl* NewFn)(size_t);
typedef void* (__thiscall* CtorFn)(void* self);
typedef uint32_t (__thiscall* InitializeFn)(void* self, int arg);
typedef uint32_t (__thiscall* UpdateFn)(void* self);
typedef void (__thiscall* AddDeviceFn)(void* manager, RefHandle device);

const Build* g_build;
uintptr_t g_base;
size_t g_imageSize;

uintptr_t g_vtable[1 + kKeyboardVtableSize];  // [0] = RTTI complete object locator
UpdateFn g_originalUpdate;
uint8_t* g_device;
int g_deviceId;
bool g_seenUpdate;
uint16_t g_lastSlotFlag;

template <class T> T At(uint32_t rva) { return (T)(g_base + rva); }

bool InImage(uintptr_t p, size_t n) { return p >= g_base && p + n <= g_base + g_imageSize; }

// The MSVC RTTI name of a vtable's class (vtable[-1] -> locator; locator+12 -> type
// descriptor; descriptor+8 -> ".?AV...@@"), or "" if the pointers lead outside the exe.
const char* RttiName(uintptr_t vtable)
{
    if (!InImage(vtable - 4, 4)) return "";
    uintptr_t col = *(uintptr_t*)(vtable - 4);
    if (!InImage(col, 16)) return "";
    uintptr_t td = *(uintptr_t*)(col + 12);
    if (!InImage(td, 8 + 64)) return "";
    return (const char*)(td + 8);
}

uint32_t __fastcall Keyboard2Update(uint8_t* self, void* /*edx*/)
{
    KeyStateTake(self + kLiveKeys);
    uint32_t result = g_originalUpdate(self);

    if (!g_seenUpdate)
    {
        g_seenUpdate = true;
        Log("game: the game is updating keyboard 2 every frame");
    }
    uint16_t slot = *(uint16_t*)(self + kFlags) & 1;
    if (slot != g_lastSlotFlag)
    {
        g_lastSlotFlag = slot;
        Log(slot ? "game: keyboard 2 is active (a key was pressed; it has an input slot)"
                 : "game: keyboard 2 lost its input slot");
    }
    return result;
}

}  // namespace

bool GameIsSupported(char* why, size_t whyLen)
{
    return CheckGameImage((uintptr_t)GetModuleHandleW(nullptr), true, why, whyLen);
}

bool CheckGameImage(uintptr_t base, bool running, char* why, size_t whyLen)
{
    g_base = base;
    g_build = nullptr;
    auto dos = (const IMAGE_DOS_HEADER*)base;
    auto nt = (const IMAGE_NT_HEADERS32*)(g_base + dos->e_lfanew);
    g_imageSize = nt->OptionalHeader.SizeOfImage;

    for (const Build& b : kBuilds)
        if (b.timeDateStamp == nt->FileHeader.TimeDateStamp && b.sizeOfImage == g_imageSize)
            g_build = &b;
    if (!g_build)
    {
        _snprintf_s(why, whyLen, _TRUNCATE,
                    "unknown game build (timestamp 0x%08lX, image size 0x%lX); a game update needs new offsets",
                    nt->FileHeader.TimeDateStamp, (unsigned long)g_imageSize);
        return false;
    }

    // The build matches; still check that the addresses are what we think they are.
    struct { uint32_t vtable; const char* rtti; } classes[] = {
        { g_build->managerVtable, ".?AVManager@Input@KAGE@@" },
        { g_build->keyboardVtable, ".?AVInputDeviceKeyboard@Input@KAGE@@" },
        { g_build->keyboardBaseVtable, ".?AVInputDeviceKeyboardBase@Input@KAGE@@" },
        { g_build->refCountVtable, ".?AV?$ReferenceCount@VInputDeviceKeyboard@Input@KAGE@@@@" },
    };
    for (auto& c : classes)
        if (strcmp(RttiName(g_base + c.vtable), c.rtti) != 0)
        {
            _snprintf_s(why, whyLen, _TRUNCATE, "vtable at RVA 0x%X is not %s", c.vtable, c.rtti);
            return false;
        }
    auto kbVt = At<uintptr_t*>(g_build->keyboardVtable);
    auto mgrVt = At<uintptr_t*>(g_build->managerVtable);
    if (kbVt[kVtInitialize] != g_base + g_build->keyboardInitialize ||
        kbVt[kVtUpdate] != g_base + g_build->keyboardUpdate ||
        mgrVt[kVtAddDevice] != g_base + g_build->addDevice)
    {
        _snprintf_s(why, whyLen, _TRUNCATE, "the input vtables do not hold the expected methods");
        return false;
    }
    // The manager is a static object: its vtable pointer is set by the game's startup code.
    if (running && *At<uintptr_t*>(g_build->manager) != g_base + g_build->managerVtable)
    {
        _snprintf_s(why, whyLen, _TRUNCATE, "no input manager at RVA 0x%X", g_build->manager);
        return false;
    }
    _snprintf_s(why, whyLen, _TRUNCATE, "%s", g_build->name);
    return true;
}

bool WaitForInputManager(unsigned timeoutMs)
{
    uint8_t* manager = At<uint8_t*>(g_build->manager);
    for (unsigned waited = 0; waited < timeoutMs; waited += 50)
    {
        uint32_t flags = *(volatile uint32_t*)(manager + kManagerFlags);
        void* keyboard1 = *(void* volatile*)(manager + kManagerKeyboard);
        void* window = *At<void* volatile*>(g_build->window);
        if ((flags & 3) == 3 && keyboard1 && window)
        {
            if (*(uintptr_t*)keyboard1 != g_base + g_build->keyboardVtable)
            {
                Log("game: keyboard 1 is not an InputDeviceKeyboard; giving up");
                return false;
            }
            return true;
        }
        Sleep(50);
    }
    Log("game: the input manager did not finish initialising within %u ms", timeoutMs);
    return false;
}

bool AddKeyboard2()
{
    auto opNew = At<NewFn>(g_build->operatorNew);
    auto baseCtor = At<CtorFn>(g_build->deviceBaseCtor);
    auto refCountCtor = At<CtorFn>(g_build->refCountCtor);
    auto keyboardVtable = At<uintptr_t*>(g_build->keyboardVtable);

    // The device, built exactly like keyboard 1, with the game's allocator (the game frees it).
    auto dev = (uint8_t*)opNew(kKeyboardSize);
    if (!dev) { Log("game: out of memory"); return false; }
    baseCtor(dev);
    *(uintptr_t*)dev = g_base + g_build->keyboardBaseVtable;
    const size_t lists[] = { kKeyListeners, kCharListeners };
    for (size_t list : lists)
    {
        auto head = (void**)opNew(kListNodeSize);
        head[0] = head;  // an empty std::list: the sentinel links to itself
        head[1] = head;
        *(void***)(dev + list) = head;
        *(uint32_t*)(dev + list + 4) = 0;
    }

    // Our copy of the keyboard vtable keeps the RTTI locator, so dynamic_cast<InputDeviceKeyboard*>
    // still works; only Update differs. The DLL is pinned, so the copy outlives the device.
    memcpy(g_vtable, keyboardVtable - 1, sizeof g_vtable);
    g_originalUpdate = (UpdateFn)keyboardVtable[kVtUpdate];
    g_vtable[1 + kVtUpdate] = (uintptr_t)&Keyboard2Update;
    *(uintptr_t**)dev = &g_vtable[1];

    // The keyboard's own Initialize: re-sets the (global) GLFW callbacks to what they already
    // are, clears the key arrays, allocates the per-action state.
    ((InitializeFn)keyboardVtable[kVtInitialize])(dev, 0);
    g_device = dev;
    g_deviceId = *(int*)(dev + kControllerId);

    auto counter = (void**)opNew(kRefCountSize);
    if (!counter) { Log("game: out of memory"); return false; }
    refCountCtor(counter);
    counter[0] = (void*)(g_base + g_build->refCountVtable);
    counter[kRefCountObject] = dev;

    // AddDevice takes the handle by value and releases it; the manager's list keeps the device.
    void* manager = At<void*>(g_build->manager);
    auto addDevice = (AddDeviceFn)(*(uintptr_t**)manager)[kVtAddDevice];
    addDevice(manager, RefHandle{ dev, counter });

    Log("game: added keyboard 2 to the input manager (controller id %d, device %p)", g_deviceId, dev);
    return true;
}
