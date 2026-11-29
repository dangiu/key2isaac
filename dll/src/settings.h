// Which USB device is keyboard 2: the one key2x remembers in %APPDATA%\key2x\settings.json
// ("device": { "vidPid": "046D:C52B" }), so it is chosen once, in key2x.
#pragma once

#include <stdint.h>

bool ReadKeyboard2Setting(uint16_t* vid, uint16_t* pid, char* why, size_t whyLen);
