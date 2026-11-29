// Isaac's own input system: adds player keyboards to it as extra, native InputDeviceKeyboards.
#pragma once

#include <stddef.h>
#include <stdint.h>

class KeyState;

// true if this is a game build whose input internals we know (and they look as expected).
bool GameIsSupported(char* why, size_t whyLen);

// The same check on an exe image at `base`. running = false for an image mapped for testing,
// whose startup code has not run.
bool CheckGameImage(uintptr_t base, bool running, char* why, size_t whyLen);

// Blocks until the game's input manager has finished initialising (keyboard 1 exists).
bool WaitForInputManager(unsigned timeoutMs);

// Builds a keyboard device the way the game builds its own and adds it to the input manager.
// Every frame its update reads `keys` (which must live forever) instead of GLFW.
// `number` (2, 3, ...) only names it in the log. Returns false if it could not be added.
bool AddGameKeyboard(KeyState* keys, int number);
