@echo off
rem Pushes Art/Export/palette.json onto Keel's existing material instances and turns Nanite on for the sculpted
rem AlienPod / AlienPlinth / deck column meshes (Tools/apply_keel_palette.py). Run after ImportKeelShell / ImportKeelColumns.
setlocal
set "UE=%USERPROFILE%\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
set "PROJ=%~dp0..\Shieldbreak.uproject"
if not exist "%~dp0..\Saved\Logs" mkdir "%~dp0..\Saved\Logs"
"%UE%" "%PROJ%" -run=pythonscript -script="%~dp0apply_keel_palette.py" -unattended -nosplash -nullrhi -stdout > "%~dp0..\Saved\Logs\KeelPalette.log" 2>&1
exit /b %ERRORLEVEL%
