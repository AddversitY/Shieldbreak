@echo off
rem Keel's photoreal windows: M_SB_KeelPhotoSpace from the photos in Art\Export\Textures\Space (Tools\DownloadSpacePhotos.ps1).
rem Log: Saved\Logs\KeelPhotoSpace.txt
setlocal
set "UE=%USERPROFILE%\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
set "PROJ=%~dp0..\Shieldbreak.uproject"
if not exist "%~dp0..\Saved\Logs" mkdir "%~dp0..\Saved\Logs"
set "RESULT=%~dp0..\Saved\Logs\KeelPhotoSpace.txt"
if exist "%RESULT%" move /y "%RESULT%" "%RESULT%.previous" >nul
if exist "%RESULT%" exit /b 1
"%UE%" "%PROJ%" -run=pythonscript -script="%~dp0create_keel_photo_space.py" -unattended -nosplash -nullrhi -stdout > "%~dp0..\Saved\Logs\KeelPhotoSpaceMake.log" 2>&1
if not "%ERRORLEVEL%"=="0" exit /b %ERRORLEVEL%
findstr /x /c:"RESULT OK" "%RESULT%" >nul
exit /b %ERRORLEVEL%
