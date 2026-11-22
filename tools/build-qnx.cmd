@echo off
setlocal EnableExtensions DisableDelayedExpansion
if "%~1"=="" (
    echo Usage: %~nx0 "QNX SDP 8.0 installation directory" 1>&2
    exit /b 2
)
if not exist "%~f1\qnxsdp-env.bat" (
    echo Missing qnxsdp-env.bat under "%~f1" 1>&2
    exit /b 2
)
set "QNX_HOST="
set "QNX_TARGET="
call "%~f1\qnxsdp-env.bat" >nul
@echo off
if errorlevel 1 exit /b 1
if not defined QNX_HOST (
    echo qnxsdp-env.bat did not define QNX_HOST 1>&2
    exit /b 2
)
if not defined QNX_TARGET (
    echo qnxsdp-env.bat did not define QNX_TARGET 1>&2
    exit /b 2
)
set "QCC=%QNX_HOST%\usr\bin\qcc.exe"
set "READELF=%QNX_HOST%\usr\bin\ntox86_64-readelf.exe"
if not exist "%QCC%" (
    echo Missing "%QCC%" 1>&2
    exit /b 2
)
if not exist "%READELF%" (
    echo Missing "%READELF%" 1>&2
    exit /b 2
)
if not exist "%QNX_TARGET%\x86_64\" (
    echo Missing x86-64 target files under "%QNX_TARGET%" 1>&2
    exit /b 2
)
echo QNX_HOST="%QNX_HOST%"
echo QNX_TARGET="%QNX_TARGET%"
echo qcc="%QCC%"
"%QCC%" -V

set "REPO=%~dp0.."
set "OUT=%REPO%\build\qnx"
if not "%~2"=="" set "OUT=%~f2"
if not exist "%OUT%\" (
    mkdir "%OUT%" || exit /b 1
)
set "CANDIDATE=%OUT%\framelock_hello.unverified"
set "REPORT=%OUT%\readelf.txt"
echo qcc -Vgcc_ntox86_64 -std=c11 -Wall -Wextra -Wpedantic -Werror -o build/qnx/framelock_hello.unverified qnx/hello.c
"%QCC%" -Vgcc_ntox86_64 -std=c11 -Wall -Wextra -Wpedantic -Werror -o "%CANDIDATE%" "%REPO%\qnx\hello.c"
if errorlevel 1 exit /b 1
"%READELF%" -W -h -l -d "%CANDIDATE%" >"%REPORT%"
if errorlevel 1 exit /b 1
type "%REPORT%"
findstr /r /c:"Class: *ELF64" "%REPORT%" >nul || goto wrong_target
findstr /l /c:"Advanced Micro Devices X86-64" "%REPORT%" >nul || goto wrong_target
findstr /l /c:"[Requesting program interpreter: /usr/lib/ldqnx-64.so.2]" "%REPORT%" >nul || goto wrong_target
move /y "%CANDIDATE%" "%OUT%\framelock_hello" >nul || exit /b 1
echo Verified QNX Neutrino x86-64 ELF: build/qnx/framelock_hello
exit /b 0

:wrong_target
echo Expected an ELF64 x86-64 executable with the QNX runtime interpreter. See "%REPORT%". 1>&2
exit /b 1
