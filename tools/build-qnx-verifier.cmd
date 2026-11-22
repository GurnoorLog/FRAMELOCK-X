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
call "%~f1\qnxsdp-env.bat" >nul
@echo off
if errorlevel 1 exit /b 1
if not defined QNX_HOST exit /b 2
if not defined QNX_TARGET exit /b 2
set "REPO=%~dp0.."
set "OUT=%REPO%\build\prompt1-qnx"
if not "%~2"=="" set "OUT=%~f2"
if not exist "%OUT%\" (
    mkdir "%OUT%" || exit /b 1
)
set "QCC=%QNX_HOST%\usr\bin\qcc.exe"
set "READELF=%QNX_HOST%\usr\bin\ntox86_64-readelf.exe"
"%QCC%" -V
echo qcc -Vgcc_ntox86_64 -std=c11 -Wall -Wextra -Wpedantic -Werror -fno-fast-math -Icore core/se2.c core/verifier.c tests/test_verifier.c -lm
"%QCC%" -Vgcc_ntox86_64 -std=c11 -Wall -Wextra -Wpedantic -Werror -fno-fast-math -I"%REPO%\core" "%REPO%\core\se2.c" "%REPO%\core\verifier.c" "%REPO%\tests\test_verifier.c" -lm -o "%OUT%\verifier_tests"
if errorlevel 1 exit /b 1
"%READELF%" -W -h -l "%OUT%\verifier_tests" >"%OUT%\readelf.txt"
if errorlevel 1 exit /b 1
findstr /r /c:"Class: *ELF64" "%OUT%\readelf.txt" || exit /b 1
findstr /l /c:"Advanced Micro Devices X86-64" "%OUT%\readelf.txt" || exit /b 1
findstr /l /c:"[Requesting program interpreter: /usr/lib/ldqnx-64.so.2]" "%OUT%\readelf.txt" || exit /b 1
exit /b 0
