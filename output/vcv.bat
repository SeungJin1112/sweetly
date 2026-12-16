@echo off
rem ----------------------------------------------------------------------
setlocal
set HERE=%~dp0
set RACK=%ProgramFiles%\VCV\Rack2Free\Rack.exe
if not exist "%RACK%" set RACK=%ProgramFiles%\VCV\Rack2Pro\Rack.exe
set PLUGINS=%LOCALAPPDATA%\Rack2\plugins-win-x64
rem ----------------------------------------------------------------------
if not exist "%RACK%" (
    echo VCV Rack 2 not found
    pause
    exit /b 1
)
if not exist "%PLUGINS%" mkdir "%PLUGINS%"
set LOOPMIDI=%ProgramFiles(x86)%\Tobias Erichsen\loopMIDI\loopMIDI.exe
if not exist "%LOOPMIDI%" (
    echo Installing loopMIDI. After install, open loopMIDI, press + to add a port, then run this file again.
    "%HERE%vcv_plugins\loopMIDISetup.exe"
    exit /b 0
)
tasklist /fi "imagename eq loopMIDI.exe" | find /i "loopMIDI.exe" >nul || start "" "%LOOPMIDI%"
timeout /t 2 >nul
if not exist "%PLUGINS%\Valley" copy /y "%HERE%vcv_plugins\Valley-*.vcvplugin" "%PLUGINS%\" >nul
if exist "%LOCALAPPDATA%\Rack2\log.txt" del /q "%LOCALAPPDATA%\Rack2\log.txt" 2>nul
if exist "%HERE%netorch.exe" "%HERE%netorch.exe" --rack "%HERE%netorch.vcv" >nul
start "" "%RACK%" "%HERE%netorch.vcv"
endlocal
