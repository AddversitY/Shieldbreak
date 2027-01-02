# Desktop only (DESKTOP-888HMR5, UE 5.8). Keel loop 2 verification: self-tests, Keel traversal, artifacts, 1080p fixed-view FPS
# with and without the Blender artifacts, and before/after screenshots. Runs everything one at a time.
#
#   powershell -ExecutionPolicy Bypass -File Tools\VerifyKeelLoop2.ps1 -Build
#
# Claim the desktop in docs\COORDINATION.md first. Import the artifacts first (Tools\ImportKeelArtifacts.bat, ImportKeelLoop3Artifacts.bat).
#
# Resumable: run the same command again and every step that already passed is reused, as long as the commit, the editor
# module, the artifact assets and the step's arguments are unchanged. Failed or unfinished steps run again. -Force reruns
# everything. Uncommitted source edits are only noticed once they are built.
#
# Output (-OutDir, default Saved\KeelLoop2):
#   summary.txt, steps.csv, reports\, logs\, state\
#   screenshots\after             everything on (default flags), with the 12 artifact cameras (a01 to a12)
#   screenshots\before-noartifacts  -SBNoKeelArtifacts, from the same cameras
#   screenshots\before-nolayout     -SBNoKeelB1 .. -SBNoKeelB5 together
#   screenshots\before-b1 .. b5     one -SBNoKeelBn at a time (skipped with -SkipPerB)
# It does not cover the network: run Tools\TestArenaNetwork.ps1 with and without -TestKeelFlagMismatch as well.
# Pair two of them with Tools\CompareShots.ps1 -BeforeDir <before> -AfterDir <after> -Out <folder>.
#
# The "before" runs are for pictures only: checks that fail there because a feature is off are not counted.
# Exit code: 0 when every counted step passed and both FPS medians reach the target, otherwise 1.
param(
    [string]$OutDir = "",
    [switch]$Build,                  # build ShieldbreakEditor first (-MaxParallelActions=2)
    [switch]$Force,                  # ignore earlier results
    [switch]$SkipScreenshots,        # no extra "before" runs
    [switch]$SkipPerB,               # only the all-off layout "before" set
    [ValidateRange(1, 20)] [int]$Runs = 3,
    [double]$MinFps = 78.1,
    [int]$TimeoutMinutes = 30,       # per launch; a first run can spend a long time on shaders
    [string]$ExtraArgs = "",         # added to every screenshot and FPS launch (e.g. -SBSpaceShots)
    [string]$EditorExe = ""
)

$ErrorActionPreference = "Stop"
$invariant = [System.Globalization.CultureInfo]::InvariantCulture

$root = Split-Path -Parent $PSScriptRoot
$engine = Join-Path $env:USERPROFILE "Epic Games\UE_5.8\Engine"
if (!$EditorExe) { $EditorExe = Join-Path $engine "Binaries\Win64\UnrealEditor.exe" }
if (!(Test-Path -LiteralPath $EditorExe)) { throw "Editor not found: $EditorExe" }
$project = Join-Path $root "Shieldbreak.uproject"
$saved = Join-Path $root "Saved"
$logs = Join-Path $saved "Logs"
$shotSource = Join-Path $saved "Screenshots\Shots"

if (!$OutDir) { $OutDir = Join-Path $saved "KeelLoop2" }
$OutDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutDir)
foreach ($sub in "reports", "logs", "state", "screenshots") {
    New-Item -ItemType Directory -Path (Join-Path $OutDir $sub) -Force | Out-Null
}
New-Item -ItemType Directory -Path $logs -Force | Out-Null

if (Get-Process -Name "UnrealEditor", "UnrealEditor-Cmd" -ErrorAction SilentlyContinue) {
    throw "Unreal is already running. Close it first: it would share the report files and skew FPS."
}

if ($Build) {
    $buildLog = Join-Path $OutDir "logs\build.log"
    Write-Host "Building ShieldbreakEditor (log: $buildLog)"
    & (Join-Path $engine "Build\BatchFiles\Build.bat") ShieldbreakEditor Win64 Development "-Project=$project" -WaitMutex -NoHotReload -MaxParallelActions=2 |
        Tee-Object -FilePath $buildLog
    if ($LASTEXITCODE -ne 0) { throw "Build failed with code $LASTEXITCODE. See $buildLog" }
}

