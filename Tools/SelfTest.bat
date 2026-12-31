@echo off
rem Builds the editor target, then runs the scripted gameplay self-test (-SBSelfTest).
rem Report: Saved\Logs\SelfTest.txt   Run log: Saved\Logs\SelfTestRun.log
setlocal
set "PROJ=%~dp0..\Shieldbreak.uproject"
set "UE=%USERPROFILE%\Epic Games\UE_5.8"
set "LOG=%~dp0..\Saved\Logs\SelfTestRun.log"
if not exist "%~dp0..\Saved\Logs" mkdir "%~dp0..\Saved\Logs"
if exist "%~dp0..\Saved\Logs\SelfTest.txt" del "%~dp0..\Saved\Logs\SelfTest.txt"
echo === Build === > "%LOG%"
call "%UE%\Engine\Build\BatchFiles\Build.bat" ShieldbreakEditor Win64 Development -Project="%PROJ%" -WaitMutex -NoHotReload -MaxParallelActions=2 >> "%LOG%" 2>&1
set "CODE=%ERRORLEVEL%"
echo BUILDCODE=%CODE% >> "%LOG%"
if not "%CODE%"=="0" goto :done
echo === Run === >> "%LOG%"
rem Pass filters and capture switches to the game. Read the RESULT line for gameplay failures.
"%UE%\Engine\Binaries\Win64\UnrealEditor.exe" "%PROJ%" -game -windowed -ResX=1280 -ResY=720 -log -SBSelfTest %* >> "%LOG%" 2>&1
set "CODE=%ERRORLEVEL%"
echo RUNCODE=%CODE% >> "%LOG%"
:done
echo DONE >> "%LOG%"
endlocal & exit /b %CODE%
