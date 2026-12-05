@echo off
rem Narrow import of Creekbed's Forerunner outpost shells (Art/blender/build_creekbed_outpost.py):
rem SM_SB_Kit_CreekPillar_*, SM_SB_Kit_CreekWall_*, SM_SB_Kit_CreekRoof.
rem Author first: powershell -ExecutionPolicy Bypass -File Tools\BuildCreekbedOutpost.ps1
setlocal
set "UE=%USERPROFILE%\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
set "PROJ=%~dp0..\Shieldbreak.uproject"
if not exist "%~dp0..\Saved\Logs" mkdir "%~dp0..\Saved\Logs"
for %%P in (CreekPillar CreekWall CreekRoof) do (
  "%UE%" "%PROJ%" -run=pythonscript -script="%~dp0import_map_art.py" -SBMapArtPrefix=SM_SB_Kit_%%P -unattended -nosplash -nullrhi -stdout > "%~dp0..\Saved\Logs\Creekbed%%PImport.log" 2>&1
)
exit /b %ERRORLEVEL%
