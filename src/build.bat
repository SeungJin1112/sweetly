@echo off
rem ----------------------------------------------------------------------
setlocal
set ROOT=%~dp0
set OUT=%ROOT%..\output
set OBJ=%ROOT%build
set VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat
rem ----------------------------------------------------------------------
if not defined VSCMD_VER call "%VCVARS%" >nul
if not exist "%OUT%" mkdir "%OUT%"
if not exist "%OBJ%\dll" mkdir "%OBJ%\dll"
if not exist "%OBJ%\exe" mkdir "%OBJ%\exe"
rem ----------------------------------------------------------------------
set FLAGS=/nologo /std:c17 /O2 /W4 /wd4204 /MT /DWIN32_LEAN_AND_MEAN /D_CRT_SECURE_NO_WARNINGS /utf-8
set LIBS=winmm.lib ws2_32.lib ole32.lib
set CORE=%ROOT%core\*.c %ROOT%capture\*.c %ROOT%music\*.c %ROOT%synth\*.c %ROOT%bridge\*.c %ROOT%engine\*.c
rem ----------------------------------------------------------------------
cl %FLAGS% /LD %CORE% /Fo"%OBJ%\dll\\" /Fe"%OUT%\netorch.dll" /link /DEF:"%ROOT%engine\netorch.def" %LIBS% || exit /b 1
cl %FLAGS% %CORE% %ROOT%app\main.c /Fo"%OBJ%\exe\\" /Fe"%OUT%\netorch.exe" /link %LIBS% || exit /b 1
del "%OUT%\netorch.exp" "%OUT%\netorch.lib" 2>nul
echo build ok
endlocal