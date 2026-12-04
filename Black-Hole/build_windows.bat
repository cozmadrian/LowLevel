@echo off
setlocal
pushd "%~dp0"

where cmake >nul 2>&1
if %errorlevel%==0 (
    echo [Black-Hole Windows] Configuring with CMake...
    cmake -S . -B build-win
    if errorlevel 1 goto :fail

    echo [Black-Hole Windows] Building Release executable...
    cmake --build build-win --config Release --parallel
    if errorlevel 1 goto :fail
    goto :done
)

where g++ >nul 2>&1
if %errorlevel%==0 (
    where gcc >nul 2>&1
    if %errorlevel%==0 (
        echo [Black-Hole Windows] CMake not found, compiling with MinGW g++...
        gcc -O3 -I.\glad\include -c glad\src\glad.c -o glad.o
        if errorlevel 1 goto :fail
        g++ -Wall -Wextra -std=c++17 -O3 -I.\glad\include -I.\include main.cc glad.o -o Black_Hole.exe -lglfw3 -lopengl32 -lgdi32 -luser32 -lshell32 -lm -static-libgcc -static-libstdc++
        if errorlevel 1 goto :fail
        goto :done
    )
)

echo.
echo ERROR: Neither CMake nor MinGW g++ was found in PATH.
echo Install either:
echo   1. CMake + Visual Studio (or Build Tools for Visual Studio)
echo      - CMake automatically downloads and links GLFW 3.4 on first build.
echo   2. MSYS2 MinGW64 / UCRT64 with gcc and glfw3.
goto :fail

:done
echo.
echo Build succeeded: "%cd%\Black_Hole.exe"
if /i "%~1"=="--always-high-res" (
    Black_Hole.exe --always-high-res
) else if /i "%~1"=="--run" (
    Black_Hole.exe
)
echo %cmdcmdline% | find /i "/c" >nul && pause
popd
exit /b 0

:fail
echo.
echo Build failed.
echo %cmdcmdline% | find /i "/c" >nul && pause
popd
exit /b 1
