# Desktop only, after the approved build. See docs/KEEL_MEASURING.md and docs/playtests/2026-12-28_keel_space_windows/README.md.
param(
    [ValidateSet("Windows", "Bisect", "Bots", "Pass2", "Pass3", "Pass3Bots", "FpsPass3", "FpsPass3Parts")] [string]$Mode = "Windows",
    [int]$Runs = 3,
    [switch]$ArmorShots,
    [switch]$SpaceShots
)

$ErrorActionPreference = "Stop"
if ($Runs -lt 1) { throw "Runs must be >= 1." }

$root = Split-Path -Parent $PSScriptRoot
$editor = Join-Path $env:USERPROFILE "Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe"
$logs = Join-Path $root "Saved\Logs"
$csvDir = Join-Path $root "Saved\Profiling\CSV"
$batch = Get-Date -Format "yyyyMMdd-HHmmss"
$folder = Join-Path $logs "Keel-$Mode-$batch"
New-Item -ItemType Directory -Path $folder -Force | Out-Null
Write-Host "Writing reports, CSV profiles and engine logs to $folder"

$logicalCores = [math]::Max(1, [Environment]::ProcessorCount)
$unrealProcessNames = @("UnrealEditor", "UnrealEditor-Cmd", "UnrealEditor-Win64-DebugGame", "CrashReportClient")
$systemIgnoreNames = @("Idle", "System", "Registry", "Memory Compression")

function Get-ProcessCpuSnapshot {
    $map = @{}
    foreach ($p in (Get-Process -ErrorAction SilentlyContinue)) {
        try {
            if ($null -ne $p.CPU) {
                $map[$p.Id] = [pscustomobject]@{ Name = $p.ProcessName; Cpu = [double]$p.CPU }
            }
        } catch {
            # Process may exit or deny access between enumeration and property read.
        }
    }
    return $map
}

function Measure-CpuDelta {
    param($PrevSnap, $CurrSnap, [double]$ElapsedSec, [bool]$ExcludeUnreal)
    if ($ElapsedSec -le 0.05) {
        return [pscustomobject]@{ TotalPct = 0.0; TopProc = ""; TopPct = 0.0; ShaderCompileActive = $false }
    }
    $totalDeltaSec = 0.0
    $byName = @{}
    $shaderCompile = $false
    foreach ($id in $CurrSnap.Keys) {
        $curr = $CurrSnap[$id]
        if ($systemIgnoreNames -contains $curr.Name) { continue }
        if ($ExcludeUnreal -and ($unrealProcessNames -contains $curr.Name)) { continue }
        $prevCpu = if ($PrevSnap.ContainsKey($id)) { $PrevSnap[$id].Cpu } else { 0.0 }
        $delta = $curr.Cpu - $prevCpu
        if ($delta -gt 0.0) {
            # Unreal can keep idle workers alive after shader compilation.
            if ($curr.Name -like "ShaderCompileWorker*") { $shaderCompile = $true }
            $totalDeltaSec += $delta
            if (-not $byName.ContainsKey($curr.Name)) { $byName[$curr.Name] = 0.0 }
            $byName[$curr.Name] += $delta
        }
    }
    $denom = $ElapsedSec * $logicalCores
    $totalPct = [math]::Min(100.0, ($totalDeltaSec / $denom) * 100.0)
    $topName = ""
    $topPct = 0.0
    foreach ($k in $byName.Keys) {
        $pct = [math]::Min(100.0, ($byName[$k] / $denom) * 100.0)
        if ($pct -gt $topPct) {
            $topPct = $pct
            $topName = $k
        }
    }
    return [pscustomobject]@{
        TotalPct = [math]::Round($totalPct, 1)
        TopProc = $topName
        TopPct = [math]::Round($topPct, 1)
        ShaderCompileActive = $shaderCompile
    }
}

function Sample-PreRunLoad {
    $snap1 = Get-ProcessCpuSnapshot
    $t1 = Get-Date
    Start-Sleep -Milliseconds 1500
    $snap2 = Get-ProcessCpuSnapshot
    $elapsed = ((Get-Date) - $t1).TotalSeconds
    return Measure-CpuDelta -PrevSnap $snap1 -CurrSnap $snap2 -ElapsedSec $elapsed -ExcludeUnreal:$false
}

