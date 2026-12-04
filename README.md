# key2isaac

![key2isaac](assets/branding/banner.png)

More keyboards for local co-op in **The Binding of Isaac: Repentance+**: you keep your main
keyboard, and each extra player plays on their own USB keyboard, which the game sees as a real
keyboard. There is no virtual controller and nothing else to download: the only driver involved is
WinUSB, which comes with Windows. Nothing runs in the background while you play.

The game treats every player keyboard like the main keyboard: same controls, menu bindings
separate from gameplay ones, Enter to join co-op, Ctrl to drop items. Up to 3 player keyboards
(Isaac has 4 players), alongside gamepads.

Status: working prototype, for Repentance+ v1.9.7.

## Using it

Download `key2isaac-<version>.zip` from the releases and extract it: it holds `key2isaac.exe`
and `xinput1_4.dll`, which have to stay together. Each release says which game versions it works
with, and so does `key2isaac.exe` once it has found the game.

Run `key2isaac.exe` (it asks for admin rights: changing a device's driver needs them). The window
is a checklist of the two steps, each green when done and red when not:

1. **Install into the game.** key2isaac finds the game through Steam (or you choose the folder)
   and copies the `xinput1_4.dll` next to it into the game folder.
2. **Add a keyboard.** A small window stays on top and asks for a key on the keyboard you want to
   give to another player, then a key on your main keyboard (the one you keep for Windows); it
   only closes with its Cancel button, clicked with the mouse. key2isaac then takes that keyboard
   away from Windows: it puts Windows' own WinUSB driver on it, so it stops typing in Windows and
   the game can read it directly. Only that keyboard in that USB port is affected. The same
   keyboard in another port, or another keyboard of the same model, keeps working normally.
3. Play. Press Enter on a player keyboard to join.

**Give back to Windows** makes a keyboard type in Windows again. **Remove from the game** deletes
the DLL. Steam's "verify integrity of game files" does not remove it.

Known limitations:

- If a player keyboard is player 1, pause with **P**: Esc does not pause there.
- Restarting a run (hold R) only works on the main keyboard.

## How it works

- `dll/`: `xinput1_4.dll`. The game loads it in place of the system XInput DLL, and it forwards
  all XInput calls to the real one, so gamepads keep working. It also finds every player
  keyboard (a USB device on WinUSB with a standard keyboard interface), adds one
  `InputDeviceKeyboard` per keyboard to the game's input manager with the game's own code, and
  feeds it that keyboard's keys, read over WinUSB. See `dll/README.md`.
- `setup/`: `key2isaac.exe`, the setup utility (x64, plain Win32). It installs the DLL next to
  it, and learns which game versions that DLL supports from a resource in the DLL, so a DLL
  with new offsets needs no change to the exe.
- `common/`: code both share: listing USB devices, reading a device's descriptors through its
  hub, reading a keyboard over WinUSB, and reading a DLL's version and supported game versions.
- `re/`: how the game's input system works (`input-internals.md`), how to redo the offsets
  after a game update (`PORTING.md`), and the Ghidra scripts used for both.

## Building

Visual Studio C++ Build Tools (x86 and x64 toolsets):

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1
```

This builds `bin\key2isaac.exe` and `bin\xinput1_4.dll` side by side, as in the release zip,
and two test tools in `bin\tools`.

## License

MIT. The repository contains no game code or assets: only addresses and descriptions of how
the game's input code behaves.

## Not affiliated

key2isaac is an unofficial fan project. It is not affiliated with, endorsed by, or sponsored by
Edmund McMillen, Nicalis, or anyone else involved in making The Binding of Isaac. "The Binding
of Isaac" and "Repentance" are trademarks of their respective owners, used here only to say which
game key2isaac works with. All of key2isaac's art is original.

## Thanks

[REPENTOGON](https://github.com/TeamREPENTOGON/REPENTOGON)'s reverse-engineering of the game was a
useful map when finding the game's input code (see `re/input-internals.md`). key2isaac uses none
of its code and does not need it installed.
