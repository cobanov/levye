# Screenshot to levye\shot.png (runs in the logged-in session via the levye-shot task).
# If the game window is open, bring it to the front and capture only that window;
# otherwise capture the whole desktop.
Add-Type -AssemblyName System.Windows.Forms,System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public class LevyeWin {
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int n);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
  public struct RECT { public int L, T, R, B; }
}
"@
[LevyeWin]::SetProcessDPIAware() | Out-Null

$game = Get-Process | Where-Object { $_.MainWindowTitle -like '*Direct3D*' } | Select-Object -First 1
if ($game) {
  $h = $game.MainWindowHandle
  [LevyeWin]::ShowWindow($h, 9) | Out-Null                              # SW_RESTORE
  [LevyeWin]::keybd_event(0x12, 0, 0, [UIntPtr]::Zero)                  # Alt down lifts the foreground lock
  [LevyeWin]::SetForegroundWindow($h) | Out-Null
  [LevyeWin]::keybd_event(0x12, 0, 2, [UIntPtr]::Zero)                  # Alt up
  Start-Sleep -Milliseconds 400
  $r = New-Object LevyeWin+RECT
  [LevyeWin]::GetWindowRect($h, [ref]$r) | Out-Null
  $x = $r.L; $y = $r.T; $w = $r.R - $r.L; $hgt = $r.B - $r.T
} else {
  $b = [System.Windows.Forms.SystemInformation]::VirtualScreen
  $x = $b.Left; $y = $b.Top; $w = $b.Width; $hgt = $b.Height
}

$bmp = New-Object System.Drawing.Bitmap $w, $hgt
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.CopyFromScreen($x, $y, 0, 0, $bmp.Size)
$bmp.Save("$env:USERPROFILE\levye\shot.png", [System.Drawing.Imaging.ImageFormat]::Png)
$g.Dispose(); $bmp.Dispose()
