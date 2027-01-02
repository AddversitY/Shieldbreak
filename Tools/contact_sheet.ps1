# Builds a labelled contact sheet JPG from the PNGs in a folder (file name in the corner of each cell).
# Optional -ClipTriage annotates each tile with sRGB clipped-white pixel % (triage only, not true HDR).
# Usage: powershell -ExecutionPolicy Bypass -File Tools\contact_sheet.ps1 -Src <folder> -Filter "*.png" -Out <file.jpg> [-Cols 3] [-ClipTriage]
param(
    [Parameter(Mandatory = $true)] [string]$Src,
    [string]$Filter = "*.png",
    [Parameter(Mandatory = $true)] [string]$Out,
    [int]$Cols = 3,
    [switch]$ClipTriage,
    [ValidateRange(0, 255)] [int]$ClipThreshold = 250,
    [double]$ClipWarnPct = 2.0,
    [int]$Quality = 88
)

$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing
$Out = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Out)

if ($ClipTriage -and -not ([System.Management.Automation.PSTypeName]'ShieldbreakContactTriage').Type) {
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

public struct ShieldbreakClipStats {
    public double ClippedPct;
    public double PureWhitePct;
    public double MeanLuma;
}

public static class ShieldbreakContactTriage {
    public static ShieldbreakClipStats Analyze(Bitmap bmp, int threshold) {
        int w = bmp.Width;
        int h = bmp.Height;
        long total = (long)w * (long)h;
        ShieldbreakClipStats stats = new ShieldbreakClipStats();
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

$files = @(Get-ChildItem -LiteralPath $Src -Filter $Filter | Sort-Object Name)
if ($files.Count -eq 0) {
    throw "No files matched '$Filter' in '$Src'."
}
if ($Cols -lt 1) { $Cols = 1 }

$outDir = Split-Path -Parent $Out
if ($outDir -and !(Test-Path -LiteralPath $outDir)) {
    New-Item -ItemType Directory -Path $outDir -Force | Out-Null
}

$w = 640
$h = 360
$rows = [int][math]::Ceiling($files.Count / $Cols)
$footerH = if ($ClipTriage) { 26 } else { 0 }
$sheet = New-Object System.Drawing.Bitmap ($Cols * $w), ($rows * $h + $footerH)
$g = [System.Drawing.Graphics]::FromImage($sheet)
$g.Clear([System.Drawing.Color]::Black)
$g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
$font = New-Object System.Drawing.Font "Segoe UI", 12
$smallFont = New-Object System.Drawing.Font "Segoe UI", 10
$bgBrush = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(180, 0, 0, 0))
$warnBrush = [System.Drawing.Brushes]::OrangeRed

$triageRows = @()
$i = 0
try {
    foreach ($f in $files) {
        $bmp = New-Object System.Drawing.Bitmap $f.FullName
        try {
            $x = ($i % $Cols) * $w
            $y = [int][math]::Floor($i / $Cols) * $h
            $g.DrawImage($bmp, $x, $y, $w, $h)
            $label = $f.BaseName
            $textBrush = [System.Drawing.Brushes]::Yellow
            if ($ClipTriage) {
                $st = [ShieldbreakContactTriage]::Analyze($bmp, $ClipThreshold)
                $clipPct = [math]::Round($st.ClippedPct, 2)
                $purePct = [math]::Round($st.PureWhitePct, 2)
                $luma = [math]::Round($st.MeanLuma, 1)
                $flagged = $clipPct -ge $ClipWarnPct
                $label = "$($f.BaseName)  [clip $clipPct%]"
                if ($flagged) { $textBrush = $warnBrush }
                $triageRows += [pscustomobject]@{
                    File = $f.Name
                    ClippedWhitePct = $clipPct
                    PureWhitePct = $purePct
                    MeanLuma = $luma
                    Flagged = $flagged
                }
            }
            $g.FillRectangle($bgBrush, $x + 2, $y + 2, $w - 4, 24)
            $g.DrawString($label, $font, $textBrush, $x + 6, $y + 4)
        } finally {
            $bmp.Dispose()
        }
        $i++
    }
    if ($ClipTriage) {
        $note = "sRGB PNG clipped-white triage (RGB>=$ClipThreshold, warn>=$ClipWarnPct%): lightweight triage only, not true HDR luminance."
        $g.DrawString($note, $smallFont, [System.Drawing.Brushes]::LightGray, 6, $rows * $h + 4)
    }

    $codec = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq "image/jpeg" }
    $encParams = New-Object System.Drawing.Imaging.EncoderParameters 1
    $encParams.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter ([System.Drawing.Imaging.Encoder]::Quality, [long]$Quality)
    $sheet.Save($Out, $codec, $encParams)
} finally {
    $bgBrush.Dispose()
    $smallFont.Dispose()
    $font.Dispose()
    $g.Dispose()
    $sheet.Dispose()
}

if ($ClipTriage) {
    Write-Host "sRGB clipped-white triage (RGB>=$ClipThreshold, warn>=$ClipWarnPct%). Note: sRGB PNGs are triage only, not true HDR."
    $triageRows | Format-Table -AutoSize
}
Write-Host "Wrote contact sheet: $Out ($($files.Count) tiles)"
