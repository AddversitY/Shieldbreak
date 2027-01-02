@echo off
rem Narrow import of Keel's loop 4 gravity-lift pad (SM_SB_Kit_KeelLoop4_*, Art/blender/build_keel_loop4_artifacts.py) into
rem /Game/Shieldbreak/Art/MapKit, then Nanite on for those meshes. Does not reimport the rest of the map kit.
rem Author first: Tools\BuildKeelLoop4Artifacts.ps1
rem Logs: Saved\Logs\KeelLoop4ArtifactsImport.log, MapArtImport.txt, KeelLoop4ArtifactsNanite.log, KeelShellNanite.txt
setlocal
set "UE=%USERPROFILE%\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
set "PROJ=%~dp0..\Shieldbreak.uproject"
if not exist "%~dp0..\Saved\Logs" mkdir "%~dp0..\Saved\Logs"
"%UE%" "%PROJ%" -run=pythonscript -script="%~dp0import_map_art.py" -SBMapArtPrefix=SM_SB_Kit_KeelLoop4_ -unattended -nosplash -nullrhi -stdout > "%~dp0..\Saved\Logs\KeelLoop4ArtifactsImport.log" 2>&1
if errorlevel 1 exit /b %ERRORLEVEL%
"%UE%" "%PROJ%" -run=pythonscript -script="%~dp0enable_keel_shell_nanite.py" -SBNanitePrefix=SM_SB_Kit_KeelLoop4_ -unattended -nosplash -nullrhi -stdout > "%~dp0..\Saved\Logs\KeelLoop4ArtifactsNanite.log" 2>&1
exit /b %ERRORLEVEL%
