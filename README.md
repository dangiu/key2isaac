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

## Installation

Download `key2isaac-<version>.zip` from the
[releases](https://github.com/dangiu/key2isaac/releases) and extract it: it holds
`key2isaac.exe` and `xinput1_4.dll`, which have to stay together. Each release says which game
versions it works with, and so does `key2isaac.exe` once it has found the game.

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

## Manual installation (advanced)

The same two steps by hand, without running `key2isaac.exe`: copy the DLL yourself, and put WinUSB
on the player keyboard with [Zadig](https://zadig.akeo.ie/).

> **Use a player keyboard of a different model from your main keyboard.** Zadig installs WinUSB
> for a model (its USB ID), not for one keyboard in one port like `key2isaac.exe` does: every
> keyboard of that model takes WinUSB, on every port. If your main keyboard is the same model, it
> stops typing too.

### 1. Copy the DLL into the game

1. From the release zip, take `xinput1_4.dll`.
2. Open the game folder: in Steam, right-click The Binding of Isaac: Rebirth, then
   **Manage → Browse local files**. It is the folder with `isaac-ng.exe` in it.
3. Copy `xinput1_4.dll` there. If an `xinput1_4.dll` is already there (from another mod), rename
   it first so you can put it back later.

To uninstall, delete `xinput1_4.dll` from the game folder.

### 2. Put WinUSB on the player keyboard with Zadig

1. Plug in the player keyboard and start Zadig (it asks for admin rights).
2. In the **Options** menu, tick **List All Devices** and untick
   **Ignore Hubs or Composite Parents**.

   ![Zadig's Options menu: List All Devices ticked, Ignore Hubs or Composite Parents unticked](assets/docs/zadig-options.png)

3. In the device list, choose the player keyboard. Pick the whole device, not one of its
   interfaces: most keyboards show up several times, once as **(Composite Parent)** and once per
   **(Interface N)**. Choose the Composite Parent entry; only a keyboard that is not composite has
   a single entry, and that is the one. If you are not sure which keyboard is which, unplug the
   player keyboard and see which entries disappear from the list, or compare the **USB ID** with
   the one in Device Manager.
4. Left of the arrow is the keyboard's current driver (`usbccgp` for a composite device). Make
   sure the driver right of the arrow is **WinUSB**, and click **Replace Driver**.

   ![Zadig with the player keyboard's Composite Parent selected, WinUSB as the target driver, and Replace Driver](assets/docs/zadig-replace.png)

5. The keyboard stops typing in Windows. Start the game and press Enter on it to join. The game
   folder's `key2isaac.log` says "added keyboard 2" if the DLL found it.

Repeat step 2 for each player keyboard (up to 3).

To give a keyboard back to Windows: in Device Manager, find it under **Universal Serial Bus
devices**, right-click it, **Uninstall device**, tick **Attempt to remove the driver for this
device**, then unplug it and plug it back in. **Give back to Windows** in `key2isaac.exe` does the
same, and also removes Zadig's driver package.

## Known limitations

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

## Code signing policy

Free code signing provided by [SignPath.io](https://about.signpath.io), certificate by
[SignPath Foundation](https://signpath.org).

- Committers and reviewers: [dangiu](https://github.com/dangiu)
- Approvers: [dangiu](https://github.com/dangiu)

Only `key2isaac.exe` and `xinput1_4.dll` are signed, built by GitHub Actions from this repository
when a release is tagged; every signing request is approved by hand. Each release's notes say
whether its files are signed. How it is set up: `.signpath/README.md`.

### Privacy

This program will not transfer any information to other networked systems unless specifically
requested by the user or the person installing or operating it. key2isaac has no network code at
all: the setup utility only works on this computer's devices and the game folder, and the DLL
only reads the player keyboards.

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
