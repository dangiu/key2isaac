# key2x for The Binding of Isaac: Repentance+ (experiment)

Keyboard 2 becomes a second **native keyboard** inside the game, with no other program
running and no virtual pad (no ViGEmBus). The game treats it exactly like its own keyboard:

- it uses the game's keyboard bindings (`inputconfigs.dat`, controller "Keyboard"), so menus
  use the menu bindings (arrows, Space/Enter, Esc) and gameplay uses the gameplay ones;
- Enter (JOINMULTIPLAYER) joins co-op; Ctrl drops items, as on keyboard 1.

## How it works

`xinput1_4.dll` in the game folder is loaded by the game instead of the system one, because the
game loads XInput by name while it sets up input. It forwards every XInput call to the real DLL,
then:

1. checks the exe is a build it knows: timestamp, size, RTTI class names and vtable contents
   (anything else: it does nothing but forward XInput);
2. waits for the game's input manager to finish initialising;
3. builds a second `KAGE::Input::InputDeviceKeyboard` with the game's own constructor code and
   adds it to the manager, like the game's hot-plug thread adds a gamepad;
4. reads keyboard 2 over WinUSB (the driver `key2x driver install` puts on it) and, every frame,
   writes its keys into the device's key array just before the game's own keyboard update reads it.

Keyboard 2 is the device saved in `%APPDATA%\key2x\settings.json` (choose it once in key2x).
Offsets are for Repentance+ v1.9.7 only (`src/game.cpp`, `kBuilds`); the reverse-engineering
notes they come from are in `../re/` (`input-internals.md`; `PORTING.md` for a new game build).

## Known limitations

A few game features read keyboard 1 directly instead of asking each device, so they ignore
keyboard 2:

- **Esc does not pause when keyboard 2 is player 1.** Only player 1 can pause, and Esc also needs
  keyboard 1. Keyboard 1's Esc does nothing either, since it now belongs to player 2. **Pause with
  P on keyboard 2 instead** (the game's other pause key). Then exit from the pause menu as usual.
- **Restart (hold R) only works on keyboard 1**, whoever is player 1.

## Build, install, uninstall

Needs the Visual Studio C++ Build Tools (x86 toolset).

```powershell
.\build.ps1             # bin\xinput1_4.dll, bin\key2x-isaac-usbtest.exe, bin\offline_test.exe
.\build.ps1 -Install    # also copies xinput1_4.dll into the Isaac folder
```

To uninstall, delete `xinput1_4.dll` from the game folder.

The DLL writes `key2x-isaac.log` next to itself (the game folder).

## Testing

1. `bin\offline_test.exe <path to isaac-ng.exe> bin\xinput1_4.dll` checks the offsets against the
   exe and the XInput forwarding (no game needed).
2. Put keyboard 2 on WinUSB (`key2x driver install`), close key2x, then run
   `bin\key2x-isaac-usbtest.exe`: keys pressed on keyboard 2 print as the GLFW codes Isaac uses.
3. Install, start the game, check `key2x-isaac.log`: "added keyboard 2", "updating keyboard 2
   every frame", and, after a key press on keyboard 2, "keyboard 2 is active".

key2x itself must not be running while playing: only one program can have keyboard 2 open.
