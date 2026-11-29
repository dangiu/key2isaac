// One player keyboard's keys, shared between its USB reader thread (writes) and the game's input
// update (reads once per frame).
#pragma once

#include <windows.h>
#include <stdint.h>

#include "../../common/keymap.h"

class KeyState
{
public:
    // Reader thread: a key went down or up.
    void Set(int glfwKey, bool down);

    // Reader thread: the keyboard went away; release everything.
    void ReleaseAll();

    // Game thread: writes one byte per GLFW key (1 = down) into out[0..kGlfwKeyCount). A key
    // pressed and released since the previous call still reads as down once, so a tap shorter
    // than a frame is not lost.
    void Take(uint8_t* out);

private:
    SRWLOCK m_lock = SRWLOCK_INIT;
    uint8_t m_held[kGlfwKeyCount] = {};
    uint8_t m_tapped[kGlfwKeyCount] = {};  // went down since the last Take
};
