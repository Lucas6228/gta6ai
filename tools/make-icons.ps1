# make-icons.ps1 -- generates every app icon from mobile/icon-source.jpg.
#
# If the source image is missing it falls back to a GDI+ drawing of a purple
# GTA6 / NATIVE C++ poster, so a fresh checkout can still produce icons. The
# source image is a rounded purple square on white; the white corner pixels are
# flood-filled with the matching purple gradient so the OS can mask the icon
# without white wedges. Run from anywhere:
#
#   powershell -ExecutionPolicy Bypass -File tools/make-icons.ps1
#
# Outputs:
#   mobile/icon-1024.png                      source art (full bleed)
#   mobile/icon-512.png                       README / store preview
#   mobile/android/.../mipmap-*/ic_launcher*.png
#   mobile/android/.../mipmap-*/ic_launcher_foreground.png
#   mobile/ios/Assets.xcassets/AppIcon.appiconset/AppIcon-1024.png

Add-Type -AssemblyName System.Drawing

# The source artwork is a rounded purple square on a white page. Apple and
# Android both mask the icon themselves, so the white corners have to go:
# flood-fill only the corner-connected white pixels with the same vertical
# purple gradient as the artwork's edge. The white wordmark and circuits are
# enclosed by purple, so they are never touched.
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Drawing;

public static class IconFix
{
    public static int FillWhiteCorners(Bitmap bmp, Color top, Color bottom, int threshold)
    {
        int w = bmp.Width, h = bmp.Height;
        bool[] seen = new bool[w * h];
        Queue<int> q = new Queue<int>();
        int filled = 0;

        Action<int, int> push = (x, y) =>
        {
            if (x < 0 || y < 0 || x >= w || y >= h) return;
            int i = y * w + x;
            if (seen[i]) return;
            Color c = bmp.GetPixel(x, y);
            if (c.R < threshold || c.G < threshold || c.B < threshold) return;
            seen[i] = true;
            q.Enqueue(i);
        };

        push(0, 0); push(w - 1, 0); push(0, h - 1); push(w - 1, h - 1);

        while (q.Count > 0)
        {
            int i = q.Dequeue();
            int x = i % w, y = i / w;
            float t = (float)y / (h - 1);
            Color c = Color.FromArgb(255,
                (int)(top.R + (bottom.R - top.R) * t),
                (int)(top.G + (bottom.G - top.G) * t),
                (int)(top.B + (bottom.B - top.B) * t));
            bmp.SetPixel(x, y, c);
            filled++;
            push(x - 1, y); push(x + 1, y); push(x, y - 1); push(x, y + 1);
        }
        return filled;
    }
}
'@

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
if (-not (Test-Path (Join-Path $root 'src'))) {
    throw "Run this from a checkout: expected src/ next to tools/."
}

$CANVAS = 1024

function Get-Font([single]$pixelSize, [string[]]$families, $style) {
    foreach ($name in $families) {
        try {
            $f = [System.Drawing.Font]::new($name, $pixelSize, $style, [System.Drawing.GraphicsUnit]::Pixel)
        } catch { continue }
        if ($f.Name -eq $name -or $f.FontFamily.Name -eq $name) { return $f }
        $f.Dispose()
    }
    return [System.Drawing.Font]::new('Arial', $pixelSize, $style, [System.Drawing.GraphicsUnit]::Pixel)
}

function New-RoundRect([single]$x, [single]$y, [single]$w, [single]$h, [single]$r) {
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = [Math]::Min($r * 2.0, [Math]::Min($w, $h))
    $path.AddArc($x, $y, $d, $d, 180, 90)
    $path.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $path.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
    $path.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $path.CloseFigure()
    return $path
}

function New-Graphics($bmp) {
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $g.CompositingQuality = [System.Drawing.Drawing2D.CompositingQuality]::HighQuality
    $g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit
    return $g
}

function Measure-Typo($g, [string]$text, $font) {
    return $g.MeasureString($text, $font, [System.Drawing.PointF]::new(100000, 100000),
        [System.Drawing.StringFormat]::GenericTypographic)
}

function Draw-Tracked($g, [string]$text, $font, $brush, [single]$centerX, [single]$top, [single]$tracking) {
    $widths = @()
    $total = 0.0
    foreach ($ch in $text.ToCharArray()) {
        $w = (Measure-Typo $g ([string]$ch) $font).Width
        if ($ch -eq ' ') { $w = $font.Size * 0.34 }
        $widths += $w
        $total += $w
    }
    $total += $tracking * ($text.Length - 1)
    $x = $centerX - $total * 0.5
    for ($i = 0; $i -lt $text.Length; $i++) {
        $g.DrawString([string]$text[$i], $font, $brush, $x, $top,
            [System.Drawing.StringFormat]::GenericTypographic)
        $x += $widths[$i] + $tracking
    }
}

