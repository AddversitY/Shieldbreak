# Run after building the integrated desktop checkout. See docs/KEEL_LOOP4_TESTPLAN.md.
param(
    [string]$EngineRoot = "$env:USERPROFILE\Epic Games\UE_5.8",
    [ValidateRange(30, 3600)] [int]$CaptureTimeoutSeconds = 300
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$projectFile = Join-Path $projectRoot 'Shieldbreak.uproject'
$editorExe = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor.exe'
if (!(Test-Path -LiteralPath $editorExe -PathType Leaf)) {
    throw "UnrealEditor.exe not found at $editorExe. Supply -EngineRoot for the built checkout's engine."
}

$tag = 'loop4_' + [guid]::NewGuid().ToString('N')
$logRoot = Join-Path $projectRoot 'Saved\Logs'
$shotRoot = Join-Path $projectRoot 'Saved\Screenshots\Shots'
$runRoot = Join-Path $logRoot "KeelModes-$tag"
New-Item -ItemType Directory -Path $runRoot | Out-Null
$summaryPath = Join-Path $runRoot 'Summary.txt'
$failures = 0

function Write-Summary {
    param([string]$Line)
    $Line | Tee-Object -FilePath $summaryPath -Append
}

function Invoke-ModeCapture {
    param([string]$Mode, [string[]]$ShotNames)

    $modeTag = "${tag}_$($Mode.ToLowerInvariant())"
    $modeLog = Join-Path $runRoot "$Mode.log"
    $arguments = "`"$projectFile`" /Engine/Maps/Entry?Map=Keel?Mode=${Mode}?Bots=0 -game -windowed -ResX=1920 -ResY=1080 -nosound -unattended -SBSelfTest -SBKeelModeShots -SBNoHelp -SBTestFilter=KeelModeShot -SBShotTag=$modeTag -abslog=`"$modeLog`""
    $process = Start-Process -FilePath $editorExe -ArgumentList $arguments -PassThru
    try {
        if (!$process.WaitForExit($CaptureTimeoutSeconds * 1000)) {
            throw "$Mode capture timed out after $CaptureTimeoutSeconds seconds. See $modeLog."
        }
        Write-Summary "$Mode editor exit code $($process.ExitCode)"

        $logText = Get-Content -Raw -LiteralPath $modeLog
        $result = [regex]::Match($logText, 'SelfTest: (\d+) passed, (\d+) failed\. Report:')
        if ($result.Success) {
            Write-Summary "$Mode $($result.Value -replace ' Report:$', '')"
        }
        # Self-test quits normally on assertion failure. Require the filter, frame checks and final camera check.
        if ($process.ExitCode -ne 0 -or !$result.Success -or $result.Groups[2].Value -ne '0' -or
            [int]$result.Groups[1].Value -ne ($ShotNames.Count + 2) -or
            $logText -match 'Fatal error:|Assertion failed:|Ensure condition failed:') {
            throw "$Mode self-test failed or did not finish as expected. See $modeLog."
        }

        foreach ($name in $ShotNames) {
            $file = "keel_${modeTag}_$name.png"
            $source = Join-Path $shotRoot $file
            if (!(Test-Path -LiteralPath $source -PathType Leaf) -or (Get-Item -LiteralPath $source).Length -eq 0) {
                throw "Missing or empty screenshot $source."
            }
            Move-Item -LiteralPath $source -Destination (Join-Path $runRoot "$Mode-$name.png")
            Write-Summary "$Mode saved $Mode-$name.png"
        }
    }
    finally {
        if (!$process.HasExited) {
            Stop-Process -InputObject $process
            $process.WaitForExit()
        }
        $process.Dispose()
    }
}

Write-Summary "Keel Loop 4 verification output: $runRoot"
try {
    $networkRunner = Join-Path $PSScriptRoot 'Test4v4Network.ps1'
    $powershellExe = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
    $networkOut = Join-Path $runRoot '4v4Network-stdout.txt'
    $networkErr = Join-Path $runRoot '4v4Network-stderr.txt'
    # Use a separate shell so a terminating error in the network script yields its own exit code.
    $arguments = "-NoProfile -NonInteractive -ExecutionPolicy Bypass -File `"$networkRunner`" -EngineRoot `"$EngineRoot`""
    $network = Start-Process -FilePath $powershellExe -ArgumentList $arguments -Wait -PassThru `
        -RedirectStandardOutput $networkOut -RedirectStandardError $networkErr
    $networkExitCode = $network.ExitCode
    $network.Dispose()
    Write-Summary "4v4 network exit code $networkExitCode"
    Get-Content -LiteralPath $networkOut | Where-Object { $_ -match '^(PASS:|Reports:)' } |
        ForEach-Object { Write-Summary $_ }
    foreach ($file in @('4v4Network-Server.log', '4v4Network-Client.log')) {
        $source = Join-Path $logRoot $file
        if (Test-Path -LiteralPath $source -PathType Leaf) {
            Copy-Item -LiteralPath $source -Destination $runRoot
        }
    }
    if ($networkExitCode -ne 0) {
        throw "4v4 network regression failed. See $networkErr."
    }
}
catch {
    $failures++
    Write-Summary "FAIL: $($_.Exception.Message)"
}

foreach ($mode in @('KOTH', 'CTF')) {
    try {
        if ($mode -eq 'KOTH') {
            Invoke-ModeCapture -Mode $mode -ShotNames @('hill_amber', 'hill_white', 'hill_black')
        }
        else {
            Invoke-ModeCapture -Mode $mode -ShotNames @('flag_white', 'flag_black')
        }
    }
    catch {
        $failures++
        Write-Summary "FAIL: $($_.Exception.Message)"
    }
}
Write-Summary "Completed with $failures failed stages. Review the saved frames for palette and HUD."
if ($failures -gt 0) { exit 1 }
exit 0
