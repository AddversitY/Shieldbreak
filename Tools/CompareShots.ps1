# Pairs before/after screenshots by view name, lists any missing views, runs lightweight sRGB clipped-white pixel %
# triage (noting sRGB PNGs are triage, not true HDR), and builds a side-by-side comparison contact sheet JPG.
#
# Single-folder tag mode (standard Saved\Screenshots\Shots naming: <map>_<tag>_<view>.png):
#   powershell -ExecutionPolicy Bypass -File Tools\CompareShots.ps1 -Src Saved\Screenshots\Shots -BeforeTag nopass2 -AfterTag pass2 -Out docs\playtests\keel_pass2_ab
#
# Two-folder mode:
#   powershell -ExecutionPolicy Bypass -File Tools\CompareShots.ps1 -BeforeDir <beforeFolder> -AfterDir <afterFolder> -Out <outFolder>
param(
    [string]$Src = "",
    [string]$BeforeDir = "",
    [string]$AfterDir = "",
    [string]$BeforeTag = "",
    [string]$AfterTag = "",
    [string]$Map = "keel",
    [Parameter(Mandatory = $true)] [string]$Out,
    [int]$CellWidth = 640,
    [int]$CellHeight = 360,
    [ValidateRange(0, 255)] [int]$ClipThreshold = 250,
    [double]$ClipWarnPct = 2.0,
    [double]$ClipDeltaWarnPct = 0.5,
    [int]$Quality = 88
)

$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing
$Out = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Out)

if (-not ([System.Management.Automation.PSTypeName]'ShieldbreakCompareTriage').Type) {
    # PowerShell 7 forwards Bitmap and Rectangle to separate assemblies.
    $drawingReferences = @("System.Drawing")
    if ($PSVersionTable.PSEdition -eq "Core") {
        $drawingReferences = @([System.Drawing.Bitmap].Assembly.Location,
            [System.Drawing.Rectangle].Assembly.Location, "System.Runtime.InteropServices")
    }
    Add-Type -ReferencedAssemblies $drawingReferences -TypeDefinition @"
using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;

public struct ShieldbreakCompareStats {
    public double ClippedPct;
    public double PureWhitePct;
    public double MeanLuma;
}

public static class ShieldbreakCompareTriage {
    public static ShieldbreakCompareStats Analyze(Bitmap bmp, int threshold) {
        int w = bmp.Width;
        int h = bmp.Height;
        long total = (long)w * (long)h;
        ShieldbreakCompareStats stats = new ShieldbreakCompareStats();
        if (total <= 0) return stats;

        Rectangle rect = new Rectangle(0, 0, w, h);
        BitmapData data = bmp.LockBits(rect, ImageLockMode.ReadOnly, PixelFormat.Format24bppRgb);
        try {
            byte[] buf = new byte[w * 3];
            long clipped = 0;
            long pureWhite = 0;
            double lumaSum = 0.0;
            for (int y = 0; y < h; y++) {
                // Scan0 can point to the high end of a negative-stride bitmap.
                Marshal.Copy(IntPtr.Add(data.Scan0, y * data.Stride), buf, 0, buf.Length);
                for (int x = 0; x < w; x++) {
                    int idx = x * 3;
                    byte b = buf[idx];
                    byte g = buf[idx + 1];
                    byte r = buf[idx + 2];
                    if (r >= threshold && g >= threshold && b >= threshold) {
                        clipped++;
                        if (r == 255 && g == 255 && b == 255) pureWhite++;
                    }
                    lumaSum += 0.2126 * r + 0.7152 * g + 0.0722 * b;
                }
            }
            stats.ClippedPct = (clipped * 100.0) / total;
            stats.PureWhitePct = (pureWhite * 100.0) / total;
            stats.MeanLuma = lumaSum / total;
        } finally {
            bmp.UnlockBits(data);
        }
        return stats;
    }
}
"@
}

function Get-ViewSortKey([string]$ViewName) {
    if ($ViewName -match '^(\d+)_(.*)$') {
        return "{0:D6}_{1}" -f [int]$Matches[1], $Matches[2]
    }
    return "999999_$ViewName"
}

