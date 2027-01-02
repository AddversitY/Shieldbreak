# Build the editor target first. Runs two headless local processes per setting, one setting at a time.
param(
    [string]$EngineRoot = "$env:USERPROFILE\Epic Games\UE_5.8",
    [ValidateRange(40,100)][int]$LagMs = 60,
    [ValidateRange(0,30)][int]$JitterMs = 10,
    [ValidateRange(1024,65533)][int]$Port = 17979
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$editor = Join-Path $EngineRoot 'Engine/Binaries/Win64/UnrealEditor.exe'
$project = Join-Path $projectRoot 'Shieldbreak.uproject'
if (!(Test-Path -LiteralPath $editor -PathType Leaf)) { throw "Editor not found at $editor" }
$timestamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
$logRoot = Join-Path $projectRoot "Saved/Logs/LagCompSim-$timestamp-$PID"
New-Item -ItemType Directory -Path $logRoot | Out-Null
Write-Host "Local listen-server test reports in $logRoot"

function Read-TestLog([string]$Path) {
    if (Test-Path -LiteralPath $Path) { return [string](Get-Content -Raw -LiteralPath $Path) }
    return ''
}

function Wait-TestMarker($Process, [string]$Path, [string]$Pattern, [int]$TimeoutSeconds) {
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    do {
        $contents = Read-TestLog $Path
        if ($contents -match 'LagCompSim FAIL:|Fatal error:|Assertion failed:|Ensure condition failed:') {
            throw "Unreal or fixture failure in $Path"
        }
        if ($contents -match $Pattern) { return }
        if ($Process.HasExited) { throw "Process exited before '$Pattern' in $Path" }
        Start-Sleep -Milliseconds 250
    } while ((Get-Date) -lt $deadline)
    throw "Timed out waiting for '$Pattern' in $Path"
}

function Invoke-LagCompRun([int]$Delay, [int]$Jitter, [int]$Comp) {
    $name = "lag$Delay-jitter$Jitter-comp$Comp"
    Write-Host "Running $name on loopback"
    $hostLog = Join-Path $logRoot "$name-host.log"
    $clientLog = Join-Path $logRoot "$name-client.log"
    if (Get-NetUDPEndpoint -LocalPort $Port -ErrorAction SilentlyContinue) { throw "UDP port $Port is occupied." }
    $server = $null
    $client = $null
    try {
        $common = '-game -nullrhi -nosound -unattended -SBLagCompSimTest'
        $net = "NetEmulation.Off,NetEmulation.PktLag $Delay,NetEmulation.PktLagVariance $Jitter,t.MaxFPS 60,sb.AimAssist 0"
        $serverArgs = "`"$project`" /Engine/Maps/Entry?listen?Map=Crucible?Mode=Slayer?Teams=1?Bots=0 -port=$Port $common -ExecCmds=`"$net,sb.LagComp $Comp,sb.LagCompMaxMs 150,sb.LagCompBiasMs 0`" -abslog=`"$hostLog`""
        $server = Start-Process $editor -ArgumentList $serverArgs -PassThru
        Wait-TestMarker $server $hostLog 'LagCompSim server ready' 240
        Wait-TestMarker $server $hostLog 'Game Engine Initialized' 240
        $clientArgs = "`"$project`" 127.0.0.1:$Port $common -ExecCmds=`"$net`" -abslog=`"$clientLog`""
        $client = Start-Process $editor -ArgumentList $clientArgs -PassThru
        Wait-TestMarker $client $clientLog 'LagCompSim client done shots=30\b' 240
        Wait-TestMarker $server $hostLog 'LagCompSim server shot=30\b' 15
    }
    finally {
        foreach ($process in @($client, $server)) {
            if ($process -and !$process.HasExited) {
                Stop-Process -InputObject $process -ErrorAction SilentlyContinue
            }
        }
        foreach ($process in @($client, $server)) {
            if ($process -and !$process.WaitForExit(10000)) { throw "Test process $($process.Id) did not stop." }
        }
    }

    $hostText = Read-TestLog $hostLog
    $clientText = Read-TestLog $clientLog
    foreach ($contents in @($hostText, $clientText)) {
        if ($contents -match 'LagCompSim FAIL:|Fatal error:|Assertion failed:|Ensure condition failed:') {
            throw "Unreal or fixture failure for $name. See $logRoot"
        }
        if ($contents -notmatch "PktLag set to $Delay\b" -or $contents -notmatch "PktLagVariance set to $Jitter\b") {
            throw "Packet emulation settings were not confirmed on both processes for $name. See $logRoot"
        }
    }
    if ($hostText -notmatch 'Join succeeded:' -or $clientText -notmatch 'Welcomed by server' -or
        $hostText -notmatch "LagCompSim server placed mode=$Comp cap=150 bias=0\b") {
        throw "Join or authoritative lag compensation settings were not confirmed for $name. See $logRoot"
    }

    $clientShots = [regex]::Matches($clientText, 'LagCompSim client shot=(\d+) seen=([01])\b')
    $serverShots = [regex]::Matches($hostText, 'LagCompSim server shot=(\d+) accepted=([01]) damage=([01]) pingMs=([0-9.]+) rewindMs=([0-9.]+) historicalHit=([01])\b')
    if ($clientShots.Count -ne 30 -or $serverShots.Count -ne 30) {
        throw "Expected 30 shots on each process for $name. See $logRoot"
    }
    $invariant = [Globalization.CultureInfo]::InvariantCulture
    $rows = for ($i = 0; $i -lt 30; $i++) {
        $shot = $i + 1
        $view = $clientShots[$i].Groups
        $authority = $serverShots[$i].Groups
        if ([int]$view[1].Value -ne $shot -or [int]$authority[1].Value -ne $shot) {
            throw "Shot sequence diverged at shot $shot for $name. See $logRoot"
        }
        [pscustomobject]@{
            Shot = $shot
            Aim = if ($shot % 5 -eq 0) { 'clear-miss' } else { 'track' }
            ClientHit = [int]$view[2].Value
            Accepted = [int]$authority[2].Value
            Damage = [int]$authority[3].Value
            PingMs = [double]::Parse($authority[4].Value, $invariant)
            RewindMs = [double]::Parse($authority[5].Value, $invariant)
            HistoricalHit = [int]$authority[6].Value
        }
    }
    $rows | Export-Csv -LiteralPath (Join-Path $logRoot "$name-shots.csv") -NoTypeInformation
    $clientHits = @($rows | Where-Object ClientHit -eq 1).Count
    $confirmed = @($rows | Where-Object { $_.ClientHit -and $_.Damage }).Count
    $trackDamage = @($rows | Where-Object { $_.Aim -eq 'track' -and $_.Damage }).Count
    $rewind = $rows.RewindMs | Measure-Object -Maximum
    return [pscustomobject]@{
        LagMs = $Delay
        JitterMs = $Jitter
        Comp = $Comp
        MeanPingMs = [math]::Round(($rows.PingMs | Measure-Object -Average).Average, 1)
        MaxRewindMs = $rewind.Maximum
        HistoricalDamage = @($rows | Where-Object { $_.HistoricalHit -and $_.Damage }).Count
        ClientHits = $clientHits
        Confirmed = $confirmed
        ConfirmationPct = if ($clientHits) { [math]::Round(100 * $confirmed / $clientHits, 1) } else { 0 }
        TrackDamage = $trackDamage
        TrackAccuracyPct = [math]::Round(100 * $trackDamage / 24, 1)
        GhostMisses = @($rows | Where-Object { $_.ClientHit -and $_.Accepted -and !$_.Damage }).Count
        GhostHits = @($rows | Where-Object { !$_.ClientHit -and $_.Damage }).Count
        Rejected = @($rows | Where-Object Accepted -eq 0).Count
        ClearMissErrors = @($rows | Where-Object { $_.Aim -eq 'clear-miss' -and ($_.ClientHit -or $_.Damage) }).Count
        TrackClientHits = @($rows | Where-Object { $_.Aim -eq 'track' -and $_.ClientHit }).Count
    }
}

$cleanOff = Invoke-LagCompRun 0 0 0
$cleanOn = Invoke-LagCompRun 0 0 1
$laggedOff = Invoke-LagCompRun $LagMs $JitterMs 0
$laggedOn = Invoke-LagCompRun $LagMs $JitterMs 1
$results = @($cleanOff, $cleanOn, $laggedOff, $laggedOn)
$summary = Join-Path $logRoot 'Summary.csv'
$results | Export-Csv -LiteralPath $summary -NoTypeInformation
$columns = @('LagMs', 'JitterMs', 'Comp', 'MeanPingMs', 'MaxRewindMs', 'HistoricalDamage', 'TrackAccuracyPct',
    'Confirmed', 'ConfirmationPct', 'GhostMisses', 'GhostHits', 'Rejected')
$results | Format-Table -Property $columns -AutoSize | Out-String -Width 240 | Write-Output

$failures = @()
foreach ($row in $results) {
    $case = "lag=$($row.LagMs) jitter=$($row.JitterMs) mode=$($row.Comp)"
    if ($row.TrackClientHits -lt 22 -or $row.Rejected -ne 0 -or $row.ClearMissErrors -ne 0) {
        $failures += "Invalid shot controls for $case"
    }
    if (($row.LagMs -eq 0 -and $row.MeanPingMs -gt 50) -or ($row.LagMs -gt 0 -and $row.MeanPingMs -lt (1.5 * $row.LagMs))) {
        $failures += "Unexpected authoritative ping for $case"
    }
    if (($row.Comp -eq 0 -and ($row.MaxRewindMs -ne 0 -or $row.HistoricalDamage -ne 0)) -or $row.MaxRewindMs -gt 150 -or
        ($row.Comp -eq 1 -and $row.LagMs -gt 0 -and ($row.MaxRewindMs -le 0 -or $row.HistoricalDamage -eq 0))) {
        $failures += "Unexpected rewind use for $case"
    }
}
if ($cleanOff.Confirmed -lt 22 -or $cleanOn.Confirmed -lt 22 -or [math]::Abs($cleanOff.Confirmed - $cleanOn.Confirmed) -gt 2) {
    $failures += 'No-delay confirmation was low or changed by more than two shots'
}
if (($laggedOff.GhostMisses - $laggedOn.GhostMisses) -lt 3 -or ($laggedOn.Confirmed - $laggedOff.Confirmed) -lt 3 -or
    $laggedOn.GhostHits -gt $laggedOff.GhostHits) {
    $failures += 'Lagged compensation did not recover at least three confirmations while reducing ghost misses without increasing ghost hits'
}
if ($failures.Count) { throw "FAIL. $($failures -join '. '). See $summary" }
Write-Output "PASS. Lagged client confirmations improved, ghost misses fell, and the no-delay cases stayed within tolerance. See $summary"
