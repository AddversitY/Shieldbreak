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
    @{ Url = "https://svs.gsfc.nasa.gov/vis/a000000/a004700/a004720/lroc_color_poles_4k.tif"; Name = "T_SB_SpaceMoon.tif" }
)
foreach ($f in $files) {
    $out = Join-Path $dest $f.Name
    if (Test-Path $out) { Write-Host "have $($f.Name)"; continue }
    Write-Host "downloading $($f.Url)"
    Invoke-WebRequest -Uri $f.Url -OutFile $out -UseBasicParsing
    Write-Host ("  {0:N1} MB" -f ((Get-Item $out).Length / 1MB))
}
