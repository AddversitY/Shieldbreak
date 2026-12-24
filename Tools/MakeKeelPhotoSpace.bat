@echo off
rem Keel's photoreal windows: M_SB_KeelPhotoSpace from the photos in Art\Export\Textures\Space (Tools\DownloadSpacePhotos.ps1).
rem Log: Saved\Logs\KeelPhotoSpace.txt
setlocal
set "UE=%USERPROFILE%\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
set "PROJ=%~dp0..\Shieldbreak.uproject"
if not exist "%~dp0..\Saved\Logs" mkdir "%~dp0..\Saved\Logs"
"%UE%" "%PROJ%" -run=pythonscript -script="%~dp0create_keel_photo_space.py" -unattended -nosplash -nullrhi -stdout > "%~dp0..\Saved\Logs\KeelPhotoSpaceMake.log" 2>&1
exit /b %ERRORLEVEL%
