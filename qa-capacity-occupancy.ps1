$ErrorActionPreference = 'Stop'
$Root = 'C:\Users\addve\Documents\ChatGPT'
$Inventory = @(Get-CimInstance -ClassName Win32_Process -OperationTimeoutSec 8)
if ($Inventory.Count -lt 2) { throw 'No process inventory' }
$BuildNames = '^(UnrealEditor.*|UnrealBuildTool|UnrealHeaderTool|AutomationTool|ShaderCompileWorker|LiveCodingConsole|CrashReportClientEditor|MSBuild|cl|clang.*|link|lld.*|rc|mspdbsrv|cmake|ninja|blender.*|Cycles|compact)\.exe$'
$Scripts = 'UnrealBuildTool|UnrealEditor|AutomationTool|BuildEditor\.bat|RunUAT\.bat|ShaderCompileWorker|LiveCoding|\bblender\b|\bCycles\b|\bcompact\.exe\b|\bMSBuild\b|RunUBT|ImportKeelShell|\bcmake\b|\bninja\b'
$MatchesFound = @($Inventory | Where-Object {
    $_.ProcessId -ne $PID -and
    ($_.Name -match $BuildNames -or
    ($_.Name -match '^(dotnet|cmd|powershell|pwsh|pythonw?|wsl)\.exe$' -and $_.CommandLine -match $Scripts))
} | Select-Object Name,ProcessId)
$Indeterminate = @($Inventory | Where-Object { $_.Name -match '^(dotnet|cmd|powershell|pwsh|pythonw?)\.exe$' -and -not $_.CommandLine } | Select-Object Name,ProcessId)
$Lease = @(Get-Content -LiteralPath (Join-Path $Root 'shieldbreak-desktop.lease'))
$LeaseClear = $Lease -contains 'released=1' -and $Lease -contains 'holder=none' -and @($Lease | Where-Object { $_ -match '^(released|holder)=' }).Count -eq 2
$Claims = @(Get-ChildItem -LiteralPath $Root -File | Where-Object { $_.Name -match '(?i)claim' } | ForEach-Object {
    $First = Get-Content -LiteralPath $_.FullName -TotalCount 1
    [pscustomobject]@{ name=$_.Name; released=($First -match '^released: shieldbreak-qa task t_[0-9a-f]{8}$') }
})
$Stamp = [DateTimeOffset]::Now.ToString('o')
[pscustomobject]@{at=$Stamp; counted_processes=$Inventory.Count; matches=$MatchesFound; unavailable_command_lines=$Indeterminate; lease_released=$LeaseClear; claims=$Claims} | ConvertTo-Json -Compress -Depth 5
if ($MatchesFound.Count -or $Indeterminate.Count -or -not $LeaseClear -or $Claims.Count -lt 2 -or @($Claims | Where-Object { -not $_.released }).Count) { exit 2 }
