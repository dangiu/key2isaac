# key2isaac

A second keyboard for local co-op in **The Binding of Isaac: Repentance+**: player 2 plays on
their own USB keyboard, and the game sees it as a real second keyboard. There's no virtual
controller and no extra driver to install, and no program has to run while you play.

The game treats keyboard 2 like its own keyboard: the same bindings, with menu actions bound
separately from gameplay ones, Enter to join co-op, and Ctrl to drop items.

Status: working prototype, for Repentance+ v1.9.7.

## How it works

- `dll/`: `xinput1_4.dll`, dropped into the game folder. The game loads it in place of the
  system XInput DLL, and it forwards all XInput calls to the real one. It also adds a second
  `InputDeviceKeyboard` to the game's input manager, built with the game's own code, and feeds
  it the keys of keyboard 2, read over WinUSB. See `dll/README.md`.
- `re/`: how the game's input system works (`input-internals.md`), how to redo the offsets
  after a game update (`PORTING.md`), and the Ghidra scripts used for both.

Keyboard 2 has to be on Windows' WinUSB driver, so that Windows stops using it as a keyboard.
For now that, and choosing which keyboard is keyboard 2, is done with
[key2x](https://github.com/dangiu/key2x) (`key2x driver install`). The DLL reads the choice from
`%APPDATA%\key2x\settings.json`. A small setup tool in this repo is planned to replace that.

## Building

Visual Studio C++ Build Tools (x86 toolset):

```powershell
powershell -ExecutionPolicy Bypass -File dll\build.ps1           # build
powershell -ExecutionPolicy Bypass -File dll\build.ps1 -Install  # build and copy into the game folder
```

## License

MIT. The repository contains no game code or assets: only addresses and descriptions of how
the game's input code behaves.
