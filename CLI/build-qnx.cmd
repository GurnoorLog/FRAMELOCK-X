@echo off
setlocal EnableExtensions DisableDelayedExpansion
set "SDK=%~1"
if "%SDK%"=="" set "SDK=%USERPROFILE%\qnx800"
if not exist "%SDK%\qnxsdp-env.bat" (
    echo Usage: %~nx0 "QNX SDP 8.0 installation directory" [output directory] 1>&2
    echo Missing qnxsdp-env.bat under "%SDK%" 1>&2
    exit /b 2
)
set "QNX_HOST="
set "QNX_TARGET="
call "%SDK%\qnxsdp-env.bat" >nul
@echo off
if errorlevel 1 exit /b 1
if not defined QNX_HOST exit /b 2
if not defined QNX_TARGET exit /b 2
set "REPO=%~dp0.."
set "HERE=%~dp0"
set "OUT=%HERE%build\qnx"
if not "%~2"=="" set "OUT=%~f2"
if not exist "%OUT%\" mkdir "%OUT%" || exit /b 1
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
set "FLAGS=-Vgcc_ntox86_64 -D_QNX_SOURCE -std=c11 -Wall -Wextra -Wpedantic -Werror -fno-fast-math -I"%HERE%include" -I"%REPO%\core" -I"%REPO%\qnx""
echo qcc %FLAGS% src\*.c ..\core\se2.c ..\core\verifier.c ..\qnx\ipc.c -lm -o "%OUT%\framelock"
"%QCC%" %FLAGS% "%HERE%src\json.c" "%HERE%src\jsonw.c" "%HERE%src\recording.c" "%HERE%src\render.c" "%HERE%src\scenario.c" "%HERE%src\live.c" "%HERE%src\main.c" "%REPO%\core\se2.c" "%REPO%\core\verifier.c" "%REPO%\qnx\ipc.c" -lm -o "%OUT%\framelock" || exit /b 1
"%READELF%" -W -h -l "%OUT%\framelock" >"%OUT%\framelock.readelf.txt" || exit /b 1
findstr /r /c:"Class: *ELF64" "%OUT%\framelock.readelf.txt" >nul || goto wrong_target
findstr /l /c:"Advanced Micro Devices X86-64" "%OUT%\framelock.readelf.txt" >nul || goto wrong_target
findstr /l /c:"[Requesting program interpreter: /usr/lib/ldqnx-64.so.2]" "%OUT%\framelock.readelf.txt" >nul || goto wrong_target
echo Verified QNX Neutrino x86-64 ELF: "%OUT%\framelock"
exit /b 0

:wrong_target
echo Expected an ELF64 x86-64 executable with the QNX runtime interpreter. See "%OUT%\framelock.readelf.txt". 1>&2
exit /b 1
