# Run without arguments against the Windows archive, or pass -StageRoot Saved\StagedBuilds\Windows.
# Package.bat also runs -SourceContent before UAT. No access to a Zen server is needed.
[CmdletBinding(DefaultParameterSetName = 'Stage')]
param(
    [Parameter(Mandatory, ParameterSetName = 'Source')]
    [string] $SourceContent,

    [Parameter(ParameterSetName = 'Stage')]
    [string] $StageRoot = "$PSScriptRoot\..\Saved\Packaged\Windows",
    [Parameter(ParameterSetName = 'Stage')]
    [string] $UnrealPak = "$env:USERPROFILE\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealPak.exe",
    [Parameter(ParameterSetName = 'Stage')]
    [string] $ExpectedStampPath
)

$ErrorActionPreference = 'Stop'
# Keep in sync with BuildKeelPackKit, Pack(), and the ceiling/floor probes in Arena and MapArt.
$base = 'Modular_Scifi_Mechanic_Base/Mesh/SM'
$required = @(
    "$base/SRTUCTURE/CEILING/SM_CEILING_05"
    "$base/SRTUCTURE/DOOR_FRAME/SM_DOOR_FRAME_01_OUTSIDE"
    "$base/SRTUCTURE/FLOOR/SM_FLOOR_05"
    "$base/SRTUCTURE/FLOOR/SM_FLOOR_07"
    "$base/SRTUCTURE/FLOOR/SM_FLOOR_08"
    "$base/SRTUCTURE/WALL/SM_WALL_03_CORNER_CONVEX"
    "$base/SRTUCTURE/WALL/SM_WALL_07"
    "$base/SRTUCTURE/WALL/SM_WALL_09"
    "$base/SRTUCTURE/WALL/SM_WALL_12"
    "$base/SRTUCTURE/WALL/SM_WALL_13"
    "$base/CABLE_PIPE/SM_CABLE_MASS_01"
    "$base/PROP/BRACKET/SM_WALL_INSTALLATION_02"
    "$base/PROP/LAMP/SM_LAMP_01"
    "$base/PROP/LAMP/SM_LAMP_04"
    "$base/PROP/MACHINE/SM_ELECTRIC_BOX_01_CLOSE"
    "$base/PROP/OTHERS/SM_PANEL_01"
    "$base/PROP/STAIRS/SM_STAIRS_01"
    'StarterBundle/ModularSci_Int/Meshes/SM_FloorPanel_A_2'
    'StarterBundle/ModularSci_Int/Meshes/SM_FloorPanel_D'
    'StarterBundle/ModularScifiProps/Meshes/SM_Floor_B'
)

function Test-NonemptyFile([string] $Path) {
    return (Test-Path -LiteralPath $Path -PathType Leaf) -and (Get-Item -LiteralPath $Path).Length -gt 0
}

function Read-ContainerIndex([System.IO.FileInfo] $Container) {
    if (!(Test-Path -LiteralPath $UnrealPak -PathType Leaf)) {
        throw "Cannot inspect $Container without UnrealPak. Supply -UnrealPak <path>."
    }

    $csv = Join-Path ([IO.Path]::GetTempPath()) ("Keel-" + [guid]::NewGuid() + '.csv')
    try {
        if ($Container.Extension -eq '.utoc') {
            $data = [IO.Path]::ChangeExtension($Container.FullName, '.ucas')
            if (!(Test-NonemptyFile $data)) { throw "Missing or empty IoStore data: $data" }
            $options = @('IoStore', "-List=$($Container.FullName)", "-Csv=$csv")
        } else {
            $options = @($Container.FullName, '-List', "-Csv=$csv")
        }
        Write-Host "Inspecting $($Container.Name)"
        & $UnrealPak @options | Out-Host
        if ($LASTEXITCODE -ne 0 -or !(Test-NonemptyFile $csv)) {
            throw "UnrealPak failed to list $Container (exit $LASTEXITCODE)."
        }

        # IoStore and legacy pak CSV schemas differ. Match full package paths or mounted
        # filenames, never a folder name, substring, companion bulk file or container size.
        foreach ($row in [IO.File]::ReadLines($csv)) {
            if ($row.Replace('\', '/') -match '(?:^|[,"\s])(?:(?:\.\./)*|/)(?:Game/|(?:Shieldbreak/)?Content/)?((?:Modular_Scifi_Mechanic_Base|StarterBundle)/[\w/]+)(?:\.uasset)?(?=$|[,"\s])') {
                $found[$Matches[1]] = $true
            }
        }
    } finally {
        if (Test-Path -LiteralPath $csv) { Remove-Item -LiteralPath $csv }
    }
}

$source = $PSCmdlet.ParameterSetName -eq 'Source'
$content = if ($source) { $SourceContent } else { Join-Path $StageRoot 'Shieldbreak/Content' }
if (!(Test-Path -LiteralPath $content -PathType Container)) { throw "Missing content directory: $content" }

if ($ExpectedStampPath) {
    $stamp = Join-Path $content 'Splash/BuildStamp.txt'
    $expected = [IO.File]::ReadAllText($ExpectedStampPath).Trim()
    if (!$expected -or !(Test-NonemptyFile $stamp) -or (Get-Content -LiteralPath $stamp -Raw).Trim() -cne $expected) {
        throw "Missing or stale build stamp: $stamp"
    }
}

$found = @{}
$paks = Join-Path $content 'Paks'
if (!$source -and (Test-Path -LiteralPath $paks -PathType Container)) {
    # With IoStore the companion .pak holds non-package files. global.utoc is engine metadata.
    $containers = @(Get-ChildItem -LiteralPath $paks -File -Filter '*.utoc' | Where-Object Name -ne 'global.utoc')
    if (!$containers.Count) { $containers = @(Get-ChildItem -LiteralPath $paks -File -Filter '*.pak') }
    foreach ($container in $containers) { Read-ContainerIndex $container }
}

foreach ($mesh in $required) {
    if (Test-NonemptyFile (Join-Path $content "$mesh.uasset")) { $found[$mesh] = $true }
}
$missing = @($required | Where-Object { !$found.ContainsKey($_) })
if ($missing.Count) {
    throw "Missing Keel Fab meshes under $content ($($missing.Count)): $($missing -join ', ')"
}
Write-Host "Verified all $($required.Count) Keel Fab meshes under $content."
