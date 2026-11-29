// Reads keyboard 2 with the same code the game DLL uses, outside the game, and prints each key
// as the GLFW code Isaac will see. Ctrl+C (on keyboard 1) to quit.
//   key2x-isaac-usbtest.exe [VID:PID]   (default: the device in %APPDATA%\key2x\settings.json)

#include <windows.h>
#include <stdio.h>

#include "keymap.h"
#include "settings.h"
#include "usb_keyboard.h"

int main(int argc, char** argv)
{
    uint16_t vid = 0, pid = 0;
    char why[300];
    unsigned v, p;
    if (argc > 1 && sscanf_s(argv[1], "%4x:%4x", &v, &p) == 2) { vid = (uint16_t)v; pid = (uint16_t)p; }
    else if (!ReadKeyboard2Setting(&vid, &pid, why, sizeof why)) { printf("%s\n", why); return 2; }

    UsbKeyboard kb;
    if (!kb.Open(vid, pid, why, sizeof why)) { printf("cannot open keyboard 2: %s\n", why); return 1; }
    printf("open: %ls, interface %u, endpoint 0x%02X. Press keys on keyboard 2.\n",
           kb.Path(), kb.Interface(), kb.Endpoint());

    BootReportDiff diff;
    uint8_t report[8];
    DWORD error = 0;
    while (kb.Read(report, &error))
        diff.Apply(report, [](uint8_t usage, bool down) {
            printf("usage 0x%02X -> GLFW %3d %s\n", usage, HidUsageToGlfw(usage), down ? "down" : "up");
        });
    printf("read failed: error %lu\n", error);
    return 1;
}
