# draws the program's icon and packs it, at several sizes, into spaghetti.ico
Add-Type -AssemblyName System.Drawing
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
function New-Picture($n) {
    $b = New-Object Drawing.Bitmap $n, $n
    $g = [Drawing.Graphics]::FromImage($b)
    $g.SmoothingMode = 'AntiAlias'
    $g.ScaleTransform($n / 256.0, $n / 256.0)
    # a dark rounded tile
    $tile = New-Object Drawing.Drawing2D.GraphicsPath
    $tile.AddArc(4, 4, 96, 96, 180, 90); $tile.AddArc(156, 4, 96, 96, 270, 90)
    $tile.AddArc(156, 156, 96, 96, 0, 90); $tile.AddArc(4, 156, 96, 96, 90, 90); $tile.CloseFigure()
    $g.FillPath((New-Object Drawing.SolidBrush ([Drawing.Color]::FromArgb(255, 30, 32, 40))), $tile)
    $wide = if ($n -le 32) { 24 } else { 17 }
    # three strands crossing from plug to plug
    $strands = @(
        @{c = @(255, 201, 72);  p = @(48,72,  150,20,  70,230,  208,184)},
        @{c = @(255, 222, 130); p = @(48,128, 190,250, 80,0,    208,128)},
        @{c = @(236, 170, 48);  p = @(48,184, 170,230, 90,20,   208,72)}
    )
    foreach ($s in $strands) {
        $p = $s.p
        $pen = New-Object Drawing.Pen ([Drawing.Color]::FromArgb(255, $s.c[0], $s.c[1], $s.c[2])), $wide
        $pen.StartCap = 'Round'; $pen.EndCap = 'Round'
        $g.DrawBezier($pen, $p[0], $p[1], $p[2], $p[3], $p[4], $p[5], $p[6], $p[7])
    }
    if ($n -gt 32) {
        $dot = New-Object Drawing.SolidBrush ([Drawing.Color]::FromArgb(255, 224, 76, 52))
        foreach ($y in 72, 128, 184) { foreach ($x in 48, 208) { $g.FillEllipse($dot, $x - 15, $y - 15, 30, 30) } }
    }
    $g.Dispose()
    $b
}
$sizes = 16, 24, 32, 48, 64, 128, 256
$pngs = foreach ($n in $sizes) {
    $m = New-Object IO.MemoryStream
    $b = New-Picture $n
    $b.Save($m, [Drawing.Imaging.ImageFormat]::Png)
    if ($n -eq 256) { $b.Save((Join-Path $here 'spaghetti.png'), [Drawing.Imaging.ImageFormat]::Png) }
    , $m.ToArray()
}
$out = New-Object IO.MemoryStream
$w = New-Object IO.BinaryWriter $out
$w.Write([uint16]0); $w.Write([uint16]1); $w.Write([uint16]$sizes.Count)
$at = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
    $d = [byte]($sizes[$i] % 256)
    $w.Write($d); $w.Write($d); $w.Write([byte]0); $w.Write([byte]0)
    $w.Write([uint16]1); $w.Write([uint16]32); $w.Write([uint32]$pngs[$i].Length); $w.Write([uint32]$at)
    $at += $pngs[$i].Length
}
foreach ($p in $pngs) { $w.Write($p) }
[IO.File]::WriteAllBytes((Join-Path $here 'spaghetti.ico'), $out.ToArray())
