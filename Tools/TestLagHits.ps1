# Build the editor target first. LOCAL SIMULATED LAG ONLY: two processes on this PC, not internet or 8-human testing.
#
# For each lag value, a listen server and one client play a fixed 36 second script on Crucible (-SBLagHitsTest). The
# client shoots the host, who strafes: standing still, then strafing too, then flicking onto the target. The script
# compares the hits the client saw with the shots the server refused and the rounds that really did damage.
#
# Lag is set with "NetEmulation.PktLag <ms>", a console command rather than a variable. It delays the packets a process
# SENDS, and both processes get it, so 60 means 60 ms each way: about 120 ms of ping plus frame time.
# Three checks per run stop a changed or missing command from passing as a real result:
#   1. the game reports whether NetEmulation.PktLag is registered in this engine build;
#   2. each log must contain the engine's own "PktLag set to <ms>" line;
#   3. the measured ping, when the engine reports one, must be at least the one-way lag.
#
# -LagCompMs repeats every lag value with server-side lag compensation (docs/LAG_COMPENSATION.md): 0 is off, anything
# else is the cap in ms. The default is off only. For the full comparison: -LagMs 0,60,75,120 -LagCompMs 0,120,150
param(
    [string]$EngineRoot = "$env:USERPROFILE\Epic Games\UE_5.8",
    [ValidateRange(0,500)][int[]]$LagMs = @(0, 60, 120),
    [ValidateRange(0,150)][int[]]$LagCompMs = @(0),
    [ValidateRange(1024,65533)][int]$Port = 17978
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$editor = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor.exe'
$project = Join-Path $projectRoot 'Shieldbreak.uproject'
$logs = Join-Path $projectRoot 'Saved\Logs'
$label = 'LOCAL SIMULATED LAG ONLY (not internet or 8-human testing)'
$reasons = @('rate', 'reload', 'ammo', 'origin', 'direction')
New-Item -ItemType Directory -Force -Path $logs | Out-Null

function Read-Log([string]$path) {
    if (Test-Path -LiteralPath $path) { return [string](Get-Content -Raw -LiteralPath $path) }
    return ''
}

function Wait-Marker($process, [string]$path, [string]$pattern, [int]$minutes) {
    $deadline = (Get-Date).AddMinutes($minutes)
    while ($true) {
        if ((Read-Log $path) -match $pattern) { return }
        if ($process.HasExited) { throw "Process exited before '$pattern': $path" }
        if ((Get-Date) -gt $deadline) { throw "Timed out waiting for '$pattern': $path" }
        Start-Sleep -Seconds 1
    }
}

function Wait-PortFree {
    $deadline = (Get-Date).AddSeconds(30)
    while (Get-NetUDPEndpoint -LocalPort $Port -ErrorAction SilentlyContinue) {
        if ((Get-Date) -gt $deadline) { throw "UDP port $Port is occupied." }
        Start-Sleep -Seconds 1
    }
}

function Invoke-LagRun([int]$lag, [int]$comp) {
    $run = if ($comp -gt 0) { "$lag-Comp$comp" } else { "$lag" }
    $compCommands = if ($comp -gt 0) { "sb.LagComp 1,sb.LagCompMaxMs $comp" } else { 'sb.LagComp 0' }
    $serverLog = Join-Path $logs "LagHits-$run-Server.log"
    $clientLog = Join-Path $logs "LagHits-$run-Client.log"
    foreach ($path in @($serverLog, $clientLog)) { if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path } }
    Wait-PortFree
    $server = $null
    $client = $null
    try {
        $common = '-game -nullrhi -nosound -unattended -SBLagHitsTest'
        $netCommands = "NetEmulation.PktLag $lag,t.MaxFPS 60"
        $serverArgs = "`"$project`" /Engine/Maps/Entry?listen?Map=Crucible?Mode=Slayer?Teams=1?Bots=0 -port=$Port $common -ExecCmds=`"$netCommands,$compCommands`" -abslog=`"$serverLog`""
        $server = Start-Process $editor -ArgumentList $serverArgs -WindowStyle Hidden -PassThru
        Wait-Marker $server $serverLog 'LagHits server ready' 5
        $clientArgs = "`"$project`" 127.0.0.1:$Port $common -ExecCmds=`"$netCommands`" -abslog=`"$clientLog`""
        $client = Start-Process $editor -ArgumentList $clientArgs -WindowStyle Hidden -PassThru
        Wait-Marker $client $clientLog 'LagHits client (done|failed)' 8
        Start-Sleep -Seconds 3 # the last delayed shots arrive and both logs are written out
    }
    finally {
        # Only the two processes started here, never another editor or game.
        foreach ($process in @($client, $server)) {
            if ($process -and !$process.HasExited) { Stop-Process -Id $process.Id; [void]$process.WaitForExit(15000) }
        }
    }

    $serverText = Read-Log $serverLog
    $clientText = Read-Log $clientLog
    foreach ($entry in @(@($serverLog, $serverText), @($clientLog, $clientText))) {
        if ($entry[1] -match 'Fatal error:|Assertion failed:|Ensure condition failed:') { throw "Unreal failure in $($entry[0])" }
        if ($entry[1] -notmatch 'LagHits NetEmulation\.PktLag registered=1') { throw "This engine build has no NetEmulation.PktLag command: $($entry[0])" }
        if ($entry[1] -notmatch "PktLag set to $lag\b") { throw "The engine did not confirm $lag ms of packet lag: $($entry[0])" }
    }
    $failure = [regex]::Match($clientText, 'LagHits client failed: [^\r\n]*')
    if ($failure.Success) { throw "$($failure.Value) See $clientLog" }
    # Replacing a player mid-run also replaces their gun and restarts the shot counter.
    foreach ($role in @('target', 'shooter')) {
        $placements = [regex]::Matches($serverText, "LagHits server placed $role=\S+ ok=(\d)")
        if ($placements.Count -ne 1 -or $placements[0].Groups[1].Value -ne '1') {
            throw "Expected one successful $role placement. See $serverLog"
        }
    }
    $done = [regex]::Match($clientText, 'LagHits client done ping=(\d+)')
    if (!$done.Success) { throw "Missing completion or ping sample. See $clientLog" }
    $ping = [int]$done.Groups[1].Value
    if ($ping -gt 0 -and $ping -lt $lag) { throw "Measured ping $ping ms is below the $lag ms one-way lag, so the lag was not applied." }

    $settings = [regex]::Match($serverText, 'LagHits server lag comp enabled=(-?\d+) cap=(-?\d+)')
    $expectedEnabled = [int]($comp -gt 0)
    if (!$settings.Success -or [int]$settings.Groups[1].Value -ne $expectedEnabled -or
        ($expectedEnabled -eq 1 -and [int]$settings.Groups[2].Value -ne $comp)) {
        throw "The server did not confirm lag compensation mode $comp. See $serverLog"
    }
    # A rewind attempt can still miss or hit live collision.
    $rewinds = [regex]::Matches($serverText, 'NetShot rewind ms=(\d+) weapon=\w+ shot=\d+ hit=([01])\b')
    $rewindStats = $rewinds | ForEach-Object { [int]$_.Groups[1].Value } | Measure-Object -Average -Maximum
    if ($comp -eq 0 -and $rewinds.Count -gt 0) { throw "Lag compensation is off, but shots were rewound. See $serverLog" }
    if ($comp -gt 0 -and $lag -gt 0 -and ($rewinds.Count -eq 0 -or $rewindStats.Maximum -le 0)) {
        throw "Lag compensation is on, but no positive rewind was logged. See $serverLog"
    }
    if ($rewinds.Count -gt 0 -and $rewindStats.Maximum -gt $comp) { throw "A shot was rewound $($rewindStats.Maximum) ms, past the $comp ms cap. See $serverLog" }
    $rewoundHits = @($rewinds | Where-Object { $_.Groups[2].Value -eq '1' }).Count
    $compLabel = if ($comp -gt 0) { "$comp" } else { 'off' }

    # Shots are matched by gun and shot number, which both sides count the same way.
    $refused = @{}
    foreach ($match in [regex]::Matches($serverText, 'NetShot reject reason=(\w+) weapon=(\w+) shot=(\d+)')) {
        $reason = $match.Groups[1].Value
        if ($reasons -notcontains $reason) { throw "Unknown reject reason '$reason' in $serverLog" }
        $key = "$($match.Groups[2].Value)#$($match.Groups[3].Value)"
        if ($refused.ContainsKey($key)) { throw "Duplicate rejection for shot $key in $serverLog" }
        $refused[$key] = $reason
    }
    $seen = @{}
    $phaseRows = @()
    $phase = $null
    foreach ($match in [regex]::Matches($clientText, 'LagHits client phase=(\w+)|NetShot client hit weapon=(\w+) shot=(\d+)')) {
        if ($match.Groups[1].Success) {
            $phase = [pscustomobject]@{ 'Lag each way (ms)' = $lag; 'Lag comp (ms)' = $compLabel; Phase = $match.Groups[1].Value; 'Client saw hit' = 0; 'Server refused' = 0 }
            $phaseRows += $phase
            continue
        }
        $key = "$($match.Groups[2].Value)#$($match.Groups[3].Value)"
        if ($seen.ContainsKey($key)) { throw "Shot $key appears twice, so shots can't be matched. See $clientLog" }
        $seen[$key] = $true
        if ($phase) {
            $phase.'Client saw hit'++
            if ($refused.ContainsKey($key)) { $phase.'Server refused'++ }
        }
    }
    if (($phaseRows.Phase -join ',') -ne 'track,strafe,flick') { throw "Unexpected or incomplete test phases. See $clientLog" }
    if ($seen.Count -eq 0) { throw "The client never saw a hit, so there is nothing to measure. See $clientLog" }

    $seenRefused = @($seen.Keys | Where-Object { $refused.ContainsKey($_) })
    $landed = [regex]::Matches($serverText, 'LagHits server landed ').Count
    $row = [ordered]@{
        'Lag each way (ms)' = $lag
        'Lag comp (ms)' = $compLabel
        'Avg rewind (ms)' = $(if ($rewinds.Count -gt 0) { [math]::Round($rewindStats.Average) } else { 0 })
        'Rewound hits' = $rewoundHits
        'Ping (ms)' = $(if ($ping -gt 0) { "$ping" } else { 'n/a' })
        'Client saw hit' = $seen.Count
        'Server refused' = $seenRefused.Count
        'Refused %' = [math]::Round(100.0 * $seenRefused.Count / $seen.Count, 1)
    }
    foreach ($reason in $reasons) { $row[$reason] = @($seenRefused | Where-Object { $refused[$_] -eq $reason }).Count }
    $row['Did damage'] = $landed
    $row['Saw minus damage'] = $seen.Count - $landed
    $row['All refusals'] = $refused.Count
    return [pscustomobject]@{ Row = [pscustomobject]$row; Phases = $phaseRows }
}

