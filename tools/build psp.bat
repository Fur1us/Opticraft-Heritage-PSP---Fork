@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0\.."
if not defined WSL_DISTRO set "WSL_DISTRO=Ubuntu-24.04"

if /I "%~1"=="clean" (
    echo Cleaning PSP build directory...
    wsl.exe -d "%WSL_DISTRO%" bash -c "cd '$(wslpath '%CD%')' && rm -rf build/psp /tmp/opticraft_psp_build"
    echo Clean complete.
    exit /b 0
)

echo ===================================================
echo   OptiCraft Heritage Edition: PSP Build (WSL)
echo ===================================================

wsl.exe -d "%WSL_DISTRO%" bash -c "cd '$(wslpath '%CD%')' && bash ./tools/build_psp.sh"
if errorlevel 1 (
    echo [ERROR] Build failed!
    exit /b 1
)

echo ===================================================
echo   PSP EBOOT build successful. Test on hardware.
echo ===================================================
