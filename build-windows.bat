@echo off
REM ============================================================
REM  LyricScribe - Windows build script (CUDA only)
REM  Needs: Visual Studio 2022 with "Desktop development with C++",
REM  Git, and the NVIDIA CUDA Toolkit. CMake is used from VS if it is
REM  not on your PATH. First build compiles whisper.cpp + CUDA kernels
REM  and takes a while.
REM ============================================================
setlocal enabledelayedexpansion
cd /d "%~dp0"

echo.
echo === LyricScribe Windows build ===
echo.

set "CMAKE=cmake"
where cmake >nul 2>nul
if errorlevel 1 (
    set "VSCMAKE=%ProgramFiles%\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    if exist "!VSCMAKE!" (
        set "CMAKE=!VSCMAKE!"
        echo Using CMake bundled with Visual Studio.
    ) else (
        echo [ERROR] CMake was not found. Install it from https://cmake.org/download/
        echo   and tick "Add CMake to PATH".
        pause
        exit /b 1
    )
)

where git >nul 2>nul
if errorlevel 1 (
    echo [ERROR] Git is required to fetch whisper.cpp.
    echo   Install from https://git-scm.com/download/win
    pause
    exit /b 1
)

REM --- CUDA is mandatory for this plugin ---
if not defined CUDA_PATH (
    if not exist "%ProgramFiles%\NVIDIA GPU Computing Toolkit\CUDA" (
        echo [ERROR] LyricScribe is a CUDA-only build and no CUDA Toolkit was found.
        echo   Install it with:  winget install --id Nvidia.CUDA --exact
        pause
        exit /b 1
    )
    echo [WARN] CUDA_PATH is not set in this shell. If configure fails with
    echo        "The CUDA Toolkit directory is empty", close this window and
    echo        run the script again from a fresh one.
)

echo Configuring (Visual Studio 2022, x64)...
"%CMAKE%" -B build -G "Visual Studio 17 2022" -A x64
if errorlevel 1 (
    echo.
    echo [ERROR] Configure failed. Most often this means the C++ workload is
    echo   missing - add "Desktop development with C++" in the VS Installer.
    pause
    exit /b 1
)

echo.
echo Building (Release) - the first run compiles whisper.cpp, so go make coffee...
"%CMAKE%" --build build --config Release
if errorlevel 1 ( echo. & echo [ERROR] Build failed. & pause & exit /b 1 )

set "SRC=build\LyricScribe_artefacts\Release\VST3\Yellow Belly LyricScribe.vst3"

echo.
echo Build succeeded. Installing the VST3...

set "DEST=%CommonProgramFiles%\VST3"
xcopy /E /I /Y "%SRC%" "%DEST%\Yellow Belly LyricScribe.vst3\" >nul 2>nul
if errorlevel 1 (
    set "DEST=%USERPROFILE%\VST3"
    mkdir "!DEST!" >nul 2>nul
    xcopy /E /I /Y "%SRC%" "!DEST!\Yellow Belly LyricScribe.vst3\" >nul
    echo.
    echo Installed to:  !DEST!\Yellow Belly LyricScribe.vst3
    echo NOTE: custom folder. In FL Studio open
    echo   Options ^> Manage plugins ^> "Plugin search paths" and ADD:
    echo   !DEST!
) else (
    echo.
    echo Installed to:  %DEST%\Yellow Belly LyricScribe.vst3
)

echo.
echo NOTE: this build needs cuBLAS at runtime. It lives on the machine PATH
echo   (...\CUDA\vXX.X\bin\x64), but a host started BEFORE the CUDA install
echo   will not see it - the plugin then fails to load with no error at all.
echo   Fully quit and reopen FL Studio if the plugin does not appear.
echo.
echo Now drop a whisper ggml model (.bin) into:
echo   %APPDATA%\LyricScribe\models
echo Then in FL Studio: Options ^> Manage plugins ^> "Find plugins".
echo.
pause
