@echo off
setlocal enabledelayedexpansion

:: Check if cl.exe is in path. If not, call vcvars64.bat
where cl.exe >nul 2>nul
if %errorlevel% neq 0 (
    echo [INFO] Setting up Visual Studio Build Environment...
    set "VCVARS_PATH=D:\Instalations\Microsoft Visual Studio\IDE\VC\Auxiliary\Build\vcvars64.bat"
    if exist "!VCVARS_PATH!" (
        call "!VCVARS_PATH!" >nul
    ) else (
        echo [ERROR] Visual Studio vcvars64.bat not found at: !VCVARS_PATH!
        echo [ERROR] Please run this script from a Visual Studio Developer Command Prompt or update VCVARS_PATH in build.bat.
        exit /b 1
    )
)

echo [INFO] Compiling Windows USB Security Key Application...

:: Compile resources
if exist ui\resources.rc (
    echo [INFO] Compiling resource script...
    rc.exe /nologo /fo ui\resources.res ui\resources.rc
    set "RES_FILE=ui\resources.res"
) else (
    set "RES_FILE="
)

:: Build the executable
cl.exe /nologo /EHsc /std:c++17 /W4 /O2 /MT /DUNICODE /D_UNICODE ^
    main.cpp ^
    core\SecurityManager.cpp ^
    core\HardwareQuery.cpp ^
    core\DeviceMonitor.cpp ^
    core\SessionManager.cpp ^
    ui\TrayIcon.cpp ^
    ui\EnrollmentWizard.cpp ^
    !RES_FILE! ^
    /Fe:usbkey.exe ^
    /Fd:usbkey.pdb ^
    /link ^
    bcrypt.lib ^
    crypt32.lib ^
    wtsapi32.lib ^
    advapi32.lib ^
    user32.lib ^
    shell32.lib ^
    gdi32.lib ^
    comctl32.lib ^
    ole32.lib ^
    uuid.lib

if %errorlevel% equ 0 (
    echo [SUCCESS] Build succeeded! usbkey.exe created.
) else (
    echo [ERROR] Build failed!
    exit /b %errorlevel%
)
