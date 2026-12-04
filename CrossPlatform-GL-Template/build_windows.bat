@echo off
setlocal
pushd "%~dp0"

where cmake >nul 2>&1
if %errorlevel%==0 (
    cmake -S . -B build-win
    if errorlevel 1 goto :fail
    cmake --build build-win --config Release --parallel
    if errorlevel 1 goto :fail
    goto :done
)

where g++ >nul 2>&1
if %errorlevel%==0 (
    where gcc >nul 2>&1
    if %errorlevel%==0 (
        gcc -O3 -I.\glad\include -c glad\src\glad.c -o glad.o
        if errorlevel 1 goto :fail
        g++ -Wall -Wextra -std=c++17 -O3 -I.\glad\include -I.\include platform\main.cc glad.o -o CrossPlatformApp.exe -lglfw3 -lopengl32 -lgdi32 -luser32 -lshell32 -lm -static-libgcc -static-libstdc++
        if errorlevel 1 goto :fail
        goto :done
    )
)

echo ERROR: Install CMake + Visual Studio Build Tools, or MSYS2 MinGW64 with glfw3.
goto :fail

:done
echo Build succeeded: "%cd%\CrossPlatformApp.exe"
if /i "%~1"=="--run" CrossPlatformApp.exe
echo %cmdcmdline% | find /i "/c" >nul && pause
popd
exit /b 0

:fail
echo Build failed.
echo %cmdcmdline% | find /i "/c" >nul && pause
popd
exit /b 1
