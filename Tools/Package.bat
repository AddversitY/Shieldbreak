@echo off
rem Packages a standalone Win64 Development game (build, cook, stage, pak, archive) with RunUAT BuildCookRun.
rem Output: Saved\Packaged\Windows\Shieldbreak.exe   Log: Saved\Logs\Package.log
rem Run Tools\ImportArt.bat first if Art\Export changed: the cook only packs what's in Content\.
setlocal
set "ROOT=%~dp0.."
for %%I in ("%ROOT%") do set "ROOT=%%~fI"
set "PROJ=%ROOT%\Shieldbreak.uproject"
set "UE=%USERPROFILE%\Epic Games\UE_5.8"
set "LOG=%ROOT%\Saved\Logs\Package.log"
set "CHECK=%ROOT%\Tools\CheckPackagedKeel.ps1"
set "STAMP=%ROOT%\Content\Splash\BuildStamp.txt"
if not exist "%ROOT%\Saved\Logs" mkdir "%ROOT%\Saved\Logs"
rem Both Fab packs live outside git. Stop before building if even one required mesh is absent.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%CHECK%" -SourceContent "%ROOT%\Content"
if errorlevel 1 exit /b 1
rem Splash is staged loose. One UTC stamp per package, without rewriting project settings.
if not exist "%ROOT%\Content\Splash" mkdir "%ROOT%\Content\Splash"
powershell.exe -NoProfile -Command "$ErrorActionPreference='Stop'; $label=[DateTime]::UtcNow.ToString('yyyyMMdd-HHmmssfffZ',[Globalization.CultureInfo]::InvariantCulture); [IO.File]::WriteAllText($env:STAMP,$label,[Text.Encoding]::ASCII); Write-Host Building $label"
if errorlevel 1 exit /b 1
call "%UE%\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun -project="%PROJ%" -noP4 -unattended -utf8output ^
  -platform=Win64 -clientconfig=Development -build -ubtargs="-MaxParallelActions=2" -cook -stage -pak -archive ^
  -archivedirectory="%ROOT%\Saved\Packaged" -IgnoreCookErrors > "%LOG%" 2>&1
set "CODE=%ERRORLEVEL%"
rem -IgnoreCookErrors: a few unused Lyra Blueprints (they need Lyra's C++) come along by reference and fail to
rem compile. Every error line is kept in PackageErrors.txt; anything outside that known Lyra set needs a look.
findstr /c:"Error:" "%LOG%" > "%ROOT%\Saved\Logs\PackageErrors.txt"
if not "%CODE%"=="0" goto finished
rem Inspect UAT's fresh stage so leftovers from an earlier archive cannot mask a failed cook.
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%CHECK%" -StageRoot "%ROOT%\Saved\StagedBuilds\Windows" -UnrealPak "%UE%\Engine\Binaries\Win64\UnrealPak.exe" -ExpectedStampPath "%STAMP%" >> "%LOG%" 2>&1
set "CODE=%ERRORLEVEL%"
if not "%CODE%"=="0" goto finished
fc /b "%STAMP%" "%ROOT%\Saved\Packaged\Windows\Shieldbreak\Content\Splash\BuildStamp.txt" >> "%LOG%" 2>&1
set "CODE=%ERRORLEVEL%"
:finished
echo EXITCODE=%CODE% >> "%LOG%"
echo Package finished with code %CODE%. See Saved\Logs\Package.log and Saved\Logs\PackageErrors.txt
endlocal & exit /b %CODE%
