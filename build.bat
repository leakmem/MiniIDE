@echo off
setlocal
cd /d "%~dp0"
where cmake >nul 2>nul || (echo Install CMake and Visual Studio with C++ tools. & goto failed)
where git >nul 2>nul || (echo Install Git for Windows and add it to PATH. & goto failed)
set "GEN=Visual Studio 18 2026"
if not exist "%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" goto configure
for /f "usebackq delims=" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationVersion`) do set "VSVER=%%V"
if "%VSVER:~0,2%"=="17" set "GEN=Visual Studio 17 2022"
:configure
set "GIT_CONFIG_COUNT=1"
set "GIT_CONFIG_KEY_0=http.version"
set "GIT_CONFIG_VALUE_0=HTTP/1.1"
cmake -S . -B build -G "%GEN%" -A x64 -DFETCHCONTENT_UPDATES_DISCONNECTED=ON
if errorlevel 1 goto failed
cmake --build build --config Release --parallel
if errorlevel 1 goto failed
start "" "%~dp0build\bin\Release\MiniIDE.exe"
exit /b 0
:failed
echo Build failed. Read the error above. See README.md.
pause
exit /b 1
