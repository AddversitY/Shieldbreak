@echo off
rem Packages a standalone Win64 game (build, cook, stage, pak, archive) with RunUAT BuildCookRun.
rem Usage: Tools\Package.bat Development   or   Tools\Package.bat Shipping
rem (no argument = Development; package and check Development first, then Shipping)
rem Output: Saved\Packaged\{Config}\Windows\Shieldbreak.exe   (the folder is emptied first, so each run is a clean archive)
rem Logs:   Saved\Logs\Package-{Config}.log and Saved\Logs\PackageErrors-{Config}.txt
rem Compiles with -MaxParallelActions=2 (AGENTS.md). Stages the crash reporter (local reports only, see docs/RELEASE.md)
rem and the UE prerequisites installer (for PCs without Unreal or the VC++ runtime).
rem Shipping has no console: startup, the menu and a match need no console command or -ExecCmds.
rem Run Tools\ImportArt.bat first if Art\Export changed: the cook only packs what's in Content\.
setlocal
set "CONFIG=%~1"
if "%CONFIG%"=="" set "CONFIG=Development"
if /i "%CONFIG%"=="Development" set "CONFIG=Development" & goto :config_ok
if /i "%CONFIG%"=="Shipping" set "CONFIG=Shipping" & goto :config_ok
echo Usage: Tools\Package.bat [Development^|Shipping]
endlocal & exit /b 2
:config_ok
set "ROOT=%~dp0.."
for %%I in ("%ROOT%") do set "ROOT=%%~fI"
set "PROJ=%ROOT%\Shieldbreak.uproject"
set "UE=%USERPROFILE%\Epic Games\UE_5.8"
set "OUT=%ROOT%\Saved\Packaged\%CONFIG%"
set "LOG=%ROOT%\Saved\Logs\Package-%CONFIG%.log"
set "ERRS=%ROOT%\Saved\Logs\PackageErrors-%CONFIG%.txt"
if not exist "%ROOT%\Saved\Logs" mkdir "%ROOT%\Saved\Logs"
if exist "%OUT%" rmdir /s /q "%OUT%"
rem Fail closed: never archive on top of a previous package that cleanup could not remove (locked or in use).
if exist "%OUT%" goto :out_not_removed
echo Packaging %CONFIG% to %OUT% (log %LOG%)
call "%UE%\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun -project="%PROJ%" -noP4 -unattended -utf8output ^
  -platform=Win64 -clientconfig=%CONFIG% -build -cook -stage -pak -archive -crashreporter -prereqs ^
  -ubtargs="-MaxParallelActions=2" -archivedirectory="%OUT%" -IgnoreCookErrors > "%LOG%" 2>&1
set "CODE=%ERRORLEVEL%"
echo CONFIG=%CONFIG% >> "%LOG%"
echo EXITCODE=%CODE% >> "%LOG%"
rem -IgnoreCookErrors: a few unused Lyra Blueprints (they need Lyra's C++) come along by reference and fail to
rem compile. Every error line is kept in PackageErrors-{Config}.txt; anything outside that known Lyra set needs a look.
findstr /c:"Error:" "%LOG%" > "%ERRS%"
echo Package %CONFIG% finished with code %CODE%. See %LOG% and %ERRS%
endlocal & exit /b %CODE%
:out_not_removed
echo ERROR: could not remove the previous %CONFIG% output %OUT% - close anything using it and retry. Nothing was packaged.
endlocal & exit /b 3
