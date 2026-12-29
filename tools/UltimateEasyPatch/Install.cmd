@echo off
setlocal
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -File "%~dp0Install.ps1" %*
set "Result=%ERRORLEVEL%"
if "%~1"=="" pause
exit /b %Result%