function Collect-ViewsFromFolder {
    param([string]$Dir, [string]$Tag, [string]$MapPrefix)
    if (!(Test-Path -LiteralPath $Dir)) {
        throw "Directory not found: $Dir"
    }
    $views = @{}
    $files = Get-ChildItem -LiteralPath $Dir -File -Filter "*.png" | Sort-Object Name
    foreach ($f in $files) {
        $base = $f.BaseName
        $view = $null
        if ($Tag) {
            $prefix = if ($MapPrefix -and $MapPrefix -ne "*") { "${MapPrefix}_${Tag}_" } else { "" }
            if ($prefix) {
                if ($base.StartsWith($prefix, [System.StringComparison]::OrdinalIgnoreCase)) {
                    $view = $base.Substring($prefix.Length)
                }
            } else {
                $escapedTag = [regex]::Escape($Tag)
                if ($base -match "^[^_]+_${escapedTag}_(.+)$") {
                    $view = $Matches[1]
                } elseif ($base.StartsWith("${Tag}_", [System.StringComparison]::OrdinalIgnoreCase)) {
                    $view = $base.Substring($Tag.Length + 1)
                }
            }
        } else {
            # Two-folder mode without explicit tags: strip <map>_<tag>_ if it matches Shieldbreak's shot convention.
            if ($MapPrefix -and $MapPrefix -ne "*" -and $base -match "^$([regex]::Escape($MapPrefix))_[^_]+_(.+)$") {
                $view = $Matches[1]
            } else {
                $view = $base
            }
        }
        if ($view) {
            if ($views.ContainsKey($view)) {
                throw "Multiple screenshots for '$view' in '$Dir'. Select one run with -BeforeTag or -AfterTag."
            }
            $views[$view] = $f
        }
    }
    return $views
}

function Analyze-Png([string]$Path, [int]$Threshold) {
    $bmp = New-Object System.Drawing.Bitmap $Path
    try {
        $st = [ShieldbreakCompareTriage]::Analyze($bmp, $Threshold)
        return [pscustomobject]@{
            ClippedPct = [math]::Round($st.ClippedPct, 2)
            PureWhitePct = [math]::Round($st.PureWhitePct, 2)
            MeanLuma = [math]::Round($st.MeanLuma, 1)
        }
    } finally {
        $bmp.Dispose()
    }
}

# Resolve input mode.
$useSingleFolder = -not [string]::IsNullOrWhiteSpace($Src)
if ($useSingleFolder) {
    if ([string]::IsNullOrWhiteSpace($BeforeTag) -or [string]::IsNullOrWhiteSpace($AfterTag)) {
        throw "Single-folder mode (-Src) requires both -BeforeTag and -AfterTag."
    }
    if ($BeforeTag -eq $AfterTag) { throw "Choose different tags for the two runs in -Src." }
    $beforeViews = Collect-ViewsFromFolder -Dir $Src -Tag $BeforeTag -MapPrefix $Map
    $afterViews = Collect-ViewsFromFolder -Dir $Src -Tag $AfterTag -MapPrefix $Map
    $beforeLabel = $BeforeTag
    $afterLabel = $AfterTag
} else {
    if ([string]::IsNullOrWhiteSpace($BeforeDir) -or [string]::IsNullOrWhiteSpace($AfterDir)) {
        throw "Provide either (-Src + -BeforeTag + -AfterTag) or (-BeforeDir + -AfterDir)."
    }
    $beforeViews = Collect-ViewsFromFolder -Dir $BeforeDir -Tag $BeforeTag -MapPrefix $Map
    $afterViews = Collect-ViewsFromFolder -Dir $AfterDir -Tag $AfterTag -MapPrefix $Map
    $beforeLabel = if ($BeforeTag) { $BeforeTag } else { Split-Path -Leaf $BeforeDir }
    $afterLabel = if ($AfterTag) { $AfterTag } else { Split-Path -Leaf $AfterDir }
}

New-Item -ItemType Directory -Path $Out -Force | Out-Null

$allViewNames = @($beforeViews.Keys + $afterViews.Keys | Select-Object -Unique | Sort-Object { Get-ViewSortKey $_ })
if ($allViewNames.Count -eq 0) {
    throw "No matching PNG screenshots found for comparison."
}

$paired = New-Object System.Collections.Generic.List[object]
$missingInAfter = New-Object System.Collections.Generic.List[string]
$missingInBefore = New-Object System.Collections.Generic.List[string]
$triageRows = New-Object System.Collections.Generic.List[object]

