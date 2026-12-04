# Isaac Repentance+ input internals (v1.9.7, isaac-ng.exe sha256 c8337b95…6df9426a)

How it was analysed (Ghidra, scripts in `scripts/`, the no-return pitfall) and how to redo it for a
new build: `PORTING.md`. Addresses are Ghidra addresses (image base 0x400000) for this exact
build; RTTI names are stable across builds.

Credit: [REPENTOGON](https://github.com/TeamREPENTOGON/REPENTOGON)'s function definitions
(libzhl) were used as a map to find where to start looking. Names and offsets taken from them are
marked *(REPENTOGON)*; everything else was found and checked independently in Ghidra. No
REPENTOGON code is used in this project.

## Classes (RTTI)
- `KAGE::Input::ManagerBase` vftable 00ba7274, `KAGE::Input::Manager` vftable 00bc3350.
  - vt[1] (+0x04) `Init` = FUN_00a39950 (creates the keyboard device).
  - vt[10] (+0x28) get device handle by controller id (out, id).
  - vt[27] (+0x6c) `AddDevice(RefHandle)` = FUN_00a3afc0: lock mutex, push_back, unlock, then vt[30] (+0x78) "device added".
  - vt[29] (+0x74) query an action for a controller id through a functor (used by the join loop).
- Global manager instance: static object at **0x00c80068** (first dword = vftable).
  - +0x08/+0x0c/+0x10: `std::vector<RefHandle>` begin/end/cap (8-byte handles {T*, ReferenceCount*}).
  - +0x14: mutex object (vt+0x0c lock(timeout), vt+0x10 unlock).
  - +0x20 (0x00c80088): RefHandle to "the" keyboard; the GLFW key/char callbacks write only into it.
- Device hierarchy: `InputDeviceBase` (vt 00ba70e8) → `InputDeviceKeyboardBase` (vt 00bc0e14) →
  `InputDeviceKeyboard` (vt 00bc68e4, 40 entries). `InputDeviceGamepad` (vt 00ba75cc) and
  `IsaacRepentancePlus::NetInputDevice` (vt 00b9c78c) derive from Base. Handles use
  `ReferenceCount<T>` (0x18 bytes, [5] = T*; ctor FUN_0040de80; release via fn ptr DAT_00ca48d4).

## InputDeviceBase
- ctor FUN_00a37e90. +0x08 flags (ushort), **+0x0c controller id** = global counter DAT_00c9c5f4++
  (keyboard overrides to -2; Init then decrements the counter).
- vt[1] Initialize (Base: FUN_00a38060, allocates per-action arrays at +0xc0/+0xc4).
- vt[3] **config name** ("Keyboard" for keyboards = `<Controller Name>` in inputconfigs.dat; gamepads: +0x378).
- vt[4] user profile.

## InputDeviceKeyboard (size 0x798)
- Built inline in Manager::Init: base ctor, KeyboardBase vtable, two `std::list` sentinels at +0x788
  (key listeners) and +0x790 (char listeners), id = -2, Keyboard vtable, vt[1].
- vt[1] FUN_00a8c710: installs GLFW key/char callbacks (FUN_00a8cd60 / FUN_00a8ce10), flags |= 0x10,
  memset(+0x370, 0, 0x417), then Base Initialize.
- **+0x370: current key state, 349 bytes (GLFW key codes, GLFW 3.4)**; +0x4cd previous; +0x62a the one before.
- vt[30] FUN_00a8c940: per-frame update: shift state arrays, modifiers from the array (340..347),
  release listeners; mouse handling only if flags & 0x20.

## Players / join
- `Entity_Player` controller id at +0x161c; `SetControllerId` FUN_007aee10 *(REPENTOGON names)*.
- PlayerManager global DAT_00c9a5f8 (players vector at +0x1baa8); colours per controller id (FUN_009d0ff0).
- Join loop FUN_009d2780 (called from FUN_007010d0): for **every** device in the manager whose id has
  no player, if action 19 (JOINMULTIPLAYER) triggered → join / character select. Device-type agnostic.
- `SpawnCoPlayer` FUN_009d1830; `GetPlayerSlotFromController` FUN_009d25e0 *(REPENTOGON names)*.
- Default keyboard config: JOIN=Enter(257), MENUCONFIRM=Space/Enter, MENUBACK=Esc, MENU arrows, DROP=LCtrl.

## Manager vtable (00bc3350) and per-frame flow
- vt[1] `Manager::Init` FUN_00a6d580: ManagerBase::Init (keyboard), hot-plug callbacks
  DAT_00c9ed4c = FUN_00a6d7c0 (connect) / DAT_00c9ed54 = FUN_00a6d9c0 (disconnect), then
  FUN_00a8cf60 (loads XInput -> our proxy DLL loads here), then starts the hot-plug thread
  FUN_00a6db40 (FUN_00a8da90 every 100 ms) and sets flags |= 2. Manager+4: bit0 init done, bit1 thread.
- Gamepads are created and AddDevice'd ON THE HOT-PLUG THREAD (FUN_00a8da90 -> FUN_00a6d7c0).
- vt[4] FUN_00a6d730 -> ManagerBase vt[4] FUN_00a39cd0 per frame, under the mutex, per device:
  FUN_00a39090 (shifts state, calls device vt[30] Update; **Update false and id != -2 -> device removed**);
  if device has no slot (flags bit0) and vt[8] (keyboard: any key in +0x4cd) -> first free slot in
  +0x28[DAT_00c9fa70], flags |= 1, notify +0x44 listeners after unlock. Then FUN_00a82340.
  **DAT_00c9fa70 = 4** (copied from DAT_00c9f8d0, hard-coded `MOV [0x00c9f8d0],4` in FUN_00434930
  before options.ini is read). A slot is freed only when its device is removed (RemoveDevice ->
  vt[32] FUN_00a3b580). The join loop walks the device list, not the slots.
- vt[27] AddDevice FUN_00a3afc0: thiscall, RefHandle BY VALUE (8 bytes, RET 8, callee releases it);
  lock, push_back, unlock, vt[30] FUN_00a3b3a0 notifies +0x34 listeners. vt[28] RemoveDevice.
- vt[10] FUN_00a3a570 handle by controller id; vt[9] FUN_00a3a420 handle by index (both lock).
- Conventions: operator new FUN_00a28dd0 cdecl(size) (KAGE allocator FUN_00a84770); sized delete
  FUN_00b1000c. Base ctor FUN_00a37e90 thiscall. ReferenceCount ctor FUN_0040de80 thiscall
  (count 0x10001). Keyboard Initialize vt[1] FUN_00a8c710 thiscall(int) — sets window+0x2a4/0x2a8
  (DAT_00c9fa0c = GLFWwindow*) to the global callbacks, so calling it again is harmless.
  Keyboard Update vt[30] FUN_00a8c940: +0x4cd -> +0x62a, +0x370 (live) -> +0x4cd, returns 1.
  list nodes 0x10 bytes. Dtor FUN_00a8c6e0 deletes 0x798.
- Exe is ASLR (DYNAMIC_BASE): use RVA = address - 0x400000. PE TimeDateStamp 0x6B0775BF, SizeOfImage 0x954000.
- Implementation: `dll/src/game.cpp`, build table `dll/src/game_builds.h`.

## Code that bypasses the device list (in-game test 2026-11-29: restart / exit fail on keyboard 2)
- Functions reading the global keyboard handle 0x00c80088 directly (= keyboard 1 only):
  00932c40, 00932ea0, 00691da0 (raw GLFW keys 259/261/262/263/266/267: text/console editing),
  0099ddc0 (online menu), 008d5540, 0095c9e0, 00424a60 (compares id == -2, action lookups),
  00934350 (raw Esc 256 / Backspace 259), 0095c770, a82340.
- No call pushes both -2 and action 12/15/16 as constants, so restart is not a hard-coded
  "action 16 for id -2" query; likely one of the direct reads above (not confirmed).

## XInput loading
FUN_00a8cf60: LoadLibrary "XInput1_4.dll", then "bin\XInput1_4.dll", "XInput1_3.dll", "bin\XInput1_3.dll".
