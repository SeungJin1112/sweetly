@echo off
rem ----------------------------------------------------------------------
rem netorch traffic demo: HTTPS, HTTP, UDP (TEST-NET), DNS, ping, NTP and one large download in six stages
rem ----------------------------------------------------------------------
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0traffic.ps1"
pause
