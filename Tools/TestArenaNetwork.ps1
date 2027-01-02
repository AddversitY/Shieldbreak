# Build the editor target first. Runs a real listen server and joining client without rendering.
# Headless execution keeps this regression usable on low-memory development PCs.
# -TestKeelFlagMismatch starts the client with all seven Keel collision switches off (mask 0x00 against the host's 0x7F)
# and requires it to rebuild to the host's collision, movement-base names and floor heights.
param(
    [string]$Map = 'Keel',
    [string]$EngineRoot = "$env:USERPROFILE\Epic Games\UE_5.8",
    [switch]$TestKeelFlagMismatch
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$projectFile = Join-Path $projectRoot 'Shieldbreak.uproject'
$editorExe = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor.exe'
$logRoot = Join-Path $projectRoot 'Saved\Logs'
if ($Map -notin @('Keel', 'Bastion', 'Sanctum', 'Creekbed', 'Spire', 'Crucible')) {
    throw "Unknown map: $Map"
}
$logName = "ArenaNetwork-$Map"
if ($TestKeelFlagMismatch) {
    if ($Map -ne 'Keel') { throw '-TestKeelFlagMismatch requires Keel.' }
    $logName += '-FlagMismatch'
}
New-Item -ItemType Directory -Force -Path $logRoot | Out-Null
$serverLog = Join-Path $logRoot "$logName-Server.log"
$clientLog = Join-Path $logRoot "$logName-Client.log"
foreach ($testLog in @($serverLog, $clientLog)) {
    if (Test-Path -LiteralPath $testLog) { Remove-Item -LiteralPath $testLog }
}
$serverProcess = $null
$clientProcess = $null
try {
    $serverArgs = "`"$projectFile`" /Engine/Maps/Entry?listen?Map=${Map}?Bots=1 -game -nullrhi -nosound -unattended -SBAutoShot=180 -SBAutoShotCount=1 -SBAutoShotInterval=1 -SBAutoQuit -abslog=`"$serverLog`""
    if ($TestKeelFlagMismatch) { $serverArgs += ' -SBKeelFlagParityTest' }
    $serverProcess = Start-Process $editorExe -ArgumentList $serverArgs -WindowStyle Hidden -PassThru
    $readyDeadline = (Get-Date).AddMinutes(4)
    do {
        Start-Sleep -Seconds 2
        $ready = (Test-Path $serverLog) -and (Select-String $serverLog -Pattern 'Game Engine Initialized' -Quiet)
        if ($serverProcess.HasExited) { throw 'Listen server exited before accepting a client.' }
        if ((Get-Date) -gt $readyDeadline) { throw 'Listen server startup timed out.' }
    } until ($ready)
    $clientArgs = "`"$projectFile`" 127.0.0.1 -game -nullrhi -nosound -unattended -SBAutoShot=30 -SBAutoShotCount=1 -SBAutoShotInterval=1 -SBAutoQuit -abslog=`"$clientLog`""
    if ($TestKeelFlagMismatch) { 
        $clientArgs += ' -SBKeelFlagParityTest -SBNoKeelTraversalFix -SBNoKeelDoorLandings -SBNoKeelB1 -SBNoKeelB2 -SBNoKeelB3 -SBNoKeelB4 -SBNoKeelB5'
    }
    $clientProcess = Start-Process $editorExe -ArgumentList $clientArgs -WindowStyle Hidden -PassThru
    Write-Output "Testing $Map (server $($serverProcess.Id), client $($clientProcess.Id))"
    if (!$clientProcess.WaitForExit(240000)) { throw 'Client test timed out.' }
    if ($clientProcess.ExitCode -ne 0) { throw "Client exited with $($clientProcess.ExitCode)." }
    $serverText = Get-Content -Raw $serverLog
    $clientText = Get-Content -Raw $clientLog
    if ($serverText -notmatch 'Join succeeded:' -or $clientText -notmatch 'Welcomed by server') {
        throw 'Client did not complete a network join.'
    }
    if ($clientText -notmatch "Built map $Map " -or $serverText -notmatch "Built map $Map ") {
        throw 'Server and client did not build the requested map.'
    }
    if ($clientText -notmatch 'AutoShot: requested') { throw 'Client did not finish its in-game observation period.' }
    $badReferences = 'SupportsObject:.*ShieldbreakArena.*NOT Supported|GetObjectFromNetGUID.*(Warning|Failed)|Unable to resolve.*(ShieldbreakArena|Piece_)|Stably named sub-object not found'
    if ($serverText -match $badReferences -or $clientText -match $badReferences) {
        throw 'Arena network reference regression detected. Inspect the server/client logs.'
    }
    if (($serverText + $clientText) -match 'Fatal error:|Assertion failed:|Ensure condition failed:') {
        throw 'An Unreal assertion occurred. Inspect the server/client logs.'
    }
    if ($TestKeelFlagMismatch) {
        if (($serverText + $clientText) -match 'Keel flag parity: FAIL') {
            throw 'A Keel build failed its collision checks. Inspect the server/client logs.'
        }
        $pattern = 'Keel flag parity: PASS flags=(?<flags>0x[0-9A-F]{8}) (?<collision>pieces=\d+ geometry=(?<geometry>[0-9A-F]{8}) bases=[0-9A-F]{8} floor=[0-9.,-]+)'
        $hostBuilds = [regex]::Matches($serverText, $pattern)
        $clientBuilds = [regex]::Matches($clientText, $pattern)
        if ($hostBuilds.Count -ne 1 -or $clientBuilds.Count -ne 2 -or
            $hostBuilds[0].Groups['flags'].Value -ne '0x0000007F' -or
            $clientBuilds[0].Groups['flags'].Value -ne '0x00000000' -or
            $clientBuilds[1].Groups['flags'].Value -ne '0x0000007F' -or
            $clientText -notmatch 'KeelLayoutFlags synced from server: 0x8000007F \(was 0x00000000\)') {
            throw 'The client did not rebuild Keel from the server flags after launching with every layout switch off.'
        }
        if ($clientBuilds[0].Groups['geometry'].Value -eq $hostBuilds[0].Groups['geometry'].Value) {
            throw 'The mismatched flags did not change Keel collision geometry.'
        }
        if ($clientBuilds[1].Groups['collision'].Value -ne $hostBuilds[0].Groups['collision'].Value) {
            throw 'Keel collision geometry, movement-base names or floor traces differ after sync.'
        }
        Write-Output 'PASS: the mismatched client rebuilt Keel and matched the server collision, movement-base names and floor traces.'
    }
    Write-Output "PASS: $Map client joined, built the same map, and ran for 30 game seconds without arena reference errors."
    Write-Output "Logs: $serverLog ; $clientLog"
}
finally {
    # Only stop the two processes started by this test, never another editor or game.
    foreach ($testProcess in @($clientProcess, $serverProcess)) {
        if ($testProcess -and !$testProcess.HasExited) { Stop-Process -Id $testProcess.Id }
    }
}
