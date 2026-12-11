<#
.SYNOPSIS
  Fixed-camera frame-time capture: holds one -SBShots view (default Keel 11_hero_breach) for a warmup and a CSV
  profile, then validates camera, bot count and sampled interval with Tools\validate_view_capture.py.

.DESCRIPTION
  Benchmark instrumentation, not product code. Run it in a tree that is <product SHA> plus exactly the
  view-capture instrumentation commit (see docs/playtests/2026-12-11_keel_view11_capture/README.md), after
  Tools\BuildEditor.bat, and only while holding the shared desktop claim. Exits non-zero on a wrong or fallback
  camera, missing camera metadata, wrong bot count, wrong frame count or interval, timeout, or a dirty tree.

  Compare two validated runs:
    & <UE python> Tools\validate_view_capture.py compare Saved\Logs\ViewCapture-<base>.json <candidate tree>\Saved\Logs\ViewCapture-<cand>.json

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File Tools\CaptureViewFrameTime.ps1 -Tag c6e0009-base -ProductSha c6e00098aa9190eed810af370fd578d02e652736
.EXAMPLE
  powershell -ExecutionPolicy Bypass -File Tools\CaptureViewFrameTime.ps1 -Tag c6e0009-base -ProductSha c6e0009 -DryRun
#>
param(
    [Parameter(Mandatory = $true)][string]$Tag,
    # The unmodified product commit this tree is built from; outside docs/, HEAD may add only the instrumentation.
    [Parameter(Mandatory = $true)][string]$ProductSha,
    [string]$View = "11_hero_breach",
    # From/LookAt pin, exactly as the view table writes it (view 11 in ShieldbreakSelfTest.cpp BuildShotSteps).
    [string]$From = "-700/2500/820",
    [string]$At = "1200/3600/1050",
    [int]$Bots = 0,
    [double]$Warmup = 30,
    [int]$Frames = 9000,
    [string]$Map = "Keel",
    [int]$TimeoutSeconds = 900,
    [string]$ExecCmds = "",
    [switch]$OnScreen,          # default is -RenderOffscreen, as in the four-bot spawn captures
    [switch]$DryRun,            # print the invocation and git facts, launch nothing
    [string]$UnrealRoot = "$env:USERPROFILE\Epic Games\UE_5.8"
)

$ErrorActionPreference = "Stop"
$Root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$Project = Join-Path $Root "Shieldbreak.uproject"
$Logs = Join-Path $Root "Saved\Logs"
$Editor = Join-Path $UnrealRoot "Engine\Binaries\Win64\UnrealEditor.exe"
$Python = Join-Path $UnrealRoot "Engine\Binaries\ThirdParty\Python3\Win64\python.exe"
$Validator = Join-Path $PSScriptRoot "validate_view_capture.py"
$Dll = Join-Path $Root "Binaries\Win64\UnrealEditor-Shieldbreak.dll"

function Fail([string]$Message) {
    Write-Host "CAPTURE FAILED: $Message"
    exit 2
}

if ($Tag -notmatch '^[A-Za-z0-9._-]+$') { Fail "tag '$Tag' must be letters, digits, '.', '_' or '-'" }
foreach ($Pin in @($From, $At)) {
    if ($Pin -notmatch '^-?\d+(\.\d+)?/-?\d+(\.\d+)?/-?\d+(\.\d+)?$') { Fail "pin '$Pin' must be X/Y/Z" }
}

