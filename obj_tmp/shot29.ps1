Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class W {
  [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr a, int x, int y, int cx, int cy, uint f);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, int f);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowW(string c, string t);
}
"@
$p = Start-Process -FilePath "obj_tmp\StrayCatFeeding.exe" -PassThru
Start-Sleep -Milliseconds 1500
$h = $p.MainWindowHandle
[W]::SetWindowPos($h, [IntPtr]::Zero, 40, 20, 1200, 800, 0x0040) | Out-Null
Start-Sleep -Milliseconds 700
$pages = @{ 1001="v1_dash"; 1002="v2_points"; 1003="v3_cats"; 1004="v4_records"; 1005="v5_alerts"; 1006="v6_about" }
foreach ($k in 1001,1002,1003,1004,1005,1006) {
  [W]::PostMessage($h, 0x0111, [IntPtr]$k, [IntPtr]::Zero) | Out-Null
  Start-Sleep -Milliseconds 700
  $bmp = New-Object System.Drawing.Bitmap 1200, 800
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $dc = $g.GetHdc()
  [W]::PrintWindow($h, $dc, 2) | Out-Null
  $g.ReleaseHdc($dc)
  $g.Dispose()
  $bmp.Save("obj_tmp\$($pages[$k]).png", [System.Drawing.Imaging.ImageFormat]::Png)
  $bmp.Dispose()
}
Stop-Process -Id $p.Id -Force
Write-Host "done"