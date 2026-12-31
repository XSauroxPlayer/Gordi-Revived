@echo off
rem Builds WING32.DLL and copies it to the game folder (game\, made by tools\build.py).
setlocal
cd /d "%~dp0"
set "CMAKE=%ProgramFiles%\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if not exist "%CMAKE%" set "CMAKE=cmake"
"%CMAKE%" -S wrapper -B wrapper\build -A Win32 || exit /b 1
"%CMAKE%" --build wrapper\build --config Release -- /m:4 /v:minimal || exit /b 1
if not exist game exit /b 0
copy /y wrapper\build\out\Release\WING32.dll game\ >nul || exit /b 1
if not exist game\GordiRevived.ini copy wrapper\GordiRevived.ini game\ >nul
