Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
public class WF {
  [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h, int id);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  public struct RECT { public int L, T, R, B; }
}
'@
$dir = $PSScriptRoot
$p = Start-Process (Join-Path $dir 'StrayCatFeeding.exe') -WorkingDirectory (Split-Path $dir -Parent) -PassThru
Start-Sleep -Seconds 3
$h = $p.MainWindowHandle
function Shot($name) {
  Start-Sleep -Milliseconds 800
  $r = New-Object WF+RECT
  [void][WF]::GetWindowRect($h, [ref]$r)
  $bmp = New-Object System.Drawing.Bitmap ($r.R - $r.L), ($r.B - $r.T)
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $hdc = $g.GetHdc()
  [void][WF]::PrintWindow($h, $hdc, 2)
  $g.ReleaseHdc($hdc)
  $bmp.Save((Join-Path $dir $name), [System.Drawing.Imaging.ImageFormat]::Png)
  $g.Dispose(); $bmp.Dispose()
  "shot $name"
}
[void][WF]::SendMessage([WF]::GetDlgItem($h, 1002), 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero)
Shot 't_points.png'
[void][WF]::PostMessage($h, 0x0201, [IntPtr]1, [IntPtr]((395 -shl 16) -bor 480))
Shot 't_points_sel.png'
if (-not $p.HasExited) { [void]$p.CloseMainWindow(); Start-Sleep -Milliseconds 400 }
if (-not $p.HasExited) { $p.Kill() }