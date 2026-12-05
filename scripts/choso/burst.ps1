# Do the steps in levye\input.txt (via input.ps1), then grab a burst of frames of
# the game window to levye\burst_00.png.. (runs via the levye-burst task).
# levye\burst.txt holds "<frames> <interval ms>", default "10 80".
. "$env:USERPROFILE\levye\input.ps1"

Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public class LevyeRect {
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  public struct RECT { public int L, T, R, B; }
}
"@
[LevyeRect]::SetProcessDPIAware() | Out-Null
$n = 10; $gap = 80
$cfg = "$env:USERPROFILE\levye\burst.txt"
if (Test-Path $cfg) { $p = (Get-Content $cfg -Raw).Trim().Split(' '); $n = [int]$p[0]; $gap = [int]$p[1] }
$r = New-Object LevyeRect+RECT
[LevyeRect]::GetWindowRect($h, [ref]$r) | Out-Null
$w = $r.R - $r.L; $hgt = $r.B - $r.T
Remove-Item "$env:USERPROFILE\levye\burst_*.png" -ErrorAction SilentlyContinue
$frames = @()
for ($i = 0; $i -lt $n; $i++) {
  $bmp = New-Object System.Drawing.Bitmap $w, $hgt
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $g.CopyFromScreen($r.L, $r.T, 0, 0, $bmp.Size)
  $g.Dispose()
  $frames += $bmp
  Start-Sleep -Milliseconds $gap
}
for ($i = 0; $i -lt $frames.Count; $i++) {
  $frames[$i].Save(("$env:USERPROFILE\levye\burst_{0:D2}.png" -f $i), [System.Drawing.Imaging.ImageFormat]::Png)
  $frames[$i].Dispose()
}
