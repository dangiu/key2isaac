# Builds the 32-bit game DLL (bin\xinput1_4.dll), the USB test tool (bin\key2x-isaac-usbtest.exe)
# and the offline test (bin\offline_test.exe, run: offline_test.exe <isaac-ng.exe> bin\xinput1_4.dll)
# with the Visual Studio C++ Build Tools (x86 toolset).
#   .\build.ps1            build
#   .\build.ps1 -Install   build, then copy xinput1_4.dll into the Isaac folder
param(
    [switch]$Install,
    [string]$GameDir = "D:\SteamLibrary\steamapps\common\The Binding of Isaac Rebirth"
)
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
$src = Join-Path $root "src"
$bin = Join-Path $root "bin"
$obj = Join-Path $root "obj"
New-Item -ItemType Directory -Force $bin, $obj | Out-Null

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

$cflags = "/nologo /std:c++17 /O2 /MT /W4 /EHsc /GS /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /Fo`"$obj\\`""
$common = "`"$src\log.cpp`" `"$src\key_state.cpp`" `"$src\usb_keyboard.cpp`" `"$src\settings.cpp`""
$libs = "setupapi.lib winusb.lib shell32.lib"
$dll = "cl $cflags /LD `"$src\proxy.cpp`" `"$src\game.cpp`" $common /Fe`"$bin\xinput1_4.dll`" /link /DEF:`"$src\xinput1_4.def`" $libs"
$exe = "cl $cflags `"$src\usbtest.cpp`" `"$src\usb_keyboard.cpp`" `"$src\settings.cpp`" /Fe`"$bin\key2x-isaac-usbtest.exe`" /link $libs"
$test = "cl $cflags `"$root\test\offline_test.cpp`" `"$src\game.cpp`" `"$src\key_state.cpp`" /Fe`"$bin\offline_test.exe`""

cmd /c "`"$vcvars`" x86 >nul 2>&1 && $dll && $exe && $test"
if ($LASTEXITCODE -ne 0) { throw "build failed" }
Write-Host "Built $bin\xinput1_4.dll and $bin\key2x-isaac-usbtest.exe"

if ($Install) {
    if (-not (Test-Path (Join-Path $GameDir "isaac-ng.exe"))) { throw "isaac-ng.exe not found in $GameDir" }
    Copy-Item (Join-Path $bin "xinput1_4.dll") $GameDir -Force
    Write-Host "Installed into $GameDir (remove xinput1_4.dll there to uninstall)"
}