function Draw-TextGlow($g, [string]$text, $font, [single]$x, [single]$y, [System.Drawing.Color]$core) {
    $glow = [System.Drawing.Color]::FromArgb(26, 255, 70, 210)
    for ($ring = 1; $ring -le 4; $ring++) {
        $steps = 8 * $ring
        for ($i = 0; $i -lt $steps; $i++) {
            $a = (2 * [Math]::PI * $i) / $steps
            $dx = [single]([Math]::Cos($a) * ($ring * 3.5))
            $dy = [single]([Math]::Sin($a) * ($ring * 3.5))
            $b = [System.Drawing.SolidBrush]::new($glow)
            $g.DrawString($text, $font, $b, $x + $dx, $y + $dy,
                [System.Drawing.StringFormat]::GenericTypographic)
            $b.Dispose()
        }
    }
    $b = [System.Drawing.SolidBrush]::new($core)
    $g.DrawString($text, $font, $b, $x, $y, [System.Drawing.StringFormat]::GenericTypographic)
    $b.Dispose()
}

function Render-Art([bool]$withBackground, [bool]$withFrame = $true) {
    $bmp = [System.Drawing.Bitmap]::new($CANVAS, $CANVAS, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = New-Graphics $bmp
    $g.Clear([System.Drawing.Color]::Transparent)

    if ($withBackground) {
        # Deep royal purple, lit from the top-left.
        $rect = [System.Drawing.Rectangle]::new(0, 0, $CANVAS, $CANVAS)
        $bg = [System.Drawing.Drawing2D.LinearGradientBrush]::new(
            $rect,
            [System.Drawing.Color]::FromArgb(255, 74, 23, 143),
            [System.Drawing.Color]::FromArgb(255, 16, 5, 45),
            52.0)
        $g.FillRectangle($bg, $rect)
        $bg.Dispose()

        # Magenta bloom behind the wordmark.
        $bloomRect = [System.Drawing.Rectangle]::new(-160, -300, 1344, 1344)
        $bloomPath = New-Object System.Drawing.Drawing2D.GraphicsPath
        $bloomPath.AddEllipse($bloomRect)
        $bloom = [System.Drawing.Drawing2D.PathGradientBrush]::new($bloomPath)
        $bloom.CenterColor = [System.Drawing.Color]::FromArgb(150, 255, 46, 196)
        $bloom.SurroundColors = @([System.Drawing.Color]::FromArgb(0, 255, 46, 196))
        $g.FillEllipse($bloom, $bloomRect)
        $bloom.Dispose()
        $bloomPath.Dispose()

        # Violet bloom at the bottom so the lower half is not dead space.
        $lowRect = [System.Drawing.Rectangle]::new(40, 560, 944, 720)
        $lowPath = New-Object System.Drawing.Drawing2D.GraphicsPath
        $lowPath.AddEllipse($lowRect)
        $low = [System.Drawing.Drawing2D.PathGradientBrush]::new($lowPath)
        $low.CenterColor = [System.Drawing.Color]::FromArgb(120, 132, 54, 235)
        $low.SurroundColors = @([System.Drawing.Color]::FromArgb(0, 132, 54, 235))
        $g.FillEllipse($low, $lowRect)
        $low.Dispose()
        $lowPath.Dispose()

        # Very subtle darkening at the corners keeps the wordmark crisp.
        $vignette = [System.Drawing.Drawing2D.LinearGradientBrush]::new(
            $rect,
            [System.Drawing.Color]::FromArgb(0, 0, 0, 0),
            [System.Drawing.Color]::FromArgb(70, 0, 0, 0),
            90.0)
        $g.FillRectangle($vignette, $rect)
        $vignette.Dispose()
    }

    # Neon rim.
    if ($withFrame) {
    $rimPen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(150, 255, 90, 220), 5.0)
    $rim = New-RoundRect 30 30 ($CANVAS - 60) ($CANVAS - 60) 176
    for ($i = 3; $i -ge 1; $i--) {
        $glowPen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(22, 255, 90, 220), 5.0 + $i * 7.0)
        $g.DrawPath($glowPen, $rim)
        $glowPen.Dispose()
    }
    $g.DrawPath($rimPen, $rim)
    $rimPen.Dispose()
    $rim.Dispose()
    }

    # --- GTA6 wordmark, auto-fitted to the safe area.
    $word = 'GTA6'
    $size = 320.0
    $font = Get-Font $size @('Arial Black', 'Segoe UI Black', 'Impact', 'Arial') ([System.Drawing.FontStyle]::Bold)
    $m = Measure-Typo $g $word $font
    while ($m.Width -gt 640 -and $size -gt 120) {
        $size -= 6.0
        $font.Dispose()
        $font = Get-Font $size @('Arial Black', 'Segoe UI Black', 'Impact', 'Arial') ([System.Drawing.FontStyle]::Bold)
        $m = Measure-Typo $g $word $font
    }

    # --- AI badge to the right of the wordmark.
    $badgeFont = Get-Font 86 @('Arial Black', 'Segoe UI Black', 'Arial') ([System.Drawing.FontStyle]::Bold)
    $badgeText = 'AI'
    $badgeM = Measure-Typo $g $badgeText $badgeFont
    $badgeW = [single]($badgeM.Width + 46)
    $badgeH = [single]($badgeM.Height + 18)
    $gap = 26.0
    $groupW = [single]($m.Width + $gap + $badgeW)
    $groupX = (($CANVAS - $groupW) / 2.0)
    $wordX = [single]$groupX
    $wordTop = [single](470.0 - $m.Height * 0.5)

    Draw-TextGlow $g $word $font $wordX $wordTop ([System.Drawing.Color]::White)

    $badgeX = [single]($wordX + $m.Width + $gap)
    $badgeY = [single]($wordTop + $m.Height * 0.5 - $badgeH * 0.5 + 6.0)
    $badgePath = New-RoundRect $badgeX $badgeY $badgeW $badgeH 24.0
    $badgeBrush = [System.Drawing.Drawing2D.LinearGradientBrush]::new(
        ([System.Drawing.RectangleF]::new($badgeX, $badgeY, $badgeW, $badgeH)),
        [System.Drawing.Color]::FromArgb(255, 255, 226, 138),
        [System.Drawing.Color]::FromArgb(255, 233, 168, 34),
        90.0)
    $g.FillPath($badgeBrush, $badgePath)
    $badgeBrush.Dispose()

    $badgeInk = [System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(255, 42, 20, 0))
    $g.DrawString($badgeText, $badgeFont, $badgeInk,
        [single]($badgeX + 23), [single]($badgeY + 4),
        [System.Drawing.StringFormat]::GenericTypographic)
    $badgeInk.Dispose()
    $badgePath.Dispose()

    # --- Gold divider.
    $linePen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(190, 240, 190, 92), 4.0)
    $g.DrawLine($linePen, [single](($CANVAS - 300) / 2.0), 706.0, [single](($CANVAS + 300) / 2.0), 706.0)
    $linePen.Dispose()

    # --- NATIVE C++ subtitle.
    $subFont = Get-Font 84 @('Segoe UI Semibold', 'Segoe UI', 'Arial') ([System.Drawing.FontStyle]::Bold)
    $subBrush = [System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(238, 244, 240, 255))
    Draw-Tracked $g 'NATIVE C++' $subFont $subBrush 512.0 748.0 9.0
    $subBrush.Dispose()
    $subFont.Dispose()

    # --- Corner tick marks: arcade poster feel, cheap to draw.
    if ($withFrame) {
    $tickPen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(110, 255, 255, 255), 3.0)
    $g.DrawLine($tickPen, 92.0, 92.0, 172.0, 92.0)
    $g.DrawLine($tickPen, 92.0, 92.0, 92.0, 172.0)
    $g.DrawLine($tickPen, ($CANVAS - 92.0), 92.0, ($CANVAS - 172.0), 92.0)
    $g.DrawLine($tickPen, ($CANVAS - 92.0), 92.0, ($CANVAS - 92.0), 172.0)
    $g.DrawLine($tickPen, 92.0, ($CANVAS - 92.0), 172.0, ($CANVAS - 92.0))
    $g.DrawLine($tickPen, 92.0, ($CANVAS - 92.0), 92.0, ($CANVAS - 172.0))
    $g.DrawLine($tickPen, ($CANVAS - 92.0), ($CANVAS - 92.0), ($CANVAS - 172.0), ($CANVAS - 92.0))
    $g.DrawLine($tickPen, ($CANVAS - 92.0), ($CANVAS - 92.0), ($CANVAS - 92.0), ($CANVAS - 172.0))
    $tickPen.Dispose()
    }

    $font.Dispose()
    $badgeFont.Dispose()
    $g.Dispose()
    return $bmp
}

