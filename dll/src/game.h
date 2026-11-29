// Isaac's own input system: adds keyboard 2 to it as a second, native InputDeviceKeyboard.
#pragma once

#include <stddef.h>
#include <stdint.h>

// true if this is a game build whose input internals we know (and they look as expected).
bool GameIsSupported(char* why, size_t whyLen);

// The same check on an exe image at `base`. running = false for an image mapped for testing,
// whose startup code has not run.
bool CheckGameImage(uintptr_t base, bool running, char* why, size_t whyLen);

// Blocks until the game's input manager has finished initialising (keyboard 1 exists).
bool WaitForInputManager(unsigned timeoutMs);

// Builds a second keyboard device the way the game builds its own, and adds it to the input
// manager. Its per-frame update reads key_state.h instead of GLFW.
bool AddKeyboard2();
