@echo off
rem Dumps hand, arm, gun and idle-pose data for Art/blender/pose_grips.py into Saved\GripData (local only: Epic geometry).
setlocal
set "SB_GRIP_DATA=%~dp0..\Saved\GripData"
if not exist "%SB_GRIP_DATA%" mkdir "%SB_GRIP_DATA%"
"%USERPROFILE%\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%~dp0..\Shieldbreak.uproject" -run=pythonscript -script="%~dp0dump_grip_data.py" -EnablePlugins=GeometryScripting -unattended -nosplash -nullrhi -stdout > "%~dp0..\Saved\Logs\DumpGripData.log" 2>&1
type "%SB_GRIP_DATA%\log.txt"
endlocal