foreach ($v in $allViewNames) {
    $hasBefore = $beforeViews.ContainsKey($v)
    $hasAfter = $afterViews.ContainsKey($v)
    $bFile = if ($hasBefore) { $beforeViews[$v] } else { $null }
    $aFile = if ($hasAfter) { $afterViews[$v] } else { $null }
    $bStats = if ($bFile) { Analyze-Png -Path $bFile.FullName -Threshold $ClipThreshold } else { $null }
    $aStats = if ($aFile) { Analyze-Png -Path $aFile.FullName -Threshold $ClipThreshold } else { $null }

    $status = if ($hasBefore -and $hasAfter) {
        "paired"
    } elseif ($hasBefore) {
        $missingInAfter.Add($v)
        "missing_in_after"
    } else {
        $missingInBefore.Add($v)
        "missing_in_before"
    }

    $deltaClip = if ($bStats -and $aStats) { [math]::Round($aStats.ClippedPct - $bStats.ClippedPct, 2) } else { $null }
    $deltaLuma = if ($bStats -and $aStats) { [math]::Round($aStats.MeanLuma - $bStats.MeanLuma, 1) } else { $null }
    $flagged = $false
    if ($aStats -and $aStats.ClippedPct -ge $ClipWarnPct) { $flagged = $true }
    if ($null -ne $deltaClip -and $deltaClip -ge $ClipDeltaWarnPct) { $flagged = $true }

    $row = [pscustomobject]@{
        View = $v
        Status = $status
        BeforeFile = if ($bFile) { $bFile.Name } else { "" }
        AfterFile = if ($aFile) { $aFile.Name } else { "" }
        BeforeClipPct = if ($bStats) { $bStats.ClippedPct } else { $null }
        AfterClipPct = if ($aStats) { $aStats.ClippedPct } else { $null }
        DeltaClipPct = $deltaClip
        BeforePureWhitePct = if ($bStats) { $bStats.PureWhitePct } else { $null }
        AfterPureWhitePct = if ($aStats) { $aStats.PureWhitePct } else { $null }
        BeforeMeanLuma = if ($bStats) { $bStats.MeanLuma } else { $null }
        AfterMeanLuma = if ($aStats) { $aStats.MeanLuma } else { $null }
        DeltaMeanLuma = $deltaLuma
        ClipFlagged = $flagged
    }
    $triageRows.Add($row)
    if ($status -eq "paired") {
        $paired.Add([pscustomobject]@{ Row = $row; BeforePath = $bFile.FullName; AfterPath = $aFile.FullName })
    }
}

$csvOut = Join-Path $Out "comparison_triage.csv"
$triageRows | Export-Csv -LiteralPath $csvOut -NoTypeInformation

# Build side-by-side contact sheet JPG for all paired views.
$safeBefore = ($beforeLabel -replace '[^a-zA-Z0-9_-]', '_')
$safeAfter = ($afterLabel -replace '[^a-zA-Z0-9_-]', '_')
$sheetPath = Join-Path $Out "compare_${safeBefore}_vs_${safeAfter}.jpg"

