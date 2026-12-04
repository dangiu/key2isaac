# Porting the DLL to a new game build

A game update moves every address, so `xinput1_4.dll` stops touching the game (it logs
"unknown game build" and only forwards XInput). Each value in `KEY2ISAAC_GAME_BUILDS` (`dll/src/game_builds.h`)
has to be found again in the new `isaac-ng.exe`. The class names, the construction sequence and
the shape of the functions rarely change, so each value is found from one of them, not from
the old address. `input-internals.md` describes the v1.9.7 internals these steps rely on.

All addresses below are Ghidra addresses (image base 0x400000); the build list stores
**RVAs = address - 0x400000**, because the exe is ASLR-enabled.

## 0. Tools

- Ghidra 12.2 (needs JDK 25), headless: `<ghidra>\support\analyzeHeadless.bat`.
- Visual Studio Build Tools (x86 toolset) for `dumpbin` and building the DLL.
- The scripts in `re/scripts/` (headless `-scriptPath`).

Never commit the game exe, the Ghidra project (it contains the exe) or decompiled output.

## 1. Import and analyse the new exe

Copy `isaac-ng.exe` out of the game folder, record its SHA-256, then:

```powershell
$env:JAVA_HOME = "<JDK 25>"
analyzeHeadless.bat <project dir> isaac -import isaac-ng-<version>.exe `
    -scriptPath <repo>\re\scripts -preScript NoDiscoveredNoReturn.java
```

`NoDiscoveredNoReturn.java` turns off "Non-Returning Functions - Discovered". Without it Ghidra
marks the game's logger as no-return and cuts every function that logs short, which hides
most of the input code. Analysis takes a long time (tens of minutes).

Then dump the input classes (symbols, vtables, their methods decompiled, log-string users):

```powershell
analyzeHeadless.bat <project dir> isaac -process isaac-ng-<version>.exe -noanalysis -readOnly `
    -scriptPath <repo>\re\scripts -postScript DumpInput.java <out dir>
```

Other scripts, all `-postScript <Script>.java <outFile> <args...>`:
`DumpFuncs` (decompile + callers), `DumpAsm` (disassembly), `DumpVt <vt> <count>` (vtable
entries), `StrRefs <substring...>` (functions using a string), `FindUses <addr...>` (references
plus every `PUSH -0x2`), `FindPushPairs <action...>` (calls pushing -2 and an action number).

## 2. Find each value

| `GameBuild` field | How to find it |
|---|---|
| `timeDateStamp`, `sizeOfImage` | `dumpbin /headers isaac-ng.exe`: "time date stamp", "size of image". |
| `managerVtable`, `keyboardVtable`, `keyboardBaseVtable`, `refCountVtable` | RTTI vftable symbols in `symbols.txt` (DumpInput): `KAGE::Input::Manager::vftable`, `KAGE::Input::InputDeviceKeyboard::vftable`, `KAGE::Input::InputDeviceKeyboardBase::vftable`, `ReferenceCount<KAGE::Input::InputDeviceKeyboard>::vftable`. Take the vftable itself, not the meta pointer 4 bytes before it. |
| `manager` | The static object holding the Manager: the address a static initializer writes `Manager::vftable` to. Cross-check: the hot-plug thread (a loop of "poll; `Sleep(100)`") tests `manager+4 & 2`, and `Manager` vt[1] calls `ManagerBase::Init` with it in ECX. |
| `operatorNew`, `deviceBaseCtor`, `refCountCtor` | In `ManagerBase::Init` (ManagerBase vtable [1]; `Manager` vt[1] calls it first). Sequence: `PUSH 0x798; CALL new` → `MOV ECX,EDI; CALL <base ctor>` → two `PUSH 0x10; CALL new` (list sentinels) → `MOV [EDI+0xc],-2` → `MOV [EDI], InputDeviceKeyboard::vftable` → vt[1] → `PUSH 0x18; CALL new; MOV ECX,EBX; CALL <ReferenceCount ctor>; MOV [EBX], ReferenceCount<...>::vftable`. |
| `window` | The global the keyboard's Initialize asserts on (`window != NULL`, GLFW `input.c`). |
| `keyboardInitialize` | Keyboard vtable [1]: stores two callbacks at `window+0x2a4`/`+0x2a8`, sets flags `|= 0x10`, `memset(this+0x370, 0, 0x417)`, calls the base Initialize. |
| `keyboardUpdate` | Keyboard vtable [30]: copies two 0x15d-byte arrays (`+0x4cd → +0x62a`, `+0x370 → +0x4cd`), computes modifiers from keys 340..347, returns 1. |
| `addDevice` | Manager vtable [27]: lock (`[this+0x14]` vt+0xc), `push_back` of an 8-byte handle, unlock, notify, `RET 0x8`. The gamepad-connect handler (uses `"  Description: %s\n"`) also ends by calling it directly. |

The layout constants at the top of `dll/src/game.cpp` come from the same places. If any of them moved,
update the constant too:

- `kKeyboardSize`: the push before the base ctor.
- `kKeyListeners` / `kCharListeners`: `LEA ESI,[EDI+0x788]` / `+0x790`.
- `kControllerId`: `MOV [EDI+0xc],-2`.
- `kLiveKeys`: the memset in Initialize.
- `kManagerKeyboard`: `LEA ECX,[ESI+0x20]` after the get-device-by-id(-2) call at the end of `ManagerBase::Init`.
- `kVtInitialize`, `kVtUpdate`, `kVtAddDevice`: the vtable slots above.
- `kKeyboardVtableSize`: the entry count in the DumpInput vtable file.

## 3. Add the build and test

1. Add a new `X(...)` line to `KEY2ISAAC_GAME_BUILDS` (keep the old ones: players update at
   different times). The name is what users see, in the setup utility and the release notes.
   Nothing else needs to change: the setup utility reads the list from the DLL.
2. `build.ps1`, then `bin\tools\offline_test.exe bin\xinput1_4.dll <new isaac-ng.exe>`. It
   maps the exe at a random base and checks the RTTI names and vtable slots at every RVA.
3. Install, run the game, read `key2isaac.log` in the game folder: "added keyboard 2", "the
   game is updating keyboard 2 every frame", "keyboard 2 is active" after a key press. Then
   play: menus, joining co-op with Enter, Ctrl to drop.
4. Update `input-internals.md` if anything changed shape.
