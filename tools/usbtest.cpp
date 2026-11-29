// Lists the USB devices the way the DLL sees them, then reads the player keyboards with the same
// code the DLL uses and prints each key as the GLFW code Isaac will see.
//   usbtest           list devices, then read the first player keyboard (Ctrl+C to quit)
//   usbtest --list    list only

#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "../common/keymap.h"
#include "../common/usb.h"

int main(int argc, char** argv)
{
    printf("USB devices (driver, boot keyboard according to its hub):\n");
    for (const UsbDeviceInfo& d : ListUsbDevices())
        printf("  %-8ls %-3s %04X:%04X  %ls  [%ls]  %ls\n", d.service.c_str(),
               HasBootKeyboard(d.instanceId) ? "kbd" : "", d.vid, d.pid, d.name.c_str(),
               d.location.c_str(), d.instanceId.c_str());

    auto keyboards = ListPlayerKeyboards();
    printf("\nPlayer keyboards (on WinUSB with a boot keyboard interface): %zu\n", keyboards.size());
    if (argc > 1 && strcmp(argv[1], "--list") == 0) return 0;
    if (keyboards.empty()) return 1;

    UsbKeyboard kb;
    char why[300];
    if (!kb.Open(keyboards[0], why, sizeof why)) { printf("cannot open %ls: %s\n", keyboards[0].name.c_str(), why); return 1; }
    printf("Reading %ls (interface %u, endpoint 0x%02X). Press keys on it; Ctrl+C here to quit.\n",
           keyboards[0].name.c_str(), kb.Interface(), kb.Endpoint());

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
