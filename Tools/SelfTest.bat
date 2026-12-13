@echo off
rem Builds the editor target, then runs the scripted gameplay self-test (-SBSelfTest).
rem Report: Saved\Logs\SelfTest.txt   Run log: Saved\Logs\SelfTestRun.log
rem Exit code 0 only when the build, the editor run and a fresh full-suite report all pass
rem (Tools\SelfTestReport.py, run with the engine's bundled Python). Otherwise the build or
rem editor code as returned, or 1 for a stale, missing, failed or incomplete report.
setlocal
set "PROJ=%~dp0..\Shieldbreak.uproject"
set "UE=%USERPROFILE%\Epic Games\UE_5.8"
set "LOG=%~dp0..\Saved\Logs\SelfTestRun.log"
set "REPORT=%~dp0..\Saved\Logs\SelfTest.txt"
set "PY=%UE%\Engine\Binaries\ThirdParty\Python3\Win64\python.exe"
set "CODE=1"
if not exist "%~dp0..\Saved\Logs" mkdir "%~dp0..\Saved\Logs"
if exist "%~dp0..\Saved\Logs\SelfTest.txt" del "%~dp0..\Saved\Logs\SelfTest.txt"
echo === Build === > "%LOG%"
if exist "%REPORT%" goto :stale
call "%UE%\Engine\Build\BatchFiles\Build.bat" ShieldbreakEditor Win64 Development -Project="%PROJ%" -WaitMutex -NoHotReload >> "%LOG%" 2>&1
set "CODE=%ERRORLEVEL%"
echo BUILDCODE=%CODE% >> "%LOG%"
if not "%CODE%"=="0" goto :done
echo === Run === >> "%LOG%"
if exist "%REPORT%" goto :reappeared
"%UE%\Engine\Binaries\Win64\UnrealEditor.exe" "%PROJ%" -game -windowed -ResX=1280 -ResY=720 -log -SBSelfTest >> "%LOG%" 2>&1
set "CODE=%ERRORLEVEL%"
echo RUNCODE=%CODE% >> "%LOG%"
if not "%CODE%"=="0" goto :done
echo === Report === >> "%LOG%"
set "CODE=1"
if not exist "%PY%" goto :nopython
"%PY%" -I -B "%~dp0SelfTestReport.py" "%REPORT%" >> "%LOG%" 2>&1
set "CODE=%ERRORLEVEL%"
echo REPORTCODE=%CODE% >> "%LOG%"
if not "%CODE%"=="0" set "CODE=1"
goto :done
:stale
echo REPORT=FAIL old SelfTest.txt survived deletion >> "%LOG%"
set "CODE=1"
goto :done
:reappeared
echo REPORT=FAIL a SelfTest.txt appeared before the editor started, left in place >> "%LOG%"
set "CODE=1"
goto :done
:nopython
echo REPORT=FAIL engine Python not found >> "%LOG%"
set "CODE=1"
:done
echo DONE >> "%LOG%"
endlocal & exit /b %CODE%
