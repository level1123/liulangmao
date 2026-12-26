Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class W {
  [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr a, int x, int y, int w, int t, uint f);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool RedrawWindow(IntPtr h, IntPtr r, IntPtr g, uint f);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint f);
}
"@
function Shot($h, $path) {
  [W]::RedrawWindow($h, [IntPtr]::Zero, [IntPtr]::Zero, 0x0585) | Out-Null
  Start-Sleep -Milliseconds 350
  $bmp = New-Object System.Drawing.Bitmap 1700, 1000
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $hdc = $g.GetHdc()
  [W]::PrintWindow($h, $hdc, 2) | Out-Null
  $g.ReleaseHdc($hdc)
  $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
  $g.Dispose(); $bmp.Dispose()
  Write-Host "shot $path"
}

$p = Start-Process -FilePath "bin\StrayCatFeeding.exe" -PassThru
Start-Sleep -Milliseconds 1800
$h = $p.MainWindowHandle
[W]::SetWindowPos($h, [IntPtr]::Zero, 20, 20, 1700, 1000, 0x0014) | Out-Null
Start-Sleep -Milliseconds 800
$ids = @{ 1001 = "p0_dash"; 1002 = "p1_points"; 1003 = "p2_cats"; 1004 = "p3_records"; 1005 = "p4_alerts"; 1006 = "p5_about" }
foreach ($k in 1001, 1002, 1003, 1004, 1005, 1006) {
  [W]::PostMessage($h, 0x0111, [IntPtr]$k, [IntPtr]::Zero) | Out-Null
  Start-Sleep -Milliseconds 450
  Shot $h ("obj_tmp\" + $ids[$k] + ".png")
}
Stop-Process -Id $p.Id -Force