@echo off
setlocal
set "LOG=%~dp0..\Saved\Logs\SelfTestRun.log"
echo === Build === > "%LOG%"
"%SystemRoot%\System32\cmd.exe" /d /q /c exit 0
echo BUILDCODE=%ERRORLEVEL% >> "%LOG%"
if not "%ERRORLEVEL%"=="0" goto :done
echo === Run === >> "%LOG%"
copy /b "%~dp0fixture.txt" "%~dp0..\Saved\Logs\SelfTest.txt" >nul
"%SystemRoot%\System32\cmd.exe" /d /q /c exit 17
echo RUNCODE=%ERRORLEVEL% >> "%LOG%"
:done
echo DONE >> "%LOG%"
endlocal
