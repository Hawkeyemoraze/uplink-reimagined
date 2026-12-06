@echo off
rem ReImagined: time trial (human vs bot on the same day-one job). See timetrial.ps1 and docs\reimagined\TIMETRIAL.md.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0timetrial.ps1" %*
set RC=%ERRORLEVEL%
if "%PLAYTEST_NOPAUSE%"=="" pause
exit /b %RC%
