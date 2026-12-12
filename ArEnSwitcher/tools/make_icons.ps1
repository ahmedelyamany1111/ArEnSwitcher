# Generates the two tray icons (active / paused) without external assets.
# Each .ico contains PNG-compressed 16..256 px images so Explorer can pick a
# crisp size for any DPI.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$assets = Join-Path (Split-Path -Parent $root) 'assets'
New-Item -ItemType Directory -Force -Path $assets | Out-Null

function New-RoundedRectPath([double]$x, [double]$y, [double]$w, [double]$h, [double]$radius) {
    $path = [System.Drawing.Drawing2D.GraphicsPath]::new()
    $d = $radius * 2.0
    $path.AddArc([float]$x, [float]$y, [float]$d, [float]$d, 180, 90)
    $path.AddArc([float]($x + $w - $d), [float]$y, [float]$d, [float]$d, 270, 90)
    $path.AddArc([float]($x + $w - $d), [float]($y + $h - $d), [float]$d, [float]$d, 0, 90)
    $path.AddArc([float]$x, [float]($y + $h - $d), [float]$d, [float]$d, 90, 90)
    $path.CloseFigure()
    return $path
}

function New-IconPng([int]$size, [string]$kind) {
    $bmp = [System.Drawing.Bitmap]::new($size, $size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit
    $g.Clear([System.Drawing.Color]::Transparent)

    $pad = [Math]::Max(1.0, [double]$size * 0.03)
    $radius = [Math]::Max(2.0, [double]$size * 0.22)
    $path = New-RoundedRectPath $pad $pad ([double]$size - 2.0 * $pad) ([double]$size - 2.0 * $pad) $radius

    if ($kind -eq 'active') {
        $c1 = [System.Drawing.Color]::FromArgb(255, 16, 148, 140)
        $c2 = [System.Drawing.Color]::FromArgb(255, 12, 82, 110)
    } else {
        $c1 = [System.Drawing.Color]::FromArgb(255, 132, 138, 146)
        $c2 = [System.Drawing.Color]::FromArgb(255, 76, 81, 88)
    }

    $rect = [System.Drawing.RectangleF]::new(0, 0, [float]$size, [float]$size)
    $brush = [System.Drawing.Drawing2D.LinearGradientBrush]::new($rect, $c1, $c2, [System.Drawing.Drawing2D.LinearGradientMode]::ForwardDiagonal)
    $g.FillPath($brush, $path)
    $brush.Dispose()

    $white = [System.Drawing.Brushes]::White

    if ($kind -eq 'active') {
        $fontSize = [float]([double]$size * 0.44)
        $font = [System.Drawing.Font]::new('Segoe UI', $fontSize, [System.Drawing.FontStyle]::Bold, [System.Drawing.GraphicsUnit]::Pixel)
        $fmt = [System.Drawing.StringFormat]::new()
        $fmt.Alignment = [System.Drawing.StringAlignment]::Center
        $fmt.LineAlignment = [System.Drawing.StringAlignment]::Center

        $left = [System.Drawing.RectangleF]::new(0, [float](-0.02 * $size), [float](0.58 * $size), [float](0.56 * $size))
        $right = [System.Drawing.RectangleF]::new([float](0.37 * $size), [float](0.44 * $size), [float](0.61 * $size), [float](0.54 * $size))
        $g.DrawString('A', $font, $white, $left, $fmt)
        $g.DrawString([string][char]0x0639, $font, $white, $right, $fmt)

        $fmt.Dispose()
        $font.Dispose()
    } else {
        $barW = [Math]::Max(1.5, [double]$size * 0.10)
        $barH = [double]$size * 0.38
        $gap = [double]$size * 0.10
        $y = ([double]$size - $barH) / 2.0
        $x1 = ([double]$size - (2.0 * $barW + $gap)) / 2.0

        $barBrush = [System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(235, 255, 255, 255))
        $b1 = New-RoundedRectPath $x1 $y $barW $barH ([double]$barW / 2.0)
        $b2 = New-RoundedRectPath ($x1 + $barW + $gap) $y $barW $barH ([double]$barW / 2.0)
        $g.FillPath($barBrush, $b1)
        $g.FillPath($barBrush, $b2)
        $b1.Dispose()
        $b2.Dispose()
        $barBrush.Dispose()
    }

    $g.Dispose()
    $path.Dispose()

    $stream = [System.IO.MemoryStream]::new()
    $bmp.Save($stream, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    return $stream.ToArray()
}

function Write-Ico([string]$filePath, [string]$kind) {
    $sizes = @(16, 20, 24, 32, 40, 48, 64, 128, 256)
    $images = @()
    foreach ($size in $sizes) {
        $images += [pscustomobject]@{
            Size = $size
            Data = (New-IconPng -size $size -kind $kind)
        }
    }

    $stream = [System.IO.File]::Create($filePath)
    $writer = [System.IO.BinaryWriter]::new($stream)

    $writer.Write([UInt16]0)              # reserved
    $writer.Write([UInt16]1)              # type: icon
    $writer.Write([UInt16]$images.Count)  # image count

    $offset = 6 + 16 * $images.Count
    foreach ($image in $images) {
        $dimension = if ($image.Size -ge 256) { 0 } else { $image.Size }
        $writer.Write([byte]$dimension)        # width
        $writer.Write([byte]$dimension)        # height
        $writer.Write([byte]0)                 # palette colours
        $writer.Write([byte]0)                 # reserved
        $writer.Write([UInt16]1)               # colour planes
        $writer.Write([UInt16]32)              # bits per pixel
        $writer.Write([UInt32]$image.Data.Length)
        $writer.Write([UInt32]$offset)
        $offset += $image.Data.Length
    }

    foreach ($image in $images) {
        $writer.Write([byte[]]$image.Data)
    }

    $writer.Flush()
    $writer.Close()
    $stream.Close()
}

Write-Host "Generating tray icons in $assets"
Write-Ico (Join-Path $assets 'icon_active.ico') 'active'
Write-Ico (Join-Path $assets 'icon_paused.ico') 'paused'
Write-Host 'Icons written.'