if ($paired.Count -gt 0) {
    $labelH = 26
    $headerH = 30
    $footerH = 28
    $totalW = 2 * $CellWidth
    $totalH = $headerH + ($paired.Count * ($CellHeight + $labelH)) + $footerH

    $sheet = New-Object System.Drawing.Bitmap $totalW, $totalH
    $g = [System.Drawing.Graphics]::FromImage($sheet)
    $g.Clear([System.Drawing.Color]::FromArgb(18, 18, 22))
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic

    $headerFont = New-Object System.Drawing.Font "Segoe UI", 12, ([System.Drawing.FontStyle]::Bold)
    $rowFont = New-Object System.Drawing.Font "Segoe UI", 10
    $footerFont = New-Object System.Drawing.Font "Segoe UI", 9
    $barBrush = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(32, 34, 40))
    $flagBarBrush = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(72, 34, 24))

    try {
        $g.DrawString("BEFORE: $beforeLabel   |   AFTER: $afterLabel   (paired: $($paired.Count), missing: $($missingInAfter.Count + $missingInBefore.Count))",
            $headerFont, [System.Drawing.Brushes]::White, 8, 5)
        $y = $headerH
        foreach ($p in $paired) {
            $r = $p.Row
            $sign = if ($r.DeltaClipPct -gt 0) { "+" } else { "" }
            $flagTag = if ($r.ClipFlagged) { "  [CLIP]" } else { "" }
            $bar = if ($r.ClipFlagged) { $flagBarBrush } else { $barBrush }
            $textBrush = if ($r.ClipFlagged) { [System.Drawing.Brushes]::Gold } else { [System.Drawing.Brushes]::White }

            $g.FillRectangle($bar, 0, $y, $totalW, $labelH)
            $rowText = "$($r.View)   |   before: clip $($r.BeforeClipPct)% (luma $($r.BeforeMeanLuma))   |   after: clip $($r.AfterClipPct)% (luma $($r.AfterMeanLuma), delta ${sign}$($r.DeltaClipPct)%)$flagTag"
            $g.DrawString($rowText, $rowFont, $textBrush, 8, $y + 4)

            $imgB = [System.Drawing.Image]::FromFile($p.BeforePath)
            try { $g.DrawImage($imgB, 0, $y + $labelH, $CellWidth, $CellHeight) } finally { $imgB.Dispose() }

            $imgA = [System.Drawing.Image]::FromFile($p.AfterPath)
            try { $g.DrawImage($imgA, $CellWidth, $y + $labelH, $CellWidth, $CellHeight) } finally { $imgA.Dispose() }

            $y += $CellHeight + $labelH
        }
        $footer = "Note: Clipped-white % (sRGB RGB>=$ClipThreshold, warn>=$ClipWarnPct% or delta>=+$ClipDeltaWarnPct%) is lightweight 8-bit sRGB PNG triage, not true HDR luminance."
        $g.DrawString($footer, $footerFont, [System.Drawing.Brushes]::LightGray, 8, $y + 6)

        $codec = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq "image/jpeg" }
        $encParams = New-Object System.Drawing.Imaging.EncoderParameters 1
        $encParams.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter ([System.Drawing.Imaging.Encoder]::Quality, [long]$Quality)
        $sheet.Save($sheetPath, $codec, $encParams)
    } finally {
        $flagBarBrush.Dispose()
        $barBrush.Dispose()
        $footerFont.Dispose()
        $rowFont.Dispose()
        $headerFont.Dispose()
        $g.Dispose()
        $sheet.Dispose()
    }
}

# Build concise human-readable report.
$flaggedRows = @($triageRows | Where-Object { $_.ClipFlagged })
$reportLines = New-Object System.Collections.Generic.List[string]
$reportLines.Add("Shieldbreak shot comparison: $beforeLabel (before) vs $afterLabel (after)")
$reportLines.Add("Paired views: $($paired.Count)")
$reportLines.Add("Missing in after ($($missingInAfter.Count)): " + $(if ($missingInAfter.Count -gt 0) { $missingInAfter -join ", " } else { "none" }))
$reportLines.Add("Missing in before ($($missingInBefore.Count)): " + $(if ($missingInBefore.Count -gt 0) { $missingInBefore -join ", " } else { "none" }))
$reportLines.Add("sRGB clipped-white triage (RGB>=$ClipThreshold, warn>=$ClipWarnPct% or delta>=+$ClipDeltaWarnPct%): $($flaggedRows.Count) view(s) flagged.")
$reportLines.Add("Note: sRGB PNG clipped-white % is a lightweight triage signal, not true HDR luminance measurement.")
if ($flaggedRows.Count -gt 0) {
    $reportLines.Add("")
    $reportLines.Add("Flagged views:")
    foreach ($fr in $flaggedRows) {
        $reportLines.Add("  - $($fr.View): before=$($fr.BeforeClipPct)% -> after=$($fr.AfterClipPct)% (delta=$($fr.DeltaClipPct)%, after pure255=$($fr.AfterPureWhitePct)%, luma $($fr.BeforeMeanLuma)->$($fr.AfterMeanLuma))")
    }
}
if ($paired.Count -gt 0) {
    $reportLines.Add("")
    $reportLines.Add("Contact sheet: $sheetPath")
}
$reportLines.Add("Triage CSV: $csvOut")

$reportPath = Join-Path $Out "comparison_report.txt"
$reportLines | Set-Content -LiteralPath $reportPath -Encoding UTF8

$reportLines | ForEach-Object { Write-Host $_ }
Write-Host ""
$triageRows | Select-Object View, Status, BeforeClipPct, AfterClipPct, DeltaClipPct, BeforeMeanLuma, AfterMeanLuma, ClipFlagged | Format-Table -AutoSize
