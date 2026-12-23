@echo off
setlocal
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" -DownloadOnly
set "code=%errorlevel%"
if not "%code%"=="0" echo Setup did not finish. Check the messages above.
pause
exit /b %code%