# ---- Pre-flight: a switch the code does not know is silently ignored, so its before/after would compare nothing. ----
$source = @(Get-ChildItem -LiteralPath (Join-Path $root "Source") -Recurse -File -Include "*.cpp", "*.h")
function Test-SourceSwitch([string]$Name) {
    return [bool]($source | Select-String -SimpleMatch -Pattern $Name -List | Select-Object -First 1)
}
$haveArtifacts = Test-SourceSwitch "SBNoKeelArtifacts"
$haveB = @{}
foreach ($n in 1..5) { $haveB[$n] = Test-SourceSwitch "SBNoKeelB$n" }

$problems = New-Object System.Collections.Generic.List[string]
if (!$haveArtifacts) { $problems.Add("-SBNoKeelArtifacts is not in Source: artifact FPS cost and before shots are not measured.") }
$missingB = @(1..5 | Where-Object { !$haveB[$_] })
if ($missingB.Count -gt 0) { $problems.Add("Layout switches not in Source: " + (($missingB | ForEach-Object { "-SBNoKeelB$_" }) -join " ")) }

$assetDir = Join-Path $root "Content\Shieldbreak\Art\MapKit"
$assets = @()
if (Test-Path -LiteralPath $assetDir) {
    # Loop 2's six and loop 3's five (Tools\ImportKeelLoop3Artifacts.bat). -SBNoKeelArtifacts turns both sets off.
    $assets = @(Get-ChildItem -LiteralPath $assetDir -File -Filter "SM_SB_Kit_Keel*.uasset" | Where-Object { $_.Name -match '^SM_SB_Kit_Keel(Artifact|Loop3)_' })
}
# 1 KB or less is a Git LFS pointer, not a mesh.
$realAssets = @($assets | Where-Object { $_.Length -gt 1024 })
if ($haveArtifacts -and $realAssets.Count -lt 11) {
    $problems.Add("Only $($realAssets.Count) of 11 artifact meshes are imported: the default runs do not show the full art pass.")
}
foreach ($p in $problems) { Write-Warning $p }

# Identifies what was tested, so a resumed run never reuses results from another build.
$commit = "unknown"
try { $commit = [string](& git -C $root rev-parse HEAD) } catch { Write-Warning "git rev-parse failed." }
$module = Join-Path $root "Binaries\Win64\UnrealEditor-Shieldbreak.dll"
$moduleStamp = "none"
if (Test-Path -LiteralPath $module) { $moduleStamp = (Get-Item -LiteralPath $module).LastWriteTimeUtc.Ticks }
$assetStamp = (($realAssets | Sort-Object Name | ForEach-Object { "$($_.Name):$($_.LastWriteTimeUtc.Ticks)" }) -join ",")
$buildKey = "$commit|$moduleStamp|$assetStamp"

$script:steps = New-Object System.Collections.Generic.List[object]

function Add-Result($Result) {
    $script:steps.Add($Result)
    $script:steps | Select-Object Id, Kind, Status, Passed, Failed, Fps, Note |
        Export-Csv -LiteralPath (Join-Path $OutDir "steps.csv") -NoTypeInformation
}

function Add-Skipped([string]$Id, [string]$Kind, [string]$Why) {
    Add-Result ([pscustomobject]@{ Id = $Id; Kind = $Kind; Status = "SKIP"; Passed = $null; Failed = $null; Fps = $null; Note = $Why })
}

