@echo off
rem Narrow import of Keel's loop 5 structural kit (SM_SB_Kit_KeelLoop5_*, Art/blender/build_keel_loop5_struct_kit.py) into
rem /Game/Shieldbreak/Art/MapKit, then Nanite on for those meshes. Does not reimport the rest of the map kit.
rem Author first: Tools\BuildKeelLoop5StructKit.ps1
rem Logs: Saved\Logs\KeelLoop5StructKitImport.log, MapArtImport.txt, KeelLoop5StructKitNanite.log, KeelShellNanite.txt
setlocal
set "UE=%USERPROFILE%\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
set "PROJ=%~dp0..\Shieldbreak.uproject"
if not exist "%~dp0..\Saved\Logs" mkdir "%~dp0..\Saved\Logs"
"%UE%" "%PROJ%" -run=pythonscript -script="%~dp0import_map_art.py" -SBMapArtPrefix=SM_SB_Kit_KeelLoop5_ -unattended -nosplash -nullrhi -stdout > "%~dp0..\Saved\Logs\KeelLoop5StructKitImport.log" 2>&1
if errorlevel 1 exit /b %ERRORLEVEL%
"%UE%" "%PROJ%" -run=pythonscript -script="%~dp0enable_keel_shell_nanite.py" -SBNanitePrefix=SM_SB_Kit_KeelLoop5_ -unattended -nosplash -nullrhi -stdout > "%~dp0..\Saved\Logs\KeelLoop5StructKitNanite.log" 2>&1
exit /b %ERRORLEVEL%
