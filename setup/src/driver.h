// Takes a USB device away from Windows (puts Windows' own WinUSB driver on it) and gives it back.
//
// Like Device Manager -> Update driver -> Let me pick -> Universal Serial Bus devices -> WinUsb
// Device: only that one device instance changes. Nothing is added to the driver store, so other
// devices of the same model keep their driver, and the same device on another USB port is a new
// instance that types normally. (Zadig instead installs a package for the VID:PID, which applies
// to every device of that model on every port.) Needs admin rights.
#pragma once

#include <string>

// On success, message says what happened; on failure, why. Nothing changes on failure.
bool InstallWinUsb(const std::wstring& instanceId, std::wstring* message);

// Uninstalls the device node and rescans, so Windows gives it its normal driver again. A WinUSB
// package from Zadig (oemNN.inf) is deleted too, or Windows would pick it again.
bool RestoreDriver(const std::wstring& instanceId, std::wstring* message);
