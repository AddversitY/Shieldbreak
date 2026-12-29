# Desktop only, after the approved build. See docs/playtests/2026-12-28_keel_space_windows/README.md.
param([ValidateSet("Windows", "Bisect", "Bots")] [string]$Mode = "Windows")

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$editor = Join-Path $env:USERPROFILE "Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
$logs = Join-Path $root "Saved\Logs"
$batch = Get-Date -Format "yyyyMMdd-HHmmss"
$folder = Join-Path $logs "Keel-$Mode-$batch"
New-Item -ItemType Directory -Path $folder | Out-Null
Write-Host "Writing reports and engine logs to $folder"

$cases = [ordered]@{ default = "" }
if ($Mode -eq "Bots") {
    $fixture = "-windowed -ResX=1280 -ResY=720 -ForceRes -SBTestFilter=`"Bot match sanity`""
    $report = Join-Path $logs "SelfTest-Filtered.txt"
    $pattern = '(?m)^INFO\s+average ([0-9.]+) FPS over .* with 4 bots'
    $resolution = "1280x720"
} else {
    $fixture = "-windowed -ResX=1920 -ResY=1080 -ForceRes -SBShots -SBHeroShots -SBCleanShots"
    $report = Join-Path $logs "SelfTest-Shots.txt"
    $pattern = '(?m)^INFO\s+fixed-view FPS ([0-9.]+) over '
    $resolution = "1920x1080"
    if ($Mode -eq "Bisect") {
        $cases["notrim"] = "-SBNoKeelFpsTrim"
        $cases["prior"] = "-SBNoKeelRoughFix"
        $cases["both"] = "-SBNoKeelFpsTrim -SBNoKeelRoughFix"
        $cases["oldlamps"] = "-SBKeelOldLamps"
    } else {
        if (!(Test-Path -LiteralPath "$root\Content\Shieldbreak\Art\Keel\M_SB_KeelPhotoSpace.uasset")) {
            throw "Build PhotoSpace before measuring the window selections."
        }
        $cases["photo"] = "-SBKeelPhotoSpace"
        $cases["painted"] = "-SBKeelPaintedSpace"
        $cases["off"] = "-SBKeelSpaceOff"
    }
}

# The fixtures reuse a shared report. Preserve earlier work and require a new report for each launch.
if (Test-Path -LiteralPath $report) { Move-Item -LiteralPath $report -Destination "$folder\previous.txt" }
$results = @()
foreach ($run in 1..3) {
    foreach ($case in $cases.Keys) {
        $tag = "$case$run" + (Get-Date -Format "MMddHHmmss")
        $log = "$folder\$tag.log"
        $arguments = @(
            "`"$root\Shieldbreak.uproject`"", '"/Engine/Maps/Entry?Map=Keel?Mode=Slayer"',
            "-game -log -SBSelfTest", $fixture, "-abslog=`"$log`""
        )
        # The default has no flags. Start-Process can reject an empty argument, so add them only when there are some.
        if ($cases[$case]) { $arguments += $cases[$case] }
        if ($Mode -ne "Bots") { $arguments += "-SBShotTag=$tag" }
        Write-Host "$tag $fixture $($cases[$case])"
        $process = Start-Process -FilePath $editor -ArgumentList $arguments -Wait -PassThru
        if ($process.ExitCode -ne 0 -or !(Test-Path -LiteralPath $report)) {
            throw "$tag failed or produced no report. See $log"
        }
        Move-Item -LiteralPath $report -Destination "$folder\$tag.txt"
        $body = Get-Content -LiteralPath "$folder\$tag.txt" -Raw
        if ($Mode -ne "Bots" -and $body -notmatch "screenshot keel_${tag}_") { throw "Wrong shot report for $tag" }
        $measurements = [regex]::Matches([string]$body, $pattern)
        if ($measurements.Count -ne 1 -or $body -notmatch 'RESULT\s+\d+ passed, 0 failed') {
            throw "Failed or missing measurement. Check $folder\$tag.txt"
        }
        # The report names the windows it measured. A photo run that fell back is not a photo result.
        if ($body -match 'Keel windows: .*FALLBACK.*') { throw "$tag did not show the requested windows. $($Matches[0])" }
        $fps = [double]$measurements[0].Groups[1].Value
        $results += [pscustomobject]@{
            Fixture = $Mode
            Resolution = $resolution
            Selection = $case
            Flags = $cases[$case]
            Run = $run
            FPS = $fps
            Tag = $tag
        }
        $results | Export-Csv "$folder\runs.csv" -NoTypeInformation
    }
}

$summary = foreach ($case in $cases.Keys) {
    $values = @($results | Where-Object { $_.Selection -eq $case } | Select-Object -ExpandProperty FPS)
    [pscustomobject]@{
        Selection = $case
        Resolution = $resolution
        Run1 = $values[0]
        Run2 = $values[1]
        Run3 = $values[2]
        Median = ($values | Sort-Object)[1]
    }
}
$summary | Export-Csv "$folder\medians.csv" -NoTypeInformation
$summary | Format-Table -AutoSize
