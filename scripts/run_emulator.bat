@echo off
setlocal
pushd "%~dp0..\.."
if errorlevel 1 (
    echo Error: failed to resolve MS root folder.
    exit /b 1
)
set "MS_ROOT=%CD%"

set "PROFILE=%~1"
if "%PROFILE%"=="" set "PROFILE=wm65"
if not "%~1"=="" shift

if /i "%PROFILE%"=="wm65" (
    set "ROM=%MS_ROOT%\winceroms\winmobil65.bin"
    set "MEM=128"
    set "VIDEO=240x320x16"
    set "SHARED=%MS_ROOT%\ceaccess\dist\CEAccess-wm5-wm6"
) else if /i "%PROFILE%"=="ppc2003" (
    set "ROM=%MS_ROOT%\winceroms\pocketpc2003.bin"
    set "MEM=64"
    set "VIDEO=240x320x16"
    set "SHARED=%MS_ROOT%\ceaccess\dist\CEAccess-wm2003"
) else if /i "%PROFILE%"=="sp2003" (
    set "ROM=%MS_ROOT%\winceroms\smartphone2003.bin"
    set "MEM=64"
    set "VIDEO=176x220x16"
    set "SHARED=%MS_ROOT%\ceaccess\dist\CEAccess-wm2003"
) else (
    echo Usage: %~nx0 [wm65^|ppc2003^|sp2003] [extra DeviceEmulator args...]
    popd
    exit /b 1
)

if not defined EMU_EXE (
    if exist "%MS_ROOT%\emulator-win\DeviceEmulator\DeviceEmulator.exe" (
        set "EMU_EXE=%MS_ROOT%\emulator-win\DeviceEmulator\DeviceEmulator.exe"
    ) else if exist "%ProgramFiles(x86)%\Microsoft Device Emulator\1.0\DeviceEmulator.exe" (
        set "EMU_EXE=%ProgramFiles(x86)%\Microsoft Device Emulator\1.0\DeviceEmulator.exe"
    ) else if exist "%ProgramFiles%\Microsoft Device Emulator\1.0\DeviceEmulator.exe" (
        set "EMU_EXE=%ProgramFiles%\Microsoft Device Emulator\1.0\DeviceEmulator.exe"
    )
)

if not defined EMU_EXE (
    echo Error: DeviceEmulator.exe not found.
    echo Checked "%MS_ROOT%\emulator-win\DeviceEmulator\DeviceEmulator.exe" and Program Files.
    echo Set EMU_EXE to override.
    popd
    exit /b 1
)
if not exist "%EMU_EXE%" (
    echo Error: EMU_EXE not found: "%EMU_EXE%"
    popd
    exit /b 1
)
if not exist "%ROM%" (
    echo Error: ROM not found: "%ROM%"
    popd
    exit /b 1
)
if not exist "%SHARED%" (
    echo Error: CEAccess bundle not found: "%SHARED%"
    echo Run scripts/package_release.sh first.
    popd
    exit /b 1
)

echo Launching Device Emulator 3.0 (%PROFILE%):
echo   Emulator:     %EMU_EXE%
echo   ROM:          %ROM%
echo   Memory/Video: %MEM% MB, %VIDEO%
echo   Storage Card: %SHARED%

"%EMU_EXE%" "%ROM%" /memsize %MEM% /video %VIDEO% /sharedfolder "%SHARED%" /funckey 193 %1 %2 %3 %4 %5 %6 %7 %8 %9
set "RC=%ERRORLEVEL%"
popd
endlocal & exit /b %RC%
