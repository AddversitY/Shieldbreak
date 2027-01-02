# Run on the integrated desktop checkout after importing the Loop 5 assets and claiming the desktop.
# powershell -ExecutionPolicy Bypass -File Tools\VerifyKeelLoop5.ps1 -Build
# Pass -AutoSdkRoot for the desktop's existing AutoSDK setup, or leave UE_SDKS_ROOT inherited.
param(
    [string]$EngineRoot = "$env:USERPROFILE\Epic Games\UE_5.8",
    [string]$AutoSdkRoot,
    [string]$OutDir,
    [switch]$Build,
    [ValidateRange(1, 120)] [int]$TimeoutMinutes = 30
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$project = Join-Path $root 'Shieldbreak.uproject'
$engine = Join-Path $EngineRoot 'Engine'
$editor = Join-Path $engine 'Binaries\Win64\UnrealEditor.exe'
$gameLogs = Join-Path $root 'Saved\Logs'
$gameShots = Join-Path $root 'Saved\Screenshots\Shots'
$runTag = 'l5' + [guid]::NewGuid().ToString('N').Substring(0, 12)
$culture = [System.Globalization.CultureInfo]::InvariantCulture
$off = @('-SBNoKeelLoop5StructKit', '-SBNoKeelLoop5Materials', '-SBNoKeelLoop5Declutter', '-SBNoKeelLoop5Brightness')

if (!(Test-Path -LiteralPath $editor -PathType Leaf)) {
    throw "UnrealEditor.exe missing at $editor. Supply -EngineRoot for UE 5.8.4."
}
if (Get-Process -Name 'UnrealEditor', 'UnrealEditor-Cmd' -ErrorAction SilentlyContinue) {
    throw 'Close the running Unreal Editor before launching the sequential verification suite.'
}

# Unknown switches are silently ignored by the editor. Only accept the implementations in Game, outside the tests.
$gameSource = Get-ChildItem -LiteralPath (Join-Path $root 'Source\Shieldbreak\Game') -Recurse -File -Filter '*.cpp'
foreach ($flag in $off) {
    $literal = '"' + $flag.Substring(1) + '"'
    if (!($gameSource | Select-String -SimpleMatch -Pattern $literal -List | Select-Object -First 1)) {
        throw "Switch $flag is missing from the game source. Run this on the integrated Loop 5 checkout."
    }
}

if (!$OutDir) { $OutDir = Join-Path $root 'Saved\KeelLoop5' }
$runRoot = Join-Path $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutDir) $runTag
$summary = Join-Path $runRoot 'Summary.txt'
New-Item -ItemType Directory -Path $runRoot, $gameLogs -Force | Out-Null

function Write-Summary([string]$Line) {
    Add-Content -LiteralPath $summary -Value $Line -Encoding UTF8
    Write-Host $Line
}

