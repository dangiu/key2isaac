#include "key_state.h"

#include <string.h>

void KeyState::Set(int key, bool down)
{
    if (key < 0 || key >= kGlfwKeyCount) return;
    AcquireSRWLockExclusive(&m_lock);
    m_held[key] = down;
    if (down) m_tapped[key] = 1;
    ReleaseSRWLockExclusive(&m_lock);
}

void KeyState::ReleaseAll()
{
    AcquireSRWLockExclusive(&m_lock);
    memset(m_held, 0, sizeof m_held);
    ReleaseSRWLockExclusive(&m_lock);
}

void KeyState::Take(uint8_t* out)
{
    AcquireSRWLockExclusive(&m_lock);
    for (int k = 0; k < kGlfwKeyCount; k++) out[k] = m_held[k] | m_tapped[k];
    memset(m_tapped, 0, sizeof m_tapped);
    ReleaseSRWLockExclusive(&m_lock);
}