# One editor launch. Kind: test (all checks must pass), fps (also needs the fixed-view figure), capture (pictures only).
function Invoke-Step {
    param(
        [string]$Id,
        [ValidateSet("test", "fps", "capture")] [string]$Kind,
        [string]$ReportName,
        [string[]]$GameArgs,
        [string]$ShotGroup = ""
    )
    $stateFile = Join-Path $OutDir "state\$Id.json"
    $key = "$buildKey|$Kind|$ShotGroup|$($GameArgs -join ' ')"
    if (!$Force -and (Test-Path -LiteralPath $stateFile)) {
        $old = Get-Content -LiteralPath $stateFile -Raw | ConvertFrom-Json
        $shotsPresent = @($old.Shots | Where-Object { $_ -and !(Test-Path -LiteralPath (Join-Path $OutDir $_)) }).Count -eq 0
        if ($old.Key -eq $key -and $old.Status -eq "PASS" -and $shotsPresent) {
            Write-Host "[$Id] already passed, reusing."
            Add-Result $old
            return
        }
    }

    # The game reuses one report name per mode. Keep any earlier file and require a new one from this launch.
    $report = Join-Path $logs $ReportName
    if (Test-Path -LiteralPath $report) {
        Move-Item -LiteralPath $report -Destination (Join-Path $OutDir "reports\previous-$ReportName") -Force
    }
    Remove-Item -LiteralPath $stateFile -ErrorAction SilentlyContinue

    $safeId = $Id -replace '[^A-Za-z0-9]', ''
    $tag = $safeId + (Get-Date -Format "MMddHHmmss")
    $log = Join-Path $OutDir "logs\$Id.log"
    Remove-Item -LiteralPath $log -ErrorAction SilentlyContinue
    $arguments = @("`"$project`"") + $GameArgs + @("-log", "-SBSelfTest", "-SBShotTag=$tag", "-abslog=`"$log`"")

    Write-Host "[$Id] running: $($GameArgs -join ' ')"
    $notes = New-Object System.Collections.Generic.List[string]
    $process = Start-Process -FilePath $EditorExe -ArgumentList $arguments -PassThru
    $null = $process.Handle   # Windows PowerShell loses ExitCode without this
    if (!$process.WaitForExit($TimeoutMinutes * 60000)) {
        Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
        $process.WaitForExit()
        $notes.Add("timed out after $TimeoutMinutes min")
    } elseif ($process.ExitCode -ne 0) {
        $notes.Add("exit code $($process.ExitCode)")
    }

    $passed = $null
    $failed = $null
    $fps = $null
    $shots = New-Object System.Collections.Generic.List[string]
    $complete = $false
    if (Test-Path -LiteralPath $report) {
        $copy = Join-Path $OutDir "reports\$Id.txt"
        Move-Item -LiteralPath $report -Destination $copy -Force
        $body = [string](Get-Content -LiteralPath $copy -Raw)
        if ($body -match '(?m)^RESULT\s+(\d+) passed, (\d+) failed') {
            $passed = [int]$Matches[1]
            $failed = [int]$Matches[2]
            $complete = $true
        } else {
            $notes.Add("report has no RESULT line")
        }
        if ($Kind -eq "fps") {
            if ($body -match '(?m)^INFO\s+fixed-view FPS ([0-9]+(?:\.[0-9]+)?) over') {
                $fps = [double]::Parse($Matches[1], $invariant)
            } else {
                $notes.Add("no fixed-view FPS line")
                $complete = $false
            }
        }
        if ($Kind -ne "capture" -and $failed -gt 0) {
            $names = @([regex]::Matches($body, '(?m)^FAIL\s+(.+?)(?:\s+--.*)?\r?$') | ForEach-Object { $_.Groups[1].Value })
            $notes.Add("failed: " + ($names -join "; "))
        }

        if ($ShotGroup) {
            $groupDir = Join-Path $OutDir "screenshots\$ShotGroup"
            New-Item -ItemType Directory -Path $groupDir -Force | Out-Null
            # Drop this step's earlier pictures so each view appears once per folder.
            $stale = "^keel_$($safeId)\d{10}_"
            Get-ChildItem -LiteralPath $groupDir -File -Filter "*.png" | Where-Object { $_.Name -match $stale } | Remove-Item
            $names = @([regex]::Matches($body, '(?m)^INFO\s+screenshot (\S+)') | ForEach-Object { $_.Groups[1].Value })
            $missing = 0
            foreach ($name in $names) {
                $png = Join-Path $shotSource "$name.png"
                if (Test-Path -LiteralPath $png) {
                    Copy-Item -LiteralPath $png -Destination (Join-Path $groupDir "$name.png") -Force
                    $shots.Add("screenshots\$ShotGroup\$name.png")
                } else {
                    $missing++
                }
            }
            if ($names.Count -eq 0 -or $missing -gt 0) {
                $notes.Add("screenshots: $missing of $($names.Count) missing")
                $complete = $false
            }
        }
    } else {
        $notes.Add("no report ($ReportName)")
    }

    $ok = $complete -and $process.ExitCode -eq 0
    if ($Kind -ne "capture") { $ok = $ok -and $failed -eq 0 -and $passed -gt 0 }
    $status = "FAIL"
    if ($ok) { $status = "PASS" }
    $result = [pscustomobject]@{
        Id = $Id; Kind = $Kind; Status = $status; Passed = $passed; Failed = $failed; Fps = $fps
        Note = ($notes -join " | "); Key = $key; Shots = @($shots)
    }
    $result | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $stateFile -Encoding UTF8
    Add-Result $result
    Write-Host "[$Id] $status $($result.Note)"
}

$keel = '"/Engine/Maps/Entry?Map=Keel?Mode=Slayer"'
$small = @("-game", "-windowed", "-ResX=1280", "-ResY=720")
$large = @("-game", "-windowed", "-ResX=1920", "-ResY=1080", "-ForceRes")
$extra = @()
if ($ExtraArgs) { $extra = @($ExtraArgs) }
$fixedView = @($keel) + $large + @("-SBShots", "-SBHeroShots", "-SBCleanShots") + $extra
$artifacts = @($keel) + $large + @("-SBTestFilter=artifacts", "-SBArtifactShots", "-SBCleanShots") + $extra
$traversal = @($keel) + $large + @("-SBTestFilter=traversal", "-SBTraversalShots", "-SBCleanShots") + $extra

# ---- Tests (default flags) ----
Invoke-Step -Id "selftest-full" -Kind test -ReportName "SelfTest.txt" -GameArgs $small
Invoke-Step -Id "selftest-keel" -Kind test -ReportName "SelfTest-Keel.txt" -GameArgs (@($keel) + $small)
Invoke-Step -Id "traversal" -Kind test -ReportName "SelfTest-Filtered.txt" -GameArgs $traversal -ShotGroup "after"
# The 12 artifact cameras. With the artifacts off the check is that none was built, so that run counts as a test too.
if ($haveArtifacts) {
    Invoke-Step -Id "artifacts" -Kind test -ReportName "SelfTest-Filtered.txt" -GameArgs $artifacts -ShotGroup "after"
    Invoke-Step -Id "artifacts-off" -Kind test -ReportName "SelfTest-Filtered.txt" `
        -GameArgs ($artifacts + "-SBNoKeelArtifacts") -ShotGroup "before-noartifacts"
}

# ---- FPS, alternating so drift hits both cases alike. Run 1 of each also supplies the fixed and hero views. ----
foreach ($run in 1..$Runs) {
    $group = ""
    if ($run -eq 1) { $group = "after" }
    Invoke-Step -Id "fps-default-$run" -Kind fps -ReportName "SelfTest-Shots.txt" -GameArgs $fixedView -ShotGroup $group
    if ($haveArtifacts) {
        if ($run -eq 1) { $group = "before-noartifacts" }
        Invoke-Step -Id "fps-noartifacts-$run" -Kind fps -ReportName "SelfTest-Shots.txt" -GameArgs ($fixedView + "-SBNoKeelArtifacts") -ShotGroup $group
    } else {
        Add-Skipped "fps-noartifacts-$run" "fps" "switch not in Source"
    }
}

# ---- Before screenshots ----
if (!$SkipScreenshots) {
    if ($haveArtifacts) {
        Invoke-Step -Id "traversal-noartifacts" -Kind capture -ReportName "SelfTest-Filtered.txt" `
            -GameArgs ($traversal + "-SBNoKeelArtifacts") -ShotGroup "before-noartifacts"
    }
    $sets = @()
    $present = @(1..5 | Where-Object { $haveB[$_] })
    if ($present.Count -gt 0) {
        $sets += [pscustomobject]@{ Name = "nolayout"; Flags = @($present | ForEach-Object { "-SBNoKeelB$_" }) }
    }
    if (!$SkipPerB) {
        foreach ($n in $present) { $sets += [pscustomobject]@{ Name = "b$n"; Flags = @("-SBNoKeelB$n") } }
    }
    foreach ($set in $sets) {
        Invoke-Step -Id "views-$($set.Name)" -Kind capture -ReportName "SelfTest-Shots.txt" `
            -GameArgs ($fixedView + $set.Flags) -ShotGroup "before-$($set.Name)"
        Invoke-Step -Id "traversal-$($set.Name)" -Kind capture -ReportName "SelfTest-Filtered.txt" `
            -GameArgs ($traversal + $set.Flags) -ShotGroup "before-$($set.Name)"
    }
}