function Invoke-EditorStep {
    param([string]$Id, [string]$ReportName, [string[]]$GameArgs)

    $report = Join-Path $gameLogs $ReportName
    if (Test-Path -LiteralPath $report) {
        Move-Item -LiteralPath $report -Destination (Join-Path $runRoot "$Id.previous.txt")
    }

    $log = Join-Path $runRoot "$Id.log"
    $arguments = @("`"$project`"") + $GameArgs + @('-game', '-log', '-unattended', '-SBSelfTest',
        "-SBShotTag=${runTag}_$Id", "-abslog=`"$log`"")
    Write-Summary "$Id $($GameArgs -join ' ')"
    $process = Start-Process -FilePath $editor -ArgumentList $arguments -PassThru
    try {
        $null = $process.Handle   # Keep ExitCode available on Windows PowerShell.
        if (!$process.WaitForExit($TimeoutMinutes * 60000)) {
            throw "$Id timed out after $TimeoutMinutes minutes. See $log."
        }
        if ($process.ExitCode -ne 0 -or !(Test-Path -LiteralPath $log)) {
            throw "$Id editor exit code $($process.ExitCode) or missing log. See $log."
        }
    }
    finally {
        if (!$process.HasExited) {
            Stop-Process -InputObject $process
            $process.WaitForExit()
        }
        $process.Dispose()
    }

    if (!(Test-Path -LiteralPath $report -PathType Leaf)) {
        throw "$Id did not produce a fresh $ReportName. See $log."
    }
    $archive = Join-Path $runRoot "$Id.txt"
    Move-Item -LiteralPath $report -Destination $archive
    $body = [string](Get-Content -LiteralPath $archive -Raw)
    $result = [regex]::Match($body, '(?m)^RESULT ([0-9]+) passed, ([0-9]+) failed\r?$')
    if (!$result.Success -or [int]$result.Groups[1].Value -lt 1 -or $result.Groups[2].Value -ne '0' -or
        (Select-String -LiteralPath $log -Pattern 'Fatal error:|Assertion failed:|Ensure condition failed:' -Quiet)) {
        throw "$Id self-test did not pass. See $archive and $log."
    }
    Write-Summary "$Id $($result.Value.TrimEnd())"
    return $body
}

function Get-Shot {
    param([string]$Id, [string]$View)
    $file = Join-Path $gameShots "keel_${runTag}_${Id}_$View.png"
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) {
        throw "$Id is missing $View. Expected $file."
    }

    # Read the PNG signature and IHDR dimensions, which also verify the fixed FPS viewport.
    $reader = [IO.BinaryReader]::new([IO.File]::OpenRead($file))
    try {
        $header = $reader.ReadBytes(24)
    }
    finally {
        $reader.Dispose()
    }
    $expectedHeader = '89-50-4E-47-0D-0A-1A-0A-00-00-00-0D-49-48-44-52-00-00-07-80-00-00-04-38'
    if ([BitConverter]::ToString($header) -ne $expectedHeader -or (Get-Item -LiteralPath $file).Length -le 33) {
        throw "$file is not a 1920x1080 PNG."
    }
    return $file
}

$keel = '"/Engine/Maps/Entry?Map=Keel?Mode=Slayer"'
$keelNoBots = '"/Engine/Maps/Entry?Map=Keel?Mode=Slayer?Bots=0"'
$small = @('-windowed', '-ResX=1280', '-ResY=720')
$large = @('-windowed', '-ResX=1920', '-ResY=1080', '-ForceRes')
$fixedView = @($keel) + $large + @('-SBShots', '-SBHeroShots', '-SBCleanShots')
$artifactViews = @($keelNoBots) + $large + @('-SBArtifactShots', '-SBCleanShots', '-SBTestFilter=artifacts')
$artifactNames = @('l5_vincent_view', 'l5_ceiling_overview', 'a01_keelstone_deck', 'a02_keelstone_trench',
    'a03_tourniquet_floor', 'a05_choir_ring', 'a09_semaphore_window')
$heroNames = @('6_hero_deck', '19_hero_louvres', '22_hero_ribs', '25_hero_reactor')
$cases = [ordered]@{ after = @(); before = $off }
$fps = @{ after = @(); before = @() }