# --- Provenance: product SHA, instrumentation identity, clean tree.
function Git([string[]]$GitArgs) {
    $Out = & git -C $Root @GitArgs
    if ($LASTEXITCODE -ne 0 -or $null -eq $Out) { Fail "git $($GitArgs -join ' ') failed" }
    return ($Out -join "`n").Trim()
}
$Head = Git @("rev-parse", "HEAD")
$Product = Git @("rev-parse", "--verify", "${ProductSha}^{commit}")
& git -C $Root merge-base --is-ancestor $Product HEAD
if ($LASTEXITCODE -ne 0) { Fail "product $Product is not an ancestor of HEAD $Head" }
# Outside docs/, HEAD may differ from the product only by exactly these instrumentation files.
$Instrumentation = @(
    "Source/Shieldbreak/Test/ShieldbreakSelfTest.cpp",
    "Source/Shieldbreak/Test/ShieldbreakSelfTest.h",
    "Source/Shieldbreak/Test/ShieldbreakViewCapture.cpp",
    "Tools/CaptureViewFrameTime.ps1",
    "Tools/tests/test_validate_view_capture.py",
    "Tools/validate_view_capture.py"
)
$Changed = @(& git -C $Root diff --name-only $Product HEAD | Where-Object { $_ -and -not $_.StartsWith("docs/") })
$Extra = @($Changed | Where-Object { $Instrumentation -notcontains $_ })
$Missing = @($Instrumentation | Where-Object { $Changed -notcontains $_ })
if ($Extra.Count -gt 0) { Fail "HEAD changes more than the instrumentation (outside docs/): $($Extra -join ' ')" }
if ($Missing.Count -gt 0) { Fail "HEAD lacks instrumentation files: $($Missing -join ' ')" }
$Dirty = & git -C $Root status --porcelain --untracked-files=no -- Source Config Tools Content Shieldbreak.uproject
if ($Dirty) { Fail "tracked changes in Source/Config/Tools/Content:`n$($Dirty -join "`n")" }
# Content-only identity of the instrumentation: identical for every product SHA it is applied to.
$PatchId = ((& git -C $Root diff $Product HEAD -- @Instrumentation | & git -C $Root patch-id --stable) -split ' ')[0]
if (-not $PatchId) { Fail "could not compute the instrumentation patch-id" }
$InstrumentedFiles = $Instrumentation -join ' '

$GameArgs = @(
    "`"$Project`"", "`"/Engine/Maps/Entry?Map=${Map}?Mode=Slayer`"",
    "-game", "-windowed", "-ResX=1280", "-ResY=720", "-unattended", "-NoSplash", "-log",
    "-abslog=`"$Logs\ViewCapture-$Tag.log`"",
    "-SBSelfTest", "-SBShots", "-SBHeroShots", "-SBCleanShots", "-SBNoHelp", "-SBShotTag=$Tag",
    "-SBViewCapture=$View", "-SBViewFrom=$From", "-SBViewAt=$At",
    "-SBCaptureBots=$Bots", "-SBCaptureWarmup=$Warmup", "-SBCaptureFrames=$Frames"
)
if (-not $OnScreen) { $GameArgs += "-RenderOffscreen" }
if ($ExecCmds) { $GameArgs += "-ExecCmds=`"$ExecCmds`"" }

Write-Host "product    $Product"
Write-Host "head       $Head (instrumentation patch-id ${PatchId}: ${InstrumentedFiles})"
Write-Host "dll        $(if (Test-Path $Dll) { (Get-Item $Dll).LastWriteTime.ToString('s') } else { 'missing' })"
Write-Host "invocation `"$Editor`" $($GameArgs -join ' ')"
if ($DryRun) { Write-Host "dry run: nothing launched"; exit 0 }

if (-not (Test-Path $Editor)) { Fail "no editor at $Editor" }
if (-not (Test-Path $Dll)) { Fail "no game module at $Dll; run Tools\BuildEditor.bat for HEAD first" }
New-Item -ItemType Directory -Force -Path $Logs | Out-Null
$Report = Join-Path $Logs "SelfTest-ViewCapture.txt"
Remove-Item -Force -ErrorAction SilentlyContinue $Report

$Start = Get-Date
$Process = Start-Process -FilePath $Editor -ArgumentList $GameArgs -PassThru
if (-not $Process.WaitForExit($TimeoutSeconds * 1000)) {
    Stop-Process -Id $Process.Id -Force -ErrorAction SilentlyContinue
    Fail "editor still running after $TimeoutSeconds s (killed)"
}
Write-Host "editor exit $($Process.ExitCode) after $([int]((Get-Date) - $Start).TotalSeconds) s"
if (-not (Test-Path $Report)) { Fail "no report $Report (did -SBViewCapture reach the shot steps?)" }
$Kept = Join-Path $Logs "ViewCapture-$Tag.txt"
Move-Item -Force $Report $Kept

$FileLine = Select-String -Path $Kept -Pattern 'INFO\s+viewcapture csv .* file=(.*)$' | Select-Object -First 1
$Csv = if ($FileLine) { $FileLine.Matches[0].Groups[1].Value.Trim() } else { "" }
if (-not $Csv) { $Csv = Join-Path $Root "Saved\Profiling\CSV\missing-ViewCapture-$Tag.csv" }
$Json = Join-Path $Logs "ViewCapture-$Tag.json"
& $Python -I $Validator check --report $Kept --csv $Csv --view $View "--from=$From" "--at=$At" `
    --bots $Bots --frames $Frames --warmup $Warmup --map $Map.ToLower() `
    --product-sha $Product --instrumentation-sha $PatchId --json $Json
$Code = $LASTEXITCODE
Write-Host "report $Kept"
Write-Host "csv    $Csv"
Write-Host "json   $Json"
exit $Code