# ---- Summary ----
function Get-Median([double[]]$Values) {
    if (!$Values -or $Values.Count -eq 0) { return $null }
    $s = @($Values | Sort-Object)
    $mid = [int][math]::Floor($s.Count / 2)
    if ($s.Count % 2 -eq 1) { return $s[$mid] }
    return ($s[$mid - 1] + $s[$mid]) / 2.0
}

$out = New-Object System.Collections.Generic.List[string]
$out.Add("Keel loop 2 verification, $(Get-Date -Format 'yyyy-MM-dd HH:mm')")
$out.Add("Commit $commit")
foreach ($p in $problems) { $out.Add("WARNING  $p") }
$out.Add("")
$out.Add(("{0,-24} {1,-6} {2,7} {3,7} {4,7}  {5}" -f "Step", "Status", "Passed", "Failed", "FPS", "Note"))
foreach ($s in $script:steps) {
    # Failed checks in a pictures-only run are expected, so they are not shown as a score.
    $p = $s.Passed
    $f = $s.Failed
    if ($s.Kind -eq "capture") { $p = $null; $f = $null }
    $out.Add(("{0,-24} {1,-6} {2,7} {3,7} {4,7}  {5}" -f $s.Id, $s.Status, $p, $f, $s.Fps, $s.Note))
}
$counted = @($script:steps | Where-Object { $_.Status -ne "SKIP" })
$failedSteps = @($counted | Where-Object { $_.Status -eq "FAIL" })
$out.Add("")
$out.Add("Steps: $($counted.Count - $failedSteps.Count) passed, $($failedSteps.Count) failed")

