@echo off
setlocal
pushd "%~dp0"

if not exist "Black_Hole.exe" (
    call "%~dp0build_windows.bat"
    if errorlevel 1 (
        popd
        exit /b 1
    )
)

echo Launching Black_Hole.exe in ALWAYS HIGH-RES mode...
Black_Hole.exe --always-high-res %*
if errorlevel 1 pause
popd
