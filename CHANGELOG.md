# Changelog

## 0.2.0 - 2026-12-02

A simpler setup window.

- The window is now a checklist of the two things playing needs: **1. key2isaac installed in the
  game** and **2. a keyboard for another player**. Each step is green with a check mark when done,
  red with a cross when not.
- **Add a keyboard...** opens a small window that stays on top of everything else. It lists the
  two key presses it waits for (a key on the keyboard for the other player, then one on your main
  keyboard), each turning green when done. It closes only with its Cancel button, clicked with
  the mouse, so a key press can never cancel by mistake.
- A key press now counts when the key is released, so a key held down can no longer answer the
  confirmation that follows.
- When a keyboard has been added, the window says so in big green letters: close the program,
  start Isaac and play (or install key2isaac into the game first, if step 1 is not done yet).
- The list of player keyboards now says what it shows: the keyboards currently on WinUSB.

The game DLL works as in 0.1.0. If you installed 0.1.0, step 1 shows **Update**: click it so the
game has the DLL that matches this version.

## 0.1.0 - 2026-11-29

First release, for The Binding of Isaac: Repentance+ v1.9.7.

- Up to 3 player keyboards next to the main keyboard (Isaac's 4 players), alongside gamepads.
  The game treats each one like its own keyboard: same controls, Enter to join co-op.
- `key2isaac.exe`, the setup utility: puts Windows' own WinUSB driver on a keyboard chosen with a
  key press (only that keyboard, in that USB port), gives keyboards back to Windows, and installs
  or removes the game DLL. It finds the game through Steam.
- `xinput1_4.dll`, the game DLL: forwards XInput to Windows, so gamepads keep working, and reads
  the player keyboards directly. Nothing runs in the background while you play.
