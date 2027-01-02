# Author and check Keel's loop 4 gravity-lift pad (Art/blender/build_keel_loop4_artifacts.py). Import with ImportKeelLoop4Artifacts.bat
# afterward. -BlenderExe overrides the search.
param([string]$BlenderExe = '')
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
$log = Join-Path $logRoot 'KeelLoop4ArtifactsBuild.log'
# The check runs in Blender's own Python, so the desktop needs no other. Blender writes harmless notes to stderr, which
# Windows PowerShell would turn into a stop: judge by the exit codes.
$ErrorActionPreference = 'Continue'
& $BlenderExe --background --factory-startup --python-exit-code 1 --python (Join-Path $projectRoot 'Art/blender/build_keel_loop4_artifacts.py') *> $log
$code = $LASTEXITCODE
if ($code -eq 0) {
    & $BlenderExe --background --factory-startup --python-exit-code 1 --python (Join-Path $projectRoot 'Tools/check_keel_loop4_artifacts.py') *>> $log
    $code = $LASTEXITCODE
}
$ErrorActionPreference = 'Stop'
if ($code -ne 0) { throw "Keel loop 4 artifact authoring or its check failed ($code). See Saved/Logs/KeelLoop4ArtifactsBuild.log." }
Get-Content (Join-Path $projectRoot 'Art/Export/MapKit/keel_loop4_artifacts_report.txt')
Write-Host 'Check: RESULT OK (table in Saved/Logs/KeelLoop4ArtifactsBuild.log)'
