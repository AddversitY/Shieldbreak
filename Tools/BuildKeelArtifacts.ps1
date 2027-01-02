# Author Keel's six artifacts (Art/blender/build_keel_artifacts.py). Import with ImportKeelArtifacts.bat afterward.
# -BlenderExe overrides the search; -Render also writes the preview images (several minutes on the CPU).
param([string]$BlenderExe = '', [switch]$Render)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
if (!$BlenderExe) {
    $candidates = @('C:\Program Files\Blender Foundation\Blender 5.3\blender.exe')
    $portable = Join-Path $projectRoot 'Saved/Tools/Blender'
    if (Test-Path -LiteralPath $portable) {
        # Newest version first (5.3 before 4.5).
        $candidates += @(Get-ChildItem -LiteralPath $portable -Directory | Sort-Object Name -Descending | ForEach-Object { Join-Path $_.FullName 'blender.exe' })
    }
    $BlenderExe = $candidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
}
if (!$BlenderExe -or !(Test-Path -LiteralPath $BlenderExe)) { throw 'Blender was not found. Pass -BlenderExe with your local executable path; see docs/DESKTOP_SETUP.md.' }
Write-Host "Blender: $BlenderExe"
$logRoot = Join-Path $projectRoot 'Saved/Logs'
New-Item -ItemType Directory -Path $logRoot -Force | Out-Null
$log = Join-Path $logRoot 'KeelArtifactsBuild.log'
# Blender writes harmless notes to stderr, which Windows PowerShell would turn into a stop: judge by the exit code.
$ErrorActionPreference = 'Continue'
& $BlenderExe --background --factory-startup --python-exit-code 1 --python (Join-Path $projectRoot 'Art/blender/build_keel_artifacts.py') *> $log
$code = $LASTEXITCODE
if ($code -eq 0 -and $Render) {
    & $BlenderExe --background --factory-startup --python-exit-code 1 --python (Join-Path $projectRoot 'Art/blender/render_keel_artifacts.py') *>> $log
    $code = $LASTEXITCODE
}
$ErrorActionPreference = 'Stop'
if ($code -ne 0) { throw "Keel artifact authoring failed ($code). See Saved/Logs/KeelArtifactsBuild.log." }
Get-Content (Join-Path $projectRoot 'Art/Export/MapKit/keel_artifacts_report.txt')
