// Keyboard 2's keys, shared between the USB reader thread (writes) and the game's input
// update (reads once per frame).
#pragma once

#include <stdint.h>
#include "keymap.h"

void KeyStateInit();

// Reader thread: a key went down or up.
void KeyStateSet(int glfwKey, bool down);

// Reader thread: the keyboard went away; release everything.
void KeyStateReleaseAll();

// Game thread: writes one byte per GLFW key (1 = down) into out[0..kGlfwKeyCount).
// A key pressed and released since the previous call still reads as down once, so a tap
// shorter than a frame is not lost.
void KeyStateTake(uint8_t* out);
