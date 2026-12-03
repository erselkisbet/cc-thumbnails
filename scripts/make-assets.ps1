$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$output = Join-Path $repo '.artifacts\assets'
$fixtures = Join-Path $repo '.artifacts\fixtures'
New-Item -ItemType Directory -Force $output,$fixtures | Out-Null
Add-Type -AssemblyName System.Drawing
# Original letter badges, colored to suggest each application family.
foreach ($entry in @(@('photoshop','Ps','#102D48','#87CDFF'),@('illustrator','Ai','#402509','#FFC16B'),@('indesign','Id','#47152B','#FF9EC8'),@('premiere','Pr','#242044','#BFB1FF'),@('aftereffects','Ae','#242044','#BFB1FF'))) {
    $bitmap = [Drawing.Bitmap]::new(64,64)
    $graphics = [Drawing.Graphics]::FromImage($bitmap)
    $graphics.Clear([Drawing.ColorTranslator]::FromHtml($entry[2]))
    $font = [Drawing.Font]::new('Segoe UI',27,[Drawing.FontStyle]::Bold,[Drawing.GraphicsUnit]::Pixel)
    $brush = [Drawing.SolidBrush]::new([Drawing.ColorTranslator]::FromHtml($entry[3]))
    $format = [Drawing.StringFormat]::new()
    $format.Alignment = [Drawing.StringAlignment]::Center
    $format.LineAlignment = [Drawing.StringAlignment]::Center
    $graphics.TextRenderingHint = [Drawing.Text.TextRenderingHint]::AntiAliasGridFit
    $graphics.DrawString($entry[1],$font,$brush,[Drawing.RectangleF]::new(0,0,64,64),$format)
    $memory = [IO.MemoryStream]::new()
    $bitmap.Save($memory,[Drawing.Imaging.ImageFormat]::Png)
    $data = $memory.ToArray()
    $writer = [IO.BinaryWriter]::new([IO.File]::Create((Join-Path $output ($entry[0]+'.ico'))))
    $writer.Write([uint16]0); $writer.Write([uint16]1); $writer.Write([uint16]1)
    $writer.Write([byte]64); $writer.Write([byte]64); $writer.Write([byte]0); $writer.Write([byte]0)
    $writer.Write([uint16]1); $writer.Write([uint16]32); $writer.Write([uint32]$data.Length); $writer.Write([uint32]22); $writer.Write($data)
    $writer.Dispose(); $memory.Dispose(); $format.Dispose(); $brush.Dispose(); $font.Dispose(); $graphics.Dispose(); $bitmap.Dispose()
}
# An original gradient JPEG fixture, used inside generated PSD and PSB resources.
$bitmap = [Drawing.Bitmap]::new(320,180)
$graphics = [Drawing.Graphics]::FromImage($bitmap)
$gradient = [Drawing.Drawing2D.LinearGradientBrush]::new([Drawing.Point]::new(0,0),[Drawing.Point]::new(320,180),[Drawing.Color]::RoyalBlue,[Drawing.Color]::Coral)
$graphics.FillRectangle($gradient,0,0,320,180)
$bitmap.Save((Join-Path $fixtures 'preview.jpg'),[Drawing.Imaging.ImageFormat]::Jpeg)
$gradient.Dispose(); $graphics.Dispose(); $bitmap.Dispose()

