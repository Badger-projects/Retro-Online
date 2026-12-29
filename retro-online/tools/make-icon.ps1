# Generates the 256x256 NRO icon (original artwork, no Nintendo assets).
param([string]$Out = (Join-Path $PSScriptRoot '..\retro-online.jpg'))

Add-Type -AssemblyName System.Drawing

$size = 256
$bmp = New-Object System.Drawing.Bitmap $size, $size
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
$g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
$g.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAliasGridFit

function New-RoundedPath([single]$x, [single]$y, [single]$w, [single]$h, [single]$r) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = $r * 2
    $p.AddArc($x, $y, $d, $d, 180, 90)
    $p.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $p.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
    $p.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $p.CloseFigure()
    return $p
}

# Background
$rect = New-Object System.Drawing.Rectangle 0, 0, $size, $size
$bg = New-Object System.Drawing.Drawing2D.LinearGradientBrush $rect, ([System.Drawing.Color]::FromArgb(18, 22, 42)), ([System.Drawing.Color]::FromArgb(74, 42, 122)), 55.0
$g.FillRectangle($bg, $rect)

# Decorative glow circles
$glow1 = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(36, 230, 57, 70))
$g.FillEllipse($glow1, -70, -60, 240, 240)
$glow2 = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(30, 246, 196, 83))
$g.FillEllipse($glow2, 130, 150, 190, 190)

# Console body
$bodyPath = New-RoundedPath 62 26 132 204 26
$bodyBrush = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(228, 232, 242))
$g.FillPath($bodyBrush, $bodyPath)
$bodyPath2 = New-RoundedPath 70 34 116 188 20
$bodyBrush2 = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(250, 251, 255))
$g.FillPath($bodyBrush2, $bodyPath2)

# Red accent stripe at the bottom like a special edition shell
$stripePath = New-RoundedPath 70 196 116 26 12
$stripeBrush = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(230, 57, 70))
$g.FillPath($stripeBrush, $stripePath)

# Screen bezel
$bezel = New-RoundedPath 84 50 88 92 12
$g.FillPath((New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(38, 42, 62))), $bezel)
# Screen
$screen = New-RoundedPath 94 60 68 64 6
$screenBrush = New-Object System.Drawing.Drawing2D.LinearGradientBrush (New-Object System.Drawing.Rectangle 94, 60, 68, 64), ([System.Drawing.Color]::FromArgb(170, 214, 48)), ([System.Drawing.Color]::FromArgb(96, 150, 20)), 90.0
$g.FillPath($screenBrush, $screen)
# Screen shine
$shine = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(90, 255, 255, 255))
$g.FillPolygon($shine, @(
    (New-Object System.Drawing.Point 100, 62),
    (New-Object System.Drawing.Point 126, 62),
    (New-Object System.Drawing.Point 100, 92)
))
# Screen red pixel heart-ish accent (abstract "play" triangle)
$triBrush = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(230, 57, 70))
$g.FillPolygon($triBrush, @(
    (New-Object System.Drawing.Point 118, 78),
    (New-Object System.Drawing.Point 118, 106),
    (New-Object System.Drawing.Point 142, 92)
))

# D-pad
$dark = New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(48, 52, 74))
$g.FillPath($dark, (New-RoundedPath 84 160 52 18 6))
$g.FillPath($dark, (New-RoundedPath 101 143 18 52 6))

# A/B buttons
$g.FillEllipse((New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(214, 66, 82))), 150, 164, 22, 22)
$g.FillEllipse((New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(214, 66, 82))), 172, 144, 22, 22)

# Soft vignette frame
$pen = New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb(255, 230, 57, 70)), 6
$g.DrawPath($pen, (New-RoundedPath 8 8 240 240 44))

$g.Dispose()

$codec = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq 'image/jpeg' }
$enc = New-Object System.Drawing.Imaging.EncoderParameters 1
$enc.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter ([System.Drawing.Imaging.Encoder]::Quality, 95L)
$outPath = [System.IO.Path]::GetFullPath($Out)
$bmp.Save($outPath, $codec, $enc)
$bmp.Dispose()
Write-Output "icon written: $outPath"
