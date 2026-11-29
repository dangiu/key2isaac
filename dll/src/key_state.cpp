#include "key_state.h"

#include <windows.h>
#include <string.h>

static SRWLOCK g_lock = SRWLOCK_INIT;
static uint8_t g_held[kGlfwKeyCount];
static uint8_t g_tapped[kGlfwKeyCount];  // went down since the last KeyStateTake

void KeyStateInit()
{
    memset(g_held, 0, sizeof g_held);
    memset(g_tapped, 0, sizeof g_tapped);
}

void KeyStateSet(int key, bool down)
{
    if (key < 0 || key >= kGlfwKeyCount) return;
    AcquireSRWLockExclusive(&g_lock);
    g_held[key] = down;
    if (down) g_tapped[key] = 1;
    ReleaseSRWLockExclusive(&g_lock);
}

void KeyStateReleaseAll()
{
    AcquireSRWLockExclusive(&g_lock);
    memset(g_held, 0, sizeof g_held);
    ReleaseSRWLockExclusive(&g_lock);
}

void KeyStateTake(uint8_t* out)
{
    AcquireSRWLockExclusive(&g_lock);
    for (int k = 0; k < kGlfwKeyCount; k++) out[k] = g_held[k] | g_tapped[k];
    memset(g_tapped, 0, sizeof g_tapped);
    ReleaseSRWLockExclusive(&g_lock);
}
