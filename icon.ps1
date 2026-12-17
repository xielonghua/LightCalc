using namespace System.Drawing
using namespace System.Drawing.Drawing2D
Add-Type -AssemblyName System.Drawing
function New-Tile([int]$x,[int]$w,[int]$d){
    $p=[GraphicsPath]::new()
    $z=$x+$w-$d
    $p.AddArc($x,$x,$d,$d,180,90)
    $p.AddArc($z,$x,$d,$d,270,90)
    $p.AddArc($z,$z,$d,$d,0,90)
    $p.AddArc($x,$z,$d,$d,90,90)
    $p.CloseFigure()
    $p
}
$sizes=16,20,24,32,40,48,64,96,128,256
$out=[IO.BinaryWriter]::new([IO.File]::Create("$PSScriptRoot/LightCalc.ico"))
try {
    $out.Write([int16]0)
    $out.Write([int16]1)
    $out.Write([int16]$sizes.Length)
    $offset=6+16*$sizes.Length
    foreach($size in $sizes){
        $b=[Bitmap]::new($size,$size)
        $g=[Graphics]::FromImage($b)
        $g.SmoothingMode='AntiAlias'
        $g.PixelOffsetMode='Half'
        $g.ScaleTransform($size/128,$size/128)
        $bg=New-Tile 4 120 54
        $pad=New-Tile 65 54 34
        $blue=[LinearGradientBrush]::new([Point]::new(8,0),[Point]::new(104,128),[Color]::FromArgb(30,77,99),[Color]::FromArgb(12,32,52))
        $mint=[LinearGradientBrush]::new([Point]::new(65,65),[Point]::new(118,120),[Color]::FromArgb(84,247,201),[Color]::FromArgb(24,199,170))
        $g.FillPath($blue,$bg)
        $g.FillPath($mint,$pad)
        $white=[Pen]::new([Color]::White,9+2*[int]($size -le 24))
        $dark=[Pen]::new([Color]::FromArgb(11,49,64),7+[int]($size -le 24))
        foreach($pen in $white,$dark){$pen.StartCap='Round'; $pen.EndCap='Round'}
        $g.DrawLine($white,23,38,53,38)
        $g.DrawLine($white,38,23,38,53)
        $g.DrawLine($white,77,38,107,38)
        $g.DrawLine($white,27,81,49,103)
        $g.DrawLine($white,27,103,49,81)
        $g.DrawLine($dark,80,84,104,84)
        $g.DrawLine($dark,80,100,104,100)
        $stream=[IO.MemoryStream]::new()
        $b.Save($stream,[Imaging.ImageFormat]::Png)
        $png=$stream.ToArray()
        if($size -eq 128){[IO.File]::WriteAllBytes("$PSScriptRoot/icon.png",$png)}
        $out.Write([byte]($size%256))
        $out.Write([byte]($size%256))
        $out.Write([int16]0)
        $out.Write([int16]1)
        $out.Write([int16]32)
        $out.Write([int]$png.Length)
        $out.Write([int]$offset)
        $entry=$out.BaseStream.Position
        $out.BaseStream.Position=$offset
        $out.Write($png)
        $offset+=$png.Length
        $out.BaseStream.Position=$entry
        foreach($obj in $stream,$white,$dark,$blue,$mint,$bg,$pad,$g,$b){$obj.Dispose()}
    }
} finally {$out.Dispose()}
