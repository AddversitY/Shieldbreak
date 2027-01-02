@echo off
rem Narrow import of Keel's artifacts (SM_SB_Kit_KeelArtifact_*, Art/blender/build_keel_artifacts.py) into
rem /Game/Shieldbreak/Art/MapKit, then Nanite on for those meshes. Does not reimport the rest of the map kit.
rem Author first: Tools\BuildKeelArtifacts.ps1
rem Logs: Saved\Logs\KeelArtifactsImport.log, MapArtImport.txt, KeelArtifactsNanite.log, KeelShellNanite.txt
setlocal
set "UE=%USERPROFILE%\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
set "PROJ=%~dp0..\Shieldbreak.uproject"
if not exist "%~dp0..\Saved\Logs" mkdir "%~dp0..\Saved\Logs"
"%UE%" "%PROJ%" -run=pythonscript -script="%~dp0import_map_art.py" -SBMapArtPrefix=SM_SB_Kit_KeelArtifact -unattended -nosplash -nullrhi -stdout > "%~dp0..\Saved\Logs\KeelArtifactsImport.log" 2>&1
if errorlevel 1 exit /b %ERRORLEVEL%
"%UE%" "%PROJ%" -run=pythonscript -script="%~dp0enable_keel_shell_nanite.py" -SBNanitePrefix=SM_SB_Kit_KeelArtifact_ -unattended -nosplash -nullrhi -stdout > "%~dp0..\Saved\Logs\KeelArtifactsNanite.log" 2>&1
exit /b %ERRORLEVEL%
