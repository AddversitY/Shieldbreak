@echo off
rem Builds the editor target, then runs the scripted gameplay self-test (-SBSelfTest).
rem Report: Saved\Logs\SelfTest.txt   Run log: Saved\Logs\SelfTestRun.log
rem Exit code 0 only when the build, the editor run and a fresh full-suite report all pass
rem (Tools\SelfTestReport.py, run with the engine's bundled Python). Otherwise the build or
rem editor code as returned, or 1 for a stale, missing, failed or incomplete report.
rem Each launch gets a new run ID (-SBRunId=); the report must carry that ID, so a report
rem written by an earlier or another run is refused (docs\playtests\selftest_receipt).
setlocal
set "PROJ=%~dp0..\Shieldbreak.uproject"
set "UE=%USERPROFILE%\Epic Games\UE_5.8"
set "LOG=%~dp0..\Saved\Logs\SelfTestRun.log"
set "REPORT=%~dp0..\Saved\Logs\SelfTest.txt"
set "PY=%UE%\Engine\Binaries\ThirdParty\Python3\Win64\python.exe"
set "CODE=1"
set "RUNID="
if not exist "%~dp0..\Saved\Logs" mkdir "%~dp0..\Saved\Logs"
if exist "%~dp0..\Saved\Logs\SelfTest.txt" del "%~dp0..\Saved\Logs\SelfTest.txt"
echo === Build === > "%LOG%"
if exist "%REPORT%" goto :stale
call "%UE%\Engine\Build\BatchFiles\Build.bat" ShieldbreakEditor Win64 Development -Project="%PROJ%" -WaitMutex -NoHotReload >> "%LOG%" 2>&1
set "CODE=%ERRORLEVEL%"
echo BUILDCODE=%CODE% >> "%LOG%"
if not "%CODE%"=="0" goto :done
echo === Run === >> "%LOG%"
set "CODE=1"
if not exist "%PY%" goto :nopython
for /f "usebackq delims=" %%I in (`call "%PY%" -I -B "%~dp0SelfTestReport.py" --new-run-id`) do set "RUNID=%%I"
if "%RUNID%"=="" goto :norunid
if exist "%REPORT%" goto :reappeared
"%UE%\Engine\Binaries\Win64\UnrealEditor.exe" "%PROJ%" -game -windowed -ResX=1280 -ResY=720 -log -SBSelfTest -SBRunId=%RUNID% >> "%LOG%" 2>&1
set "CODE=%ERRORLEVEL%"
echo RUNCODE=%CODE% >> "%LOG%"
if not "%CODE%"=="0" goto :done
echo === Report === >> "%LOG%"
set "CODE=1"
"%PY%" -I -B "%~dp0SelfTestReport.py" --run-id "%RUNID%" "%REPORT%" >> "%LOG%" 2>&1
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
:norunid
echo REPORT=FAIL no run ID from the engine Python >> "%LOG%"
set "CODE=1"
goto :done
:nopython
echo REPORT=FAIL engine Python not found >> "%LOG%"
set "CODE=1"
:done
echo DONE >> "%LOG%"
endlocal & exit /b %CODE%
