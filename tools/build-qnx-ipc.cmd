@echo off
setlocal EnableExtensions DisableDelayedExpansion
if "%~1"=="" exit /b 2
if not exist "%~f1\qnxsdp-env.bat" exit /b 2
set "QNX_HOST="
set "QNX_TARGET="
call "%~f1\qnxsdp-env.bat" >nul
@echo off
if errorlevel 1 exit /b 1
if not defined QNX_HOST exit /b 2
if not defined QNX_TARGET exit /b 2
set "REPO=%~dp0.."
set "OUT=%REPO%\build\prompt2-qnx"
set "TEST_FLAGS="
if /i "%~2"=="race" (
    set "OUT=%REPO%\build\prompt3-race"
    set "TEST_FLAGS=-DFL_RACE_TEST"
)
if /i "%~2"=="prompt3" set "OUT=%REPO%\build\prompt3-qnx"
if not "%~3"=="" set "OUT=%~f3"
set "QCC=%QNX_HOST%\usr\bin\qcc.exe"
set "READELF=%QNX_HOST%\usr\bin\ntox86_64-readelf.exe"
if not exist "%OUT%\" (
    mkdir "%OUT%" || exit /b 1
)
"%QCC%" -V
set "FLAGS=-Vgcc_ntox86_64 -D_QNX_SOURCE -std=c11 -Wall -Wextra -Wpedantic -Werror -fno-fast-math %TEST_FLAGS%"
for %%F in (core\se2 core\verifier qnx\ipc) do (
    echo qcc %FLAGS% -Icore -c %%F.c
    "%QCC%" %FLAGS% -I"%REPO%\core" -c "%REPO%\%%F.c" -o "%OUT%\%%~nxF.o" || exit /b 1
)
for %%N in (framelock_safety framelock_sensor_sim framelock_motion_sim framelock_ctl) do (
    echo qcc %FLAGS% -Icore qnx\%%N.c se2.o verifier.o ipc.o -lm
    "%QCC%" %FLAGS% -I"%REPO%\core" "%REPO%\qnx\%%N.c" "%OUT%\se2.o" "%OUT%\verifier.o" "%OUT%\ipc.o" -lm -o "%OUT%\%%N" || exit /b 1
    "%READELF%" -W -h -l "%OUT%\%%N" >"%OUT%\%%N.readelf.txt" || exit /b 1
    findstr /r /c:"Class: *ELF64" "%OUT%\%%N.readelf.txt" || exit /b 1
    findstr /l /c:"Advanced Micro Devices X86-64" "%OUT%\%%N.readelf.txt" || exit /b 1
    findstr /l /c:"[Requesting program interpreter: /usr/lib/ldqnx-64.so.2]" "%OUT%\%%N.readelf.txt" || exit /b 1
)
exit /b 0
