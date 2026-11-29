// Windows' device tree, for telling which USB device a key press came from.
#pragma once

#include <windows.h>
#include <string>

// The USB device (USB\VID_...\..., the whole device, not an interface) that a Raw Input keyboard
// belongs to. false if the keyboard is not on USB (Bluetooth, PS/2, a virtual keyboard).
bool UsbDeviceOfRawKeyboard(HANDLE rawInputDevice, std::wstring* usbInstanceId, std::wstring* keyboardInstanceId);

// True if instanceId is ancestorId or below it in the device tree.
bool IsAtOrBelow(const std::wstring& instanceId, const std::wstring& ancestorId);

// What Windows currently uses the device for, from the devices below it: "keyboard, mouse", ...
std::wstring DeviceFunctions(const std::wstring& instanceId);

// A readable name for a device instance.
std::wstring DeviceName(const std::wstring& instanceId);
