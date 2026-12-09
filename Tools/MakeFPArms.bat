@echo off
rem Builds SK_SB_Soldier2_FPArms (first-person soldier arms with the mannequin hands), headless.
rem Run after Tools\MakeSoldier2.bat (needs SK_SB_Soldier2).
rem Results: Saved\Logs\MakeFPArms.txt (log: Saved\Logs\MakeFPArms.log)
setlocal
set "PROJ=%~dp0..\Shieldbreak.uproject"
set "UE=%USERPROFILE%\Epic Games\UE_5.8"
if not exist "%~dp0..\Saved\Logs" mkdir "%~dp0..\Saved\Logs"
"%UE%\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%PROJ%" -run=pythonscript -script="%~dp0make_fp_arms.py" -EnablePlugins=GeometryScripting -unattended -nosplash -nullrhi -stdout > "%~dp0..\Saved\Logs\MakeFPArms.log" 2>&1
echo EXITCODE=%ERRORLEVEL% >> "%~dp0..\Saved\Logs\MakeFPArms.log"
endlocal