function Parse-UeCsvProfile {
    param([string]$CsvPath)
    if (!(Test-Path -LiteralPath $CsvPath)) { return $null }
    $lines = [System.IO.File]::ReadAllLines($CsvPath)
    if ($lines.Count -lt 2) { return $null }

    # The final header can contain more stats than the initial header. Metadata
    # also contains commas, and the first line need not be a header at all.
    $headers = $null
    for ($i = $lines.Count - 1; $i -ge 0; $i--) {
        if (!$lines[$i].StartsWith("[") -and $lines[$i] -match '(^|,)\s*"?FrameTime"?\s*(,|$)') {
            $headers = @($lines[$i].Split(",") | ForEach-Object { $_.Trim().Trim('"') })
            break
        }
    }
    if (!$headers) { return $null }

    function Find-ColIndex([string[]]$Headers, [string[]]$Candidates) {
        foreach ($cand in $Candidates) {
            for ($c = 0; $c -lt $Headers.Count; $c++) {
                if ($Headers[$c].Equals($cand, [System.StringComparison]::OrdinalIgnoreCase)) { return $c }
            }
        }
        return -1
    }

    $idxFrame = Find-ColIndex $headers @("FrameTime")
    $idxGame = Find-ColIndex $headers @("GameThreadTime", "GameThread")
    $idxRender = Find-ColIndex $headers @("RenderThreadTime", "RenderThread")
    $idxGpu = Find-ColIndex $headers @("GPUTime", "GPU/Total", "GPU")
    if ($idxFrame -lt 0) { return $null }

    $culture = [System.Globalization.CultureInfo]::InvariantCulture
    $frames = New-Object System.Collections.Generic.List[double]
    $gameVals = New-Object System.Collections.Generic.List[double]
    $renderVals = New-Object System.Collections.Generic.List[double]
    $gpuVals = New-Object System.Collections.Generic.List[double]

    foreach ($line in $lines) {
        if ([string]::IsNullOrWhiteSpace($line) -or $line.StartsWith("[")) { continue }
        # A quoted event such as "spawn,team" must not shift the numeric columns.
        if ($line.Contains('"')) {
            $cols = @(($line -split ',(?=(?:[^"]*"[^"]*")*[^"]*$)').Trim().Trim('"'))
        } else {
            $cols = $line.Split(",")
        }
        if ($cols.Count -le $idxFrame) { continue }
        $val = 0.0
        if (-not [double]::TryParse($cols[$idxFrame].Trim(), [System.Globalization.NumberStyles]::Float, $culture, [ref]$val)) { continue }
        if ($val -le 0.0 -or [double]::IsNaN($val) -or [double]::IsInfinity($val)) { continue }
        $frames.Add($val)

        if ($idxGame -ge 0 -and $cols.Count -gt $idxGame) {
            $g = 0.0
            if ([double]::TryParse($cols[$idxGame].Trim(), [System.Globalization.NumberStyles]::Float, $culture, [ref]$g) -and $g -ge 0.0 -and $g -lt 5000.0) {
                $gameVals.Add($g)
            }
        }
        if ($idxRender -ge 0 -and $cols.Count -gt $idxRender) {
            $r = 0.0
            if ([double]::TryParse($cols[$idxRender].Trim(), [System.Globalization.NumberStyles]::Float, $culture, [ref]$r) -and $r -ge 0.0 -and $r -lt 5000.0) {
                $renderVals.Add($r)
            }
        }
        if ($idxGpu -ge 0 -and $cols.Count -gt $idxGpu) {
            $gpu = 0.0
            if ([double]::TryParse($cols[$idxGpu].Trim(), [System.Globalization.NumberStyles]::Float, $culture, [ref]$gpu) -and $gpu -ge 0.0 -and $gpu -lt 5000.0) {
                $gpuVals.Add($gpu)
            }
        }
    }

    $n = $frames.Count
    if ($n -eq 0) { return $null }

    $sorted = $frames.ToArray()
    [Array]::Sort($sorted)

    $sumFrame = 0.0
    foreach ($v in $sorted) { $sumFrame += $v }
    $avgFrameMs = $sumFrame / $n
    $worstFrameMs = $sorted[$n - 1]
    $p99Idx = [int][math]::Ceiling($n * 0.99) - 1 # nearest rank, zero-based
    $p99FrameMs = $sorted[$p99Idx]

    # 1% low FPS = 1000 / average frame time of the slowest 1% of frames.
    $lowCount = [math]::Max(1, [int][math]::Ceiling($n * 0.01))
    $lowSum = 0.0
    for ($k = $n - $lowCount; $k -lt $n; $k++) { $lowSum += $sorted[$k] }
    $low1PctMs = $lowSum / $lowCount
    $low1PctFps = if ($low1PctMs -gt 0.0) { 1000.0 / $low1PctMs } else { 0.0 }
    $avgFps = if ($avgFrameMs -gt 0.0) { 1000.0 / $avgFrameMs } else { 0.0 }

    function Mean-OrNull($list) {
        if ($list.Count -eq 0) { return $null }
        $s = 0.0
        foreach ($x in $list) { $s += $x }
        return [math]::Round($s / $list.Count, 2)
    }

    return [pscustomobject]@{
        Frames = $n
        DurationSec = $sumFrame / 1000.0
        AvgFps = [math]::Round($avgFps, 1)
        AvgFrameMs = [math]::Round($avgFrameMs, 2)
        Low1PctFps = [math]::Round($low1PctFps, 1)
        P99FrameMs = [math]::Round($p99FrameMs, 2)
        WorstFrameMs = [math]::Round($worstFrameMs, 2)
        GameMs = Mean-OrNull $gameVals
        RenderMs = Mean-OrNull $renderVals
        GpuMs = Mean-OrNull $gpuVals
    }
}

