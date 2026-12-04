# The game DLL (`xinput1_4.dll`)

32-bit, like the game. The setup utility installs it into the game folder. To install by hand,
copy `bin\xinput1_4.dll` next to `isaac-ng.exe`; to uninstall, delete it.

It carries the list of game builds it supports as a resource (built from `src/game_builds.h` by
`src/dll.rc`), next to its version resource. The setup utility reads both without loading the
DLL, to tell the user whether their game is supported and whether the installed DLL is current.

## What it does

1. The game loads XInput by name while it sets up input (`XInput1_4.dll` first), and xinput1_4
   is not a KnownDLL, so the copy in the game folder is loaded. Every XInput call, including the
   undocumented ones loaded by ordinal, is forwarded to the system's `xinput1_4.dll`.
2. A worker thread checks the exe is a build it knows (`src/game_builds.h`): timestamp,
   size, RTTI class names and vtable contents. For anything else it only forwards XInput.
3. It waits for the game's input manager to finish initialising, then every 2 seconds looks for
   player keyboards: USB devices on WinUSB whose configuration descriptor (read through the hub,
   without opening the device) has a boot keyboard interface. Other WinUSB devices are never
   opened.
4. Each player keyboard (up to 3) gets a reader thread. The first time it opens, the DLL builds a
   `KAGE::Input::InputDeviceKeyboard` with the game's own constructor code and adds it to the
   manager, like the game's hot-plug thread adds a gamepad. A keyboard that is unplugged and
   plugged back in gets the same game keyboard back.
5. Every frame, the game updates each device. Our keyboards' update first writes the keys of
   that USB keyboard into the device's key array, then runs the game's own keyboard update.
   Bindings, menus, joining and modifiers are all the game's keyboard code.

It writes `key2isaac.log` next to itself (the game folder): the build check, each keyboard
found, opened and added, the first few keys, and errors.

## Files

- `src/proxy.cpp`: DllMain, XInput forwarding, finding and reading the player keyboards.
- `src/game.cpp`: the game side: build check, building and adding a keyboard device, its update.
- `src/key_state.*`: one keyboard's keys, shared between its reader thread and the game thread.
- `src/xinput1_4.def`: the exports, with the system DLL's ordinals.
- `test/offline_test.cpp`: checks the exports and calls XInput through the DLL, then, given an
  `isaac-ng.exe`, maps it at a random base and runs the build check on it.

Offsets for a new game build: `../re/PORTING.md`.
