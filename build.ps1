# Builds everything with the Visual Studio C++ Build Tools:
#   bin\key2isaac.exe          the setup utility (x64); installs the xinput1_4.dll next to it
#   bin\xinput1_4.dll          the game DLL (x86, like the game)
#   bin\tools\usbtest.exe      lists USB devices and reads a player keyboard (x64)
#   bin\tools\offline_test.exe checks the DLL's resources, exports and XInput forwarding, and with a
#                              game exe its offsets (x86): offline_test.exe bin\xinput1_4.dll [isaac-ng.exe]
# bin\key2isaac.exe and bin\xinput1_4.dll sit side by side, as in the release zip.
#
#   powershell -ExecutionPolicy Bypass -File build.ps1
param()
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
$bin = Join-Path $root "bin"
$obj = Join-Path $root "obj"
foreach ($d in "$bin\tools", "$obj\x86", "$obj\x64", "$obj\test", "$obj\usbtest") { New-Item -ItemType Directory -Force $d | Out-Null }

$vcvars = $null
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (Test-Path $vswhere) {
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if ($vs) { $vcvars = Join-Path $vs "VC\Auxiliary\Build\vcvarsall.bat" }
}
if (-not $vcvars -or -not (Test-Path $vcvars)) {
    $vcvars = Get-ChildItem "${env:ProgramFiles(x86)}\Microsoft Visual Studio\*\*\VC\Auxiliary\Build\vcvarsall.bat",
                            "$env:ProgramFiles\Microsoft Visual Studio\*\*\VC\Auxiliary\Build\vcvarsall.bat" -ErrorAction SilentlyContinue |
              Select-Object -First 1 -ExpandProperty FullName
}
if (-not $vcvars) { throw "Visual Studio C++ Build Tools not found (need the x86/x64 C++ toolset)." }

function Run-Build([string]$arch, [string[]]$commands) {
    cmd /c "`"$vcvars`" $arch >nul 2>&1 && $($commands -join ' && ')"
    if ($LASTEXITCODE -ne 0) { throw "build failed ($arch)" }
}

$cflags = "/nologo /std:c++17 /O2 /MT /W4 /EHsc /GS /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN"
$common = "`"$root\common\usb.cpp`""
$dllInfo = "`"$root\common\dll_info.cpp`""
$dllSrc = "`"$root\dll\src\proxy.cpp`" `"$root\dll\src\game.cpp`" `"$root\dll\src\key_state.cpp`" `"$root\dll\src\log.cpp`""

# x86: the game DLL and the offline test
Run-Build "x86" @(
    "rc /nologo /fo `"$obj\x86\dll.res`" `"$root\dll\src\dll.rc`"",
    "cl $cflags /LD /Fo`"$obj\x86\\`" $dllSrc $common `"$obj\x86\dll.res`" /Fe`"$bin\xinput1_4.dll`" /link /DEF:`"$root\dll\src\xinput1_4.def`" setupapi.lib cfgmgr32.lib winusb.lib",
    "cl $cflags /Fo`"$obj\test\\`" `"$root\dll\test\offline_test.cpp`" `"$root\dll\src\game.cpp`" `"$root\dll\src\key_state.cpp`" $dllInfo /Fe`"$bin\tools\offline_test.exe`" /link version.lib"
)

# x64: the setup utility and the USB test tool
$setupSrc = "`"$root\setup\src\main.cpp`" `"$root\setup\src\devices.cpp`" `"$root\setup\src\driver.cpp`" `"$root\setup\src\game_folder.cpp`" $dllInfo"
Run-Build "x64" @(
    "rc /nologo /i `"$root\setup\src`" /i `"$root\assets\branding`" /fo `"$obj\x64\setup.res`" `"$root\setup\src\setup.rc`"",
    "cl $cflags /Fo`"$obj\x64\\`" $setupSrc $common `"$obj\x64\setup.res`" /Fe`"$bin\key2isaac.exe`" /link /SUBSYSTEM:WINDOWS /MANIFEST:NO setupapi.lib cfgmgr32.lib newdev.lib winusb.lib comctl32.lib ole32.lib version.lib advapi32.lib user32.lib gdi32.lib shell32.lib",
    "cl $cflags /Fo`"$obj\usbtest\\`" `"$root\tools\usbtest.cpp`" $common /Fe`"$bin\tools\usbtest.exe`" /link setupapi.lib cfgmgr32.lib winusb.lib"
)
Write-Host "Built bin\key2isaac.exe, bin\xinput1_4.dll, bin\tools\usbtest.exe, bin\tools\offline_test.exe"