function Save-Png($src, [string]$path, [int]$size, [bool]$flat) {
    $dir = Split-Path -Parent $path
    if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
    $fmt = if ($flat) { [System.Drawing.Imaging.PixelFormat]::Format24bppRgb } else { [System.Drawing.Imaging.PixelFormat]::Format32bppArgb }
    $bmp = [System.Drawing.Bitmap]::new($size, $size, $fmt)
    $g = New-Graphics $bmp
    $g.Clear($(if ($flat) { [System.Drawing.Color]::FromArgb(255, 24, 8, 58) } else { [System.Drawing.Color]::Transparent }))
    $g.DrawImage($src, ([System.Drawing.Rectangle]::new(0, 0, $size, $size)))
    $g.Dispose()
    $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    Write-Host "  $path"
}

function Save-RoundPng($src, [string]$path, [int]$size) {
    $dir = Split-Path -Parent $path
    if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
    $bmp = [System.Drawing.Bitmap]::new($size, $size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = New-Graphics $bmp
    $g.Clear([System.Drawing.Color]::Transparent)
    $pathCircle = New-Object System.Drawing.Drawing2D.GraphicsPath
    $pathCircle.AddEllipse(0, 0, $size, $size)
    $g.SetClip($pathCircle)
    $g.DrawImage($src, ([System.Drawing.Rectangle]::new(0, 0, $size, $size)))
    $g.ResetClip()
    $pathCircle.Dispose()
    $g.Dispose()
    $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    Write-Host "  $path"
}

function Get-Foreground($art, [int]$size) {
    # Adaptive-icon foreground: the whole square artwork scaled to the 72dp
    # visible area of the 108dp layer. The mask circle is inscribed in that
    # square, so the artwork's own purple corners never show against the
    # background layer.
    $bmp = [System.Drawing.Bitmap]::new($size, $size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = New-Graphics $bmp
    $g.Clear([System.Drawing.Color]::Transparent)
    $inner = [int][Math]::Round($size * (2.0 / 3.0))
    $off = [int](($size - $inner) / 2)
    $g.DrawImage($art, ([System.Drawing.Rectangle]::new($off, $off, $inner, $inner)))
    $g.Dispose()
    return $bmp
}

$mobile = Join-Path $root 'mobile'
$source = Join-Path $mobile 'icon-source.jpg'

Write-Host 'Loading icon artwork...'
if (Test-Path $source) {
    $img = [System.Drawing.Image]::FromFile($source)
    $art = [System.Drawing.Bitmap]::new($CANVAS, $CANVAS, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = New-Graphics $art
    $g.Clear([System.Drawing.Color]::Transparent)
    $g.DrawImage($img, ([System.Drawing.Rectangle]::new(0, 0, $CANVAS, $CANVAS)))
    $g.Dispose()
    $img.Dispose()
    $filled = [IconFix]::FillWhiteCorners($art,
        [System.Drawing.Color]::FromArgb(255, 196, 111, 241),
        [System.Drawing.Color]::FromArgb(255, 124, 26, 201), 236)
    Write-Host "  source: $source (filled $filled corner pixels)"
} else {
    $art = Render-Art $true
}
# The adaptive foreground is the artwork itself, scaled to the safe area.
$plain = $art
Save-Png $art (Join-Path $mobile 'icon-1024.png') 1024 $false
Save-Png $art (Join-Path $mobile 'icon-512.png') 512 $false

$androidRes = Join-Path $root 'mobile/android/app/src/main/res'
$densities = @{
    'mdpi'    = 48
    'hdpi'    = 72
    'xhdpi'   = 96
    'xxhdpi'  = 144
    'xxxhdpi' = 192
}
Write-Host 'Android launcher icons...'
foreach ($d in $densities.Keys) {
    $px = $densities[$d]
    $dir = Join-Path $androidRes "mipmap-$d"
    Save-Png $art (Join-Path $dir 'ic_launcher.png') $px $false
    Save-RoundPng $art (Join-Path $dir 'ic_launcher_round.png') $px
}

# Adaptive foreground follows the 108dp grid.
$fgSizes = @{
    'mdpi'    = 108
    'hdpi'    = 162
    'xhdpi'   = 216
    'xxhdpi'  = 324
    'xxxhdpi' = 432
}
foreach ($d in $fgSizes.Keys) {
    $fg = Get-Foreground $plain $fgSizes[$d]
    Save-Png $fg (Join-Path $androidRes "mipmap-$d/ic_launcher_foreground.png") $fgSizes[$d] $false
    $fg.Dispose()
}

$iosIcon = Join-Path $root 'mobile/ios/Assets.xcassets/AppIcon.appiconset'
Write-Host 'iOS app icon...'
Save-Png $art (Join-Path $iosIcon 'AppIcon-1024.png') 1024 $true

$art.Dispose()
Write-Host 'Done.'
