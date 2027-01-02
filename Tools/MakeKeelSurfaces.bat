@echo off
rem Bake the git-ignored masks offline (Python 3, numpy, Pillow), then import. Report: Saved\Logs\KeelSurfaces.txt
setlocal
if not exist "%~dp0..\Saved\Logs" mkdir "%~dp0..\Saved\Logs"
if exist "%~dp0..\Saved\Logs\KeelSurfaces.txt" del "%~dp0..\Saved\Logs\KeelSurfaces.txt"
python "%~dp0..\Art\textures\make_keel_surfaces.py"
if errorlevel 1 exit /b %ERRORLEVEL%
"%USERPROFILE%\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%~dp0..\Shieldbreak.uproject" -run=pythonscript -script="%~dp0create_keel_surfaces.py" -unattended -nosplash -nullrhi -stdout > "%~dp0..\Saved\Logs\KeelSurfacesImport.log" 2>&1
if errorlevel 1 exit /b %ERRORLEVEL%
findstr /b /c:"RESULT OK:" "%~dp0..\Saved\Logs\KeelSurfaces.txt"
exit /b %ERRORLEVEL%
