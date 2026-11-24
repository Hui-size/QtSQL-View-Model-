@echo off
setlocal
set "QT_BIN=F:\QT\qt\6.10.3\mingw_64\bin"
set "MINGW_BIN=F:\QT\qt\Tools\mingw1310_64\bin"
set "CLINIC_CACHE=F:\Codex\huancun\ClinicManager"
set "PATH=%QT_BIN%;%MINGW_BIN%;%PATH%"
if not exist "%CLINIC_CACHE%\build" mkdir "%CLINIC_CACHE%\build" || goto error
if not exist "%CLINIC_CACHE%\temp" mkdir "%CLINIC_CACHE%\temp" || goto error
set "TEMP=%CLINIC_CACHE%\temp"
set "TMP=%TEMP%"
pushd "%CLINIC_CACHE%\build" || goto error
qmake "%~dp0ClinicManager.pro" "CONFIG+=release" || goto error
mingw32-make -j4 -s || goto error
start "" "%CD%\release\ClinicManager.exe"
exit /b 0

:error
echo Unable to build ClinicManager. Check the Qt 6.10.3 MinGW kit and the output above.
pause
exit /b 1
