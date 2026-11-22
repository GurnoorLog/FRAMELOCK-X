@echo off
setlocal
if "%~2"=="" exit /b 2
set "OUT=%~f2"
call "%~dp0..\tools\build-qnx-ipc.cmd" "%~1" race "%OUT%"
if errorlevel 1 exit /b 1
call "%~f1\qnxsdp-env.bat" >nul
if errorlevel 1 exit /b 1
"%QNX_HOST%\usr\bin\qcc.exe" -Vgcc_ntox86_64 -D_QNX_SOURCE -DFL_RACE_TEST -std=c11 -Wall -Wextra -Wpedantic -Werror -fno-fast-math -I"%~dp0..\core" "%~dp0guest_sensor.c" "%OUT%\se2.o" "%OUT%\verifier.o" "%OUT%\ipc.o" -lm -o "%OUT%\workbench_sensor"
if errorlevel 1 exit /b 1
"%QNX_HOST%\usr\bin\ntox86_64-readelf.exe" -W -h -l "%OUT%\workbench_sensor" >"%OUT%\workbench_sensor.readelf.txt"
if errorlevel 1 exit /b 1
findstr /l /c:"[Requesting program interpreter: /usr/lib/ldqnx-64.so.2]" "%OUT%\workbench_sensor.readelf.txt"
exit /b %errorlevel%
