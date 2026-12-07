@echo off
rem Builds SK_SB_Soldier2 (the full-body soldier skinned to the mannequin skeleton, with LODs), headless.
rem Run after Tools\ImportCharacterArt.bat has imported Art\Export\Armor\SM_SB_Soldier2.fbx and its textures.
rem Results: Saved\Logs\MakeSoldier2.txt (log: Saved\Logs\MakeSoldier2.log)
setlocal
set "PROJ=%~dp0..\Shieldbreak.uproject"
set "UE=%USERPROFILE%\Epic Games\UE_5.8"
set "SB_SUIT=2"
if not exist "%~dp0..\Saved\Logs" mkdir "%~dp0..\Saved\Logs"
"%UE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%PROJ%" -run=pythonscript -script="%~dp0make_soldier_suit.py" -EnablePlugins=GeometryScripting -unattended -nosplash -nullrhi -stdout > "%~dp0..\Saved\Logs\MakeSoldier2.log" 2>&1
echo EXITCODE=%ERRORLEVEL% >> "%~dp0..\Saved\Logs\MakeSoldier2.log"
endlocal