$medians = @{}
$fpsOk = $true
$cases = @("default")
if ($haveArtifacts) { $cases += "noartifacts" }
foreach ($case in $cases) {
    $values = @($script:steps | Where-Object { $_.Id -like "fps-$case-*" -and $null -ne $_.Fps } | ForEach-Object { [double]$_.Fps })
    $median = Get-Median $values
    if ($null -eq $median -or $values.Count -lt $Runs) {
        $fpsOk = $false
        $out.Add("FPS $case : FAIL, only $($values.Count) of $Runs runs produced a figure")
        continue
    }
    $medians[$case] = $median
    $verdict = "PASS"
    if ($median -lt $MinFps) { $verdict = "FAIL"; $fpsOk = $false }
    $range = $values | Measure-Object -Minimum -Maximum
    $spread = ""
    if (($range.Maximum - $range.Minimum) / $median -gt 0.05) { $spread = "  (runs differ by over 5%: check background load and rerun with -Force)" }
    $out.Add(("FPS {0} : {1}, median {2:N1} of [{3}], target >= {4}{5}" -f $case, $verdict, $median, ($values -join ", "), $MinFps, $spread))
}
if ($medians.ContainsKey("default") -and $medians.ContainsKey("noartifacts")) {
    $delta = $medians["default"] - $medians["noartifacts"]
    $ms = 1000.0 / $medians["default"] - 1000.0 / $medians["noartifacts"]
    $out.Add(("Artifact delta : {0:+0.0;-0.0;0.0} FPS ({1:+0.00;-0.00;0.00} ms per frame; negative FPS means the artifacts cost speed)" -f $delta, $ms))
} else {
    $out.Add("Artifact delta : not measured")
}

$out.Add("")
$out.Add("Screenshots (open them; nothing here judges how they look):")
$shotRoot = Join-Path $OutDir "screenshots"
$wanted = @($script:steps | ForEach-Object { $_.Shots } | Where-Object { $_ } | ForEach-Object { Join-Path $OutDir $_ } | Sort-Object -Unique)
foreach ($path in $wanted) { $out.Add("  $path") }
$out.Add("$($wanted.Count) files under $shotRoot")
$out.Add("Reports, logs, steps.csv: $OutDir")

$out | Set-Content -LiteralPath (Join-Path $OutDir "summary.txt") -Encoding UTF8
$out | ForEach-Object { Write-Host $_ }

if ($failedSteps.Count -gt 0 -or !$fpsOk -or $problems.Count -gt 0) { exit 1 }
exit 0
