# Downloads the public-domain NASA images behind Keel's photoreal windows into Art\Export\Textures\Space.
# (The cloud sessions can't reach these hosts; run this on the desktop.) If a URL has moved, open the page in the
# comment, take the listed file, and save it under the target name (keep its extension).
$ErrorActionPreference = "Stop"
$dest = Join-Path $PSScriptRoot "..\Art\Export\Textures\Space"
New-Item -ItemType Directory -Force -Path $dest | Out-Null
$files = @(
    # NASA SVS 4851, Deep Star Maps 2020 (celestial coordinates, 8k EXR): https://svs.gsfc.nasa.gov/4851
    @{ Url = "https://svs.gsfc.nasa.gov/vis/a000000/a004800/a004851/starmap_2020_8k.exr"; Name = "T_SB_SpaceStars.exr" },
    # NASA/JPL/SSI PIA07782, Cassini cylindrical map of Jupiter: https://photojournal.jpl.nasa.gov/catalog/PIA07782
    @{ Url = "https://assets.science.nasa.gov/content/dam/science/psd/photojournal/pia/pia07/pia07782/PIA07782.tif"; Name = "T_SB_SpacePlanet.tif" },
    # NASA SVS 4720, CGI Moon Kit (LRO colour, 4k): https://svs.gsfc.nasa.gov/4720
    @{ Url = "https://assets.science.nasa.gov/content/dam/science/cds/svs/a000000/a004700/a004720/lroc_color_poles_4k.tif"; Name = "T_SB_SpaceMoon.tif" }
)

function Confirm-SpacePhoto([string]$Path, [string]$Name) {
    $stream = [IO.File]::OpenRead($Path)
    try {
        $size = $stream.Length
        $bytes = New-Object byte[] 4
        $count = $stream.Read($bytes, 0, $bytes.Length)
    } finally {
        $stream.Dispose()
    }
    $header = [BitConverter]::ToString($bytes, 0, $count)
    Write-Host ("  {0}: {1:N1} MB, header {2}" -f $Name, ($size / 1MB), $header)
    if ($size -lt 1MB) { throw "$Name is under 1 MB ($size bytes). Check for an incomplete download or HTML error page." }
    $valid = if ($Name.EndsWith(".exr")) { $header -eq "76-2F-31-01" } else { $header -in "49-49-2A-00", "4D-4D-00-2A" }
    if (-not $valid) { throw "$Name has the wrong file signature ($header). Check the source page listed in this script." }
    # Record the digest for comparison between desktop runs. The source list has no pinned hashes.
    Write-Host "  SHA256 $((Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash)"
}

foreach ($f in $files) {
    $out = Join-Path $dest $f.Name
    if (Test-Path -LiteralPath $out -PathType Leaf) {
        Write-Host "have $($f.Name)"
        Confirm-SpacePhoto $out $f.Name
        continue
    }
    Write-Host "downloading $($f.Url)"
    # A failed request must never become a cache hit on the next run.
    $temp = "$out.$([Guid]::NewGuid()).part"
    try {
        Invoke-WebRequest -Uri $f.Url -OutFile $temp -UseBasicParsing -TimeoutSec 300
        Confirm-SpacePhoto $temp $f.Name
        [IO.File]::Move($temp, $out)
    } catch {
        throw "Cannot download $($f.Name) from $($f.Url). $($_.Exception.Message) See the source page in this script if the URL moved."
    } finally {
        if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Force }
    }
}
