$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
using System.Text;
public class Cap3 {
  [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr v);
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint flags);
  public struct RECT { public int Left, Top, Right, Bottom; }
  public struct POINT { public int X, Y; }
  public static IntPtr found = IntPtr.Zero;
  public static uint targetPid = 0;
  public static string title = "";
  public static bool Cb(IntPtr h, IntPtr l) {
    uint pid; GetWindowThreadProcessId(h, out pid);
    if (pid == targetPid && IsWindowVisible(h)) {
      var sb = new StringBuilder(512); GetWindowText(h, sb, 512);
      if (sb.ToString().Contains("Backrooms")) { found = h; title = sb.ToString(); return false; }
    }
    return true;
  }
  public static void Find() { EnumWindows(new EnumProc(Cb), IntPtr.Zero); }
}
"@
[Cap3]::SetProcessDpiAwarenessContext([IntPtr](-4)) | Out-Null

$bin = Join-Path $PSScriptRoot 'build\bin'
$out = Join-Path $PSScriptRoot 'shots_raw\09_window.png'

$p = Start-Process -FilePath "$bin\Backrooms.exe" -ArgumentList '--seed','20261128' -WorkingDirectory $bin -PassThru
Start-Sleep -Seconds 8
[Cap3]::targetPid = [uint32]$p.Id
[Cap3]::Find()
Write-Output ("title=" + [Cap3]::title)
$h = [Cap3]::found
if ($h -eq [IntPtr]::Zero) { Stop-Process -Id $p.Id -Force; throw 'window not found' }
[Cap3]::SetForegroundWindow($h) | Out-Null
Start-Sleep -Seconds 2

$wr = New-Object Cap3+RECT
[Cap3]::GetWindowRect($h, [ref]$wr) | Out-Null
$w = $wr.Right - $wr.Left
$ht = $wr.Bottom - $wr.Top
Write-Output "window rect size=$w x $ht at $($wr.Left),$($wr.Top)"

$bmp = $null
if ($w -gt 100 -and $ht -gt 100) {
    $bmp = New-Object System.Drawing.Bitmap $w, $ht
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $hdc = $g.GetHdc()
    [Cap3]::PrintWindow($h, $hdc, [uint32]2) | Out-Null
    $g.ReleaseHdc($hdc)
    $g.Dispose()
} else {
    # 回退：按客户区 + 标题栏高度拼一个区域
    $cr = New-Object Cap3+RECT
    [Cap3]::GetClientRect($h, [ref]$cr) | Out-Null
    $pt = New-Object Cap3+POINT
    $pt.X = 0; $pt.Y = 0
    [Cap3]::ClientToScreen($h, [ref]$pt) | Out-Null
    $w2 = $cr.Right - $cr.Left
    $h2 = $cr.Bottom - $cr.Top
    Write-Output "client size=$w2 x $h2 at $($pt.X),$($pt.Y)"
    $bmp = New-Object System.Drawing.Bitmap ($w2 + 16), ($h2 + 48)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen(($pt.X - 8), ($pt.Y - 40), 0, 0, $bmp.Size)
    $g.Dispose()
}
$bmp.Save($out, [System.Drawing.Imaging.ImageFormat]::Png)
$bmp.Dispose()
Stop-Process -Id $p.Id -Force
Write-Output 'done'
