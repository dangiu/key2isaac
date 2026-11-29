// USB HID keyboard usages (page 0x07) to GLFW 3.4 key codes, the codes Isaac stores key state by
// and writes in inputconfigs.dat. Both are positional (named after the US layout), so the
// mapping does not depend on the keyboard layout chosen in Windows.
#pragma once

#include <stdint.h>

// Number of GLFW key codes Isaac keeps state for (GLFW_KEY_LAST + 1).
constexpr int kGlfwKeyCount = 349;

// The GLFW key code for a HID usage, or -1 if Isaac has no key for it.
// Modifiers are usages 0xE0..0xE7 (the boot report's modifier byte, bit n = 0xE0 + n).
inline int HidUsageToGlfw(uint8_t u)
{
    if (u >= 0x04 && u <= 0x1D) return 65 + (u - 0x04);   // A..Z
    if (u >= 0x1E && u <= 0x26) return 49 + (u - 0x1E);   // 1..9
    if (u >= 0x3A && u <= 0x45) return 290 + (u - 0x3A);  // F1..F12
    if (u >= 0x59 && u <= 0x61) return 321 + (u - 0x59);  // keypad 1..9
    if (u >= 0x68 && u <= 0x73) return 302 + (u - 0x68);  // F13..F24
    switch (u)
    {
    case 0x27: return 48;   // 0
    case 0x28: return 257;  // Enter
    case 0x29: return 256;  // Escape
    case 0x2A: return 259;  // Backspace
    case 0x2B: return 258;  // Tab
    case 0x2C: return 32;   // Space
    case 0x2D: return 45;   // -
    case 0x2E: return 61;   // =
    case 0x2F: return 91;   // [
    case 0x30: return 93;   // ]
    case 0x31: return 92;   // backslash
    case 0x32: return 92;   // non-US # (same scancode as backslash on Windows)
    case 0x33: return 59;   // ;
    case 0x34: return 39;   // '
    case 0x35: return 96;   // `
    case 0x36: return 44;   // ,
    case 0x37: return 46;   // .
    case 0x38: return 47;   // /
    case 0x39: return 280;  // Caps Lock
    case 0x46: return 283;  // Print Screen
    case 0x47: return 281;  // Scroll Lock
    case 0x48: return 284;  // Pause
    case 0x49: return 260;  // Insert
    case 0x4A: return 268;  // Home
    case 0x4B: return 266;  // Page Up
    case 0x4C: return 261;  // Delete
    case 0x4D: return 269;  // End
    case 0x4E: return 267;  // Page Down
    case 0x4F: return 262;  // Right
    case 0x50: return 263;  // Left
    case 0x51: return 264;  // Down
    case 0x52: return 265;  // Up
    case 0x53: return 282;  // Num Lock
    case 0x54: return 331;  // keypad /
    case 0x55: return 332;  // keypad *
    case 0x56: return 333;  // keypad -
    case 0x57: return 334;  // keypad +
    case 0x58: return 335;  // keypad Enter
    case 0x62: return 320;  // keypad 0
    case 0x63: return 330;  // keypad .
    case 0x64: return 162;  // non-US backslash (GLFW_KEY_WORLD_2)
    case 0x65: return 348;  // Menu
    case 0x67: return 336;  // keypad =
    case 0xE0: return 341;  // Left Ctrl
    case 0xE1: return 340;  // Left Shift
    case 0xE2: return 342;  // Left Alt
    case 0xE3: return 343;  // Left Windows
    case 0xE4: return 345;  // Right Ctrl
    case 0xE5: return 344;  // Right Shift
    case 0xE6: return 346;  // Right Alt
    case 0xE7: return 347;  // Right Windows
    default: return -1;
    }
}