Write-Summary "Keel Loop 5 verification $runRoot"
try {
    if ($Build) {
        $buildLog = Join-Path $runRoot 'build.log'
        $previousAutoSdk = $env:UE_SDKS_ROOT
        try {
            if ($AutoSdkRoot) { $env:UE_SDKS_ROOT = (Resolve-Path -LiteralPath $AutoSdkRoot).Path }
            & (Join-Path $engine 'Build\BatchFiles\Build.bat') ShieldbreakEditor Win64 Development "-Project=$project" `
                -WaitMutex -NoHotReload -MaxParallelActions=2 -Compiler=VisualStudio2022 2>&1 |
                Tee-Object -FilePath $buildLog
            if ($LASTEXITCODE -ne 0) { throw "Build failed with exit code $LASTEXITCODE. See $buildLog." }
        }
        finally {
            $env:UE_SDKS_ROOT = $previousAutoSdk
        }
    }

    $null = Invoke-EditorStep 'selftest-full' 'SelfTest.txt' $small
    $null = Invoke-EditorStep 'selftest-keel' 'SelfTest-Keel.txt' (@($keel) + $small)
    $null = Invoke-EditorStep 'selftest-keel-off' 'SelfTest-Keel.txt' (@($keel) + $small + $off)
    $null = Invoke-EditorStep 'traversal' 'SelfTest-Filtered.txt' (@($keel) + $small + '-SBTestFilter=traversal')

    foreach ($case in $cases.Keys) {
        $id = "capture-$case"
        $report = Invoke-EditorStep $id 'SelfTest-Filtered.txt' ($artifactViews + $cases[$case])
        $kitCheck = if ($case -eq 'after') { 'has five live visual-only mesh types' } else { 'is absent' }
        if ($report -notmatch "(?m)^PASS  Keel loop 5 structural kit $kitCheck\r?$") {
            throw "$id did not verify the expected structural kit state."
        }
        $finishCheck = if ($case -eq 'after') { 'are on the hull' } else { 'are absent' }
        if ($report -notmatch "(?m)^PASS  Keel loop 5 materials $finishCheck\r?$") {
            throw "$id did not verify the expected material state."
        }
        $ceilingCheck = if ($case -eq 'after') { 'leaves four even trusses and one landmark per room' } else { 'is off and the loop 4 ceiling is complete' }
        if ($report -notmatch "(?m)^PASS  Keel loop 5 declutter $ceilingCheck\r?$") {
            throw "$id did not verify the expected ceiling state."
        }
        $pairDir = Join-Path $runRoot $case
        New-Item -ItemType Directory -Path $pairDir | Out-Null
        foreach ($view in $artifactNames) {
            Move-Item -LiteralPath (Get-Shot $id $view) -Destination (Join-Path $pairDir "keel_${runTag}_$view.png")
        }
    }

    foreach ($run in 1..3) {
        foreach ($case in $cases.Keys) {
            $id = "fps-$case-$run"
            $report = Invoke-EditorStep $id 'SelfTest-Shots.txt' ($fixedView + $cases[$case])
            $sample = [regex]::Match($report, '(?m)^INFO\s+fixed-view FPS ([0-9]+(?:\.[0-9]+)?) over ([0-9]+(?:\.[0-9]+)?) s\r?$')
            if (!$sample.Success -or [decimal]::Parse($sample.Groups[2].Value, $culture) -lt 20) {
                throw "$id did not complete the 20-second FPS sample."
            }
            $value = [decimal]::Parse($sample.Groups[1].Value, $culture)
            if ($value -le 0) { throw "$id returned a nonpositive FPS sample." }
            $fixture = Get-Shot $id '3_spawn'
            Move-Item -LiteralPath $fixture -Destination (Join-Path $runRoot "$id-3_spawn.png")
            $fps[$case] += $value
            if ($run -eq 1) {
                $pairDir = Join-Path $runRoot $case
                foreach ($view in $heroNames) {
                    Move-Item -LiteralPath (Get-Shot $id $view) -Destination (Join-Path $pairDir "keel_${runTag}_$view.png")
                }
            }
        }
    }

    $onMedian = ($fps.after | Sort-Object)[1]
    $offMedian = ($fps.before | Sort-Object)[1]
    $delta = $onMedian - $offMedian
    Write-Summary "1080p fixed-view ALL ON median $($onMedian.ToString($culture)) FPS from $($fps.after -join ', ')"
    Write-Summary "1080p fixed-view ALL OFF median $($offMedian.ToString($culture)) FPS from $($fps.before -join ', ')"
    Write-Summary "ALL ON minus ALL OFF $($delta.ToString($culture)) FPS"
    Write-Summary "Paired screenshots and launch reports saved under $runRoot"
}
catch {
    Write-Summary "FAIL $($_.Exception.Message)"
    exit 1
}
