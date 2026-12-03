# Builds .artifacts/assets/app.ico (16-256 px) from the master artwork img/icon.png (exported from img/icon.svg).
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$repo = Split-Path -Parent $PSScriptRoot

function Resize-Image([Drawing.Image]$image, [int]$size) {
    $bitmap = [Drawing.Bitmap]::new($size, $size, [Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $graphics = [Drawing.Graphics]::FromImage($bitmap)
    $attributes = [Drawing.Imaging.ImageAttributes]::new()
    try {
        $graphics.CompositingMode = [Drawing.Drawing2D.CompositingMode]::SourceCopy
        $graphics.CompositingQuality = [Drawing.Drawing2D.CompositingQuality]::HighQuality
        $graphics.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
        $graphics.PixelOffsetMode = [Drawing.Drawing2D.PixelOffsetMode]::HighQuality
        $attributes.SetWrapMode([Drawing.Drawing2D.WrapMode]::TileFlipXY)
        $graphics.DrawImage($image, [Drawing.Rectangle]::new(0, 0, $size, $size), 0, 0, $image.Width, $image.Height, [Drawing.GraphicsUnit]::Pixel, $attributes)
    } finally { $attributes.Dispose(); $graphics.Dispose() }
    return $bitmap
}

$source = [Drawing.Image]::FromFile((Join-Path $repo 'img/icon.png'))
$frames = @()
try {
    foreach ($size in @(256,128,64,48,32,24,16)) {
        # Halve step by step for clean small sizes, then do the final resize.
        $current = $source; $owned = $false
        while ($current.Width -ge $size * 2) {
            $next = Resize-Image $current ([int]($current.Width / 2))
            if ($owned) { $current.Dispose() }
            $current = $next; $owned = $true
        }
        $bitmap = Resize-Image $current $size
        if ($owned) { $current.Dispose() }
        $memory = [IO.MemoryStream]::new()
        try {
            $bitmap.Save($memory, [Drawing.Imaging.ImageFormat]::Png)
            $frames += @{ Size=$size; Data=$memory.ToArray() }
        } finally { $memory.Dispose(); $bitmap.Dispose() }
    }
} finally { $source.Dispose() }

$assets = Join-Path $repo '.artifacts\assets'
New-Item -ItemType Directory -Force $assets | Out-Null
$writer = [IO.BinaryWriter]::new([IO.File]::Create((Join-Path $assets 'app.ico')))
try {
    $writer.Write([uint16]0); $writer.Write([uint16]1); $writer.Write([uint16]$frames.Count)
    $offset = 6 + 16 * $frames.Count
    foreach ($frame in $frames) {
        $dimension = $frame.Size % 256
        $writer.Write([byte]$dimension); $writer.Write([byte]$dimension); $writer.Write([byte]0); $writer.Write([byte]0)
        $writer.Write([uint16]1); $writer.Write([uint16]32)
        $writer.Write([uint32]$frame.Data.Length); $writer.Write([uint32]$offset)
        $offset += $frame.Data.Length
    }
    foreach ($frame in $frames) { $writer.Write([byte[]]$frame.Data) }
} finally { $writer.Dispose() }