function Get-Median {
    param([double[]]$Values)
    if ($Values.Count -eq 0) { return $null }
    $s = @($Values | Sort-Object)
    $mid = [int][math]::Floor($s.Count / 2)
    if ($s.Count % 2 -eq 1) { return [math]::Round($s[$mid], 2) }
    return [math]::Round((($s[$mid - 1] + $s[$mid]) / 2.0), 2)
}

$botsFixture = $Mode -in "Bots", "Pass3Bots"
$comparePass3 = $Mode -in "Pass3", "Pass3Bots"
$cases = [ordered]@{ default = "" }
if ($comparePass3) {
    # Same visual comparison in the fixed view and the four-bot match. Leave FPS tuning unchanged.
    $cases = [ordered]@{
        nopass3 = "-SBNoKeelPass3"
        pass3 = ""
    }
}
if ($botsFixture) {
    $fixture = "-windowed -ResX=1280 -ResY=720 -ForceRes -SBTestFilter=`"Bot match sanity`""
    $report = Join-Path $logs "SelfTest-Filtered.txt"
    $pattern = '(?m)^INFO\s+average ([0-9.]+) FPS over .* with 4 bots'
    $resolution = "1280x720"
} else {
    $fixture = "-windowed -ResX=1920 -ResY=1080 -ForceRes -SBShots -SBHeroShots -SBCleanShots"
    if ($SpaceShots) { $fixture += " -SBSpaceShots" }
    if ($ArmorShots) { $fixture += " -SBArmorShots" }
    $report = Join-Path $logs "SelfTest-Shots.txt"
    $pattern = '(?m)^INFO\s+fixed-view FPS ([0-9.]+) over ([0-9.]+) s'
    $resolution = "1920x1080"
    if ($Mode -eq "Bisect") {
        $cases["notrim"] = "-SBNoKeelFpsTrim"
        $cases["prior"] = "-SBNoKeelRoughFix"
        $cases["both"] = "-SBNoKeelFpsTrim -SBNoKeelRoughFix"
        $cases["oldlamps"] = "-SBKeelOldLamps"
        $cases["nopass2"] = "-SBNoKeelPass2"
    } elseif ($Mode -eq "Pass2") {
        $cases = [ordered]@{
            pass2 = ""
            nopass2 = "-SBNoKeelPass2"
        }
    } elseif ($Mode -eq "FpsPass3") {
        $cases = [ordered]@{
            pass3 = ""
            nopass3 = "-SBNoKeelFpsPass3"
        }
    } elseif ($Mode -eq "FpsPass3Parts") {
        # glass: only pass 3's three settings. tsr and sky: candidates that are not in the build (docs/KEEL_FPS_RECOVERY.md).
        $cases = [ordered]@{
            pass3 = ""
            nopass3 = "-SBNoKeelFpsPass3"
            glass = "-SBNoKeelFpsPass3 -ExecCmds=`"r.Lumen.TranslucencyVolume.GridPixelSize 64, r.Lumen.TranslucencyVolume.TraceFromVolume 0, r.TranslucencyLightingVolume.Dim 48`""
            tsr = "-ExecCmds=`"r.TSR.History.ScreenPercentage 100`""
            sky = "-dpcvars=r.SkyLight.RealTimeReflectionCapture=0"
        }
    } elseif ($Mode -eq "Windows") {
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
foreach ($run in 1..$Runs) {
    foreach ($case in $cases.Keys) {
        $tag = "$case$run" + (Get-Date -Format "MMddHHmmss")
        $log = "$folder\$tag.log"
        $arguments = @(
            "`"$root\Shieldbreak.uproject`"", '"/Engine/Maps/Entry?Map=Keel?Mode=Slayer"',
            "-game -log -SBSelfTest", $fixture, "-abslog=`"$log`""
        )
        # The default has no flags. Start-Process can reject an empty argument, so add them only when there are some.
        if ($cases[$case]) { $arguments += $cases[$case] }
        if (!$botsFixture) { $arguments += "-SBShotTag=$tag" }

        $preLoad = Sample-PreRunLoad
        $existingCsvs = @{}
        if (Test-Path -LiteralPath $csvDir) {
            foreach ($f in (Get-ChildItem -LiteralPath $csvDir -Filter "*.csv" -ErrorAction SilentlyContinue)) {
                $existingCsvs[$f.FullName] = $f.LastWriteTimeUtc
            }
        }

        Write-Host "$tag $fixture $($cases[$case])  [pre-CPU $($preLoad.TotalPct)%]"
        $process = Start-Process -FilePath $editor -ArgumentList $arguments -PassThru

        # Sample non-Unreal background CPU load while the benchmark runs.
        $bgSamples = New-Object System.Collections.Generic.List[double]
        $bgPeakPct = 0.0
        $topBgProc = ""
        $topBgPct = 0.0
        $shaderCompileSeen = $preLoad.ShaderCompileActive
        $prevSnap = Get-ProcessCpuSnapshot
        $prevTime = Get-Date
        while (-not $process.HasExited) {
            Start-Sleep -Milliseconds 2000
            if ($process.HasExited) { break }
            $currSnap = Get-ProcessCpuSnapshot
            $now = Get-Date
            $delta = Measure-CpuDelta -PrevSnap $prevSnap -CurrSnap $currSnap -ElapsedSec (($now - $prevTime).TotalSeconds) -ExcludeUnreal:$true
            $bgSamples.Add($delta.TotalPct)
            if ($delta.TotalPct -gt $bgPeakPct) { $bgPeakPct = $delta.TotalPct }
            if ($delta.TopPct -gt $topBgPct) {
                $topBgPct = $delta.TopPct
                $topBgProc = $delta.TopProc
            }
            if ($delta.ShaderCompileActive) { $shaderCompileSeen = $true }
            $prevSnap = $currSnap
            $prevTime = $now
        }
        $process.WaitForExit()

        $bgAvgPct = 0.0
        if ($bgSamples.Count -gt 0) {
            $s = 0.0
            foreach ($v in $bgSamples) { $s += $v }
            $bgAvgPct = [math]::Round($s / $bgSamples.Count, 1)
        }
        $bgPeakPct = [math]::Round($bgPeakPct, 1)

        if ($process.ExitCode -ne 0 -or !(Test-Path -LiteralPath $report)) {
            throw "$tag failed or produced no report. See $log"
        }
        Move-Item -LiteralPath $report -Destination "$folder\$tag.txt"
        $body = Get-Content -LiteralPath "$folder\$tag.txt" -Raw
        if ($comparePass3) {
            # A stale editor build silently ignores the new flag and would compare the same look twice.
            $expected = if ($case -eq "nopass3") { "off" } else { "on" }
            if (!(Select-String -LiteralPath $log -SimpleMatch "Keel visual pass 3: $expected" -Quiet)) {
                throw "$tag did not confirm visual pass 3 $expected. Check the editor build and $log"
            }
        }
        if (!$botsFixture -and $body -notmatch "screenshot keel_${tag}_") { throw "Wrong shot report for $tag" }
        $measurements = [regex]::Matches([string]$body, $pattern)
        if ($measurements.Count -ne 1 -or $body -notmatch 'RESULT\s+\d+ passed, 0 failed') {
            throw "Failed or missing measurement. Check $folder\$tag.txt"
        }
        # The report names the windows it measured. A photo run that fell back is not a photo result.
        if ($body -match 'Keel windows: .*FALLBACK.*') { throw "$tag did not show the requested windows. $($Matches[0])" }
        # Enabled runs log all three settings, even if a quality preset already made one cheaper.
        # A partial set (e.g. an unknown CVar) cannot serve as the full FPS pass in this comparison.
        if ($Mode -like "FpsPass3*") {
            $wanted = $cases[$case] -notmatch "SBNoKeelFpsPass3"
            $settings = Select-String -LiteralPath $log -SimpleMatch "Keel FPS pass 3:"
            if (!$wanted -and $settings) { throw "$tag unexpectedly ran FPS pass 3. See $log" }
            if ($wanted) {
                foreach ($name in "r.Lumen.TranslucencyVolume.GridPixelSize", "r.Lumen.TranslucencyVolume.TraceFromVolume", "r.TranslucencyLightingVolume.Dim") {
                    if (!($settings -match "Keel FPS pass 3: $([regex]::Escape($name)) was -?\d+, now -?\d+\.")) {
                        throw "$tag did not confirm FPS pass 3 setting $name. See $log"
                    }
                }
            }
        }
        $fps = [double]$measurements[0].Groups[1].Value
        if (!$botsFixture -and $ArmorShots) {
            foreach ($view in "37_armor_deck", "38_armor_trench", "39_armor_bridge") {
                $shot = Join-Path $root "Saved\Screenshots\Shots\keel_${tag}_$view.png"
                if (!(Test-Path -LiteralPath $shot -PathType Leaf)) { throw "Missing armour shot $shot" }
            }
        }

        # Keep self-test FPS but exclude missing or partial profiles from clean runs.
        $flags = New-Object System.Collections.Generic.List[string]
        $csvStats = $null
        if (!$botsFixture) {
            $newCsv = @(Get-ChildItem -LiteralPath $csvDir -File -Filter "*.csv" -ErrorAction SilentlyContinue |
                Where-Object {
                    (-not $existingCsvs.ContainsKey($_.FullName)) -or ($_.LastWriteTimeUtc -gt $existingCsvs[$_.FullName])
                })
            if ($newCsv.Count -eq 1) {
                $csvArchived = Join-Path $folder "$tag.csv"
                Copy-Item -LiteralPath $newCsv[0].FullName -Destination $csvArchived -Force
                $csvStats = Parse-UeCsvProfile -CsvPath $csvArchived
                $seconds = [double]$measurements[0].Groups[2].Value
                if (!$csvStats) {
                    $flags.Add("csv-unreadable")
                } elseif ([math]::Abs($csvStats.DurationSec - $seconds) -gt 0.05 * $seconds -or
                          [math]::Abs($csvStats.Frames - $fps * $seconds) -gt 0.05 * $fps * $seconds) {
                    $flags.Add("csv-window-mismatch")
                    $csvStats = $null
                }
            } elseif ($newCsv.Count -eq 0) {
                $flags.Add("csv-missing")
            } else {
                $flags.Add("csv-ambiguous")
            }
        }

        # Flag noisy runs without aborting them.
        if ($preLoad.TotalPct -ge 15.0) {
            $flags.Add("high-pre-cpu($($preLoad.TotalPct)%)")
        }
        if ($bgAvgPct -ge 12.0 -or $bgPeakPct -ge 25.0) {
            $who = if ($topBgProc) { " $topBgProc $($topBgPct)%" } else { "" }
            $flags.Add("bg-cpu-load(avg=$($bgAvgPct)%,peak=$($bgPeakPct)%$who)")
        }
        if ($shaderCompileSeen) {
            $flags.Add("shader-compile")
        }
        if ($csvStats -and ($csvStats.WorstFrameMs -ge 50.0 -or ($csvStats.AvgFrameMs -gt 0 -and $csvStats.WorstFrameMs -gt ($csvStats.AvgFrameMs * 2.5)))) {
            $flags.Add("frame-hitch(worst=$($csvStats.WorstFrameMs)ms)")
        }
        $isNoisy = $flags.Count -gt 0
        $noiseText = if ($isNoisy) { $flags -join "; " } else { "clean" }
        if ($isNoisy) {
            Write-Warning "$tag flagged NOISY: $noiseText"
        }

        $results += [pscustomobject]@{
            Fixture = $Mode
            Resolution = $resolution
            Selection = $case
            Flags = $cases[$case]
            Run = $run
            FPS = $fps
            CsvAvgFPS = if ($csvStats) { $csvStats.AvgFps } else { $null }
            Low1PctFPS = if ($csvStats) { $csvStats.Low1PctFps } else { $null }
            P99Ms = if ($csvStats) { $csvStats.P99FrameMs } else { $null }
            WorstMs = if ($csvStats) { $csvStats.WorstFrameMs } else { $null }
            GameMs = if ($csvStats) { $csvStats.GameMs } else { $null }
            RenderMs = if ($csvStats) { $csvStats.RenderMs } else { $null }
            GpuMs = if ($csvStats) { $csvStats.GpuMs } else { $null }
            CsvFrames = if ($csvStats) { $csvStats.Frames } else { $null }
            PreCpuPct = $preLoad.TotalPct
            BgCpuAvgPct = $bgAvgPct
            BgCpuPeakPct = $bgPeakPct
            TopBgProc = $topBgProc
            Noisy = $isNoisy
            NoiseFlags = $noiseText
            Tag = $tag
        }
        $results | Export-Csv "$folder\runs.csv" -NoTypeInformation
    }
}

$summary = foreach ($case in $cases.Keys) {
    $caseRows = @($results | Where-Object { $_.Selection -eq $case })
    $values = @($caseRows | Select-Object -ExpandProperty FPS)
    $cleanValues = @($caseRows | Where-Object { -not $_.Noisy } | Select-Object -ExpandProperty FPS)
    $low1Values = @($caseRows | Where-Object { $null -ne $_.Low1PctFPS } | Select-Object -ExpandProperty Low1PctFPS)
    $worstValues = @($caseRows | Where-Object { $null -ne $_.WorstMs } | Select-Object -ExpandProperty WorstMs)
    $gameValues = @($caseRows | Where-Object { $null -ne $_.GameMs } | Select-Object -ExpandProperty GameMs)
    $renderValues = @($caseRows | Where-Object { $null -ne $_.RenderMs } | Select-Object -ExpandProperty RenderMs)
    $gpuValues = @($caseRows | Where-Object { $null -ne $_.GpuMs } | Select-Object -ExpandProperty GpuMs)

    $medFps = Get-Median $values
    $cleanMedFps = if ($cleanValues.Count -gt 0) { Get-Median $cleanValues } else { $null }
    $noisyCount = @($caseRows | Where-Object { $_.Noisy }).Count

    $caseNotes = New-Object System.Collections.Generic.List[string]
    if ($noisyCount -gt 0) { $caseNotes.Add("$noisyCount/$($caseRows.Count) noisy") }
    if ($values.Count -ge 2 -and $medFps -gt 0) {
        $sortedVals = $values | Sort-Object
        $spreadPct = (($sortedVals[$sortedVals.Count - 1] - $sortedVals[0]) / $medFps) * 100.0
        if ($spreadPct -gt 5.0) {
            $caseNotes.Add("high-spread($([math]::Round($spreadPct, 1))%)")
        }
    }

    [pscustomobject]@{
        Selection = $case
        Resolution = $resolution
        Run1 = if ($values.Count -ge 1) { $values[0] } else { $null }
        Run2 = if ($values.Count -ge 2) { $values[1] } else { $null }
        Run3 = if ($values.Count -ge 3) { $values[2] } else { $null }
        Median = $medFps
        CleanMedian = $cleanMedFps
        Low1PctMed = Get-Median $low1Values
        WorstMsMed = Get-Median $worstValues
        GameMs = Get-Median $gameValues
        RenderMs = Get-Median $renderValues
        GpuMs = Get-Median $gpuValues
        NoisyRuns = "$noisyCount/$($caseRows.Count)"
        Notes = if ($caseNotes.Count -gt 0) { $caseNotes -join "; " } else { "clean" }
    }
}
$summary | Export-Csv "$folder\medians.csv" -NoTypeInformation
$summary | Format-Table -AutoSize

$noisyRows = @($results | Where-Object { $_.Noisy })
if ($noisyRows.Count -gt 0) {
    Write-Host ""
    Write-Warning "NOISY RUNS DETECTED ($($noisyRows.Count) of $($results.Count)) - batch completed without aborting:"
    foreach ($nr in $noisyRows) {
        Write-Host "  - $($nr.Tag) ($($nr.Selection), FPS=$($nr.FPS)): $($nr.NoiseFlags)"
    }
    Write-Host "Inspect $folder\runs.csv and CleanMedian in $folder\medians.csv before drawing FPS conclusions."
}