$results = @()
foreach ($lag in $LagMs) {
    foreach ($comp in $LagCompMs) {
        Write-Host "Running $lag ms each way, lag compensation $(if ($comp -gt 0) { "capped at $comp ms" } else { 'off' }) (local, simulated)..."
        $results += Invoke-LagRun $lag $comp
    }
}

# Automatic table selection can omit all properties after the tenth.
$totals = @('Lag each way (ms)', 'Lag comp (ms)', 'Avg rewind (ms)', 'Rewound hits', 'Ping (ms)', 'Client saw hit', 'Server refused', 'Refused %', 'Did damage', 'Saw minus damage', 'All refusals')
$breakdown = @('Lag each way (ms)', 'Lag comp (ms)') + $reasons
$summary = @(
    "==== $label ===="
    ($results | ForEach-Object { $_.Row } | Format-Table -Property $totals -AutoSize | Out-String -Width 240).Trim()
    ''
    'Refused client hits by reason:'
    ($results | ForEach-Object { $_.Row } | Format-Table -Property $breakdown -AutoSize | Out-String -Width 240).Trim()
    ''
    'By phase:'
    ($results | ForEach-Object { $_.Phases } | Format-Table -AutoSize | Out-String -Width 240).Trim()
    ''
    'Server refused and the five reasons count only shots the client saw hit. All refusals also includes its misses.'
    'Did damage counts every round that hurt the target, including any the client saw miss. Saw minus damage is therefore'
    'a net figure: what is left after refusals is mostly rounds that missed because the server had the target elsewhere.'
    "==== $label ===="
)
$summaryPath = Join-Path $logs 'LagHits-Summary.txt'
$summary | Set-Content -LiteralPath $summaryPath -Encoding UTF8
$summary | Write-Output
Write-Output "Reports: $summaryPath ; $(Join-Path $logs 'LagHits-<run>-Server.log') ; $(Join-Path $logs 'LagHits-<run>-Client.log')"
