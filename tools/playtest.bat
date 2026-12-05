@echo off
rem ReImagined: one-command scripted playtest (update, play the suites, screenshots + report). See playtest\playtest.ps1.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0playtest\playtest.ps1" %*
set RC=%ERRORLEVEL%
if "%PLAYTEST_NOPAUSE%"=="" pause
exit /b %RC%
