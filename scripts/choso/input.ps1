# Send real mouse/keyboard input to the game window (runs in the logged-in session via the levye-input task).
# Reads levye\input.txt, one step per line:
#   rclick | lclick | mclick | key <VK hex, e.g. 0x52> | hold <VK hex> <ms> | sleep <ms>
Add-Type @"
using System; using System.Runtime.InteropServices;
public class LevyeInput {
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int n);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
  [DllImport("user32.dll")] public static extern void mouse_event(uint flags, int dx, int dy, uint data, UIntPtr extra);
  [DllImport("user32.dll")] public static extern uint MapVirtualKey(uint code, uint type);
}
"@

$game = Get-Process | Where-Object { $_.MainWindowTitle -like '*Direct3D*' } | Select-Object -First 1
if (-not $game) { exit 1 }
$h = $game.MainWindowHandle
[LevyeInput]::ShowWindow($h, 9) | Out-Null
[LevyeInput]::keybd_event(0x12, 0, 0, [UIntPtr]::Zero)
[LevyeInput]::SetForegroundWindow($h) | Out-Null
[LevyeInput]::keybd_event(0x12, 0, 2, [UIntPtr]::Zero)
Start-Sleep -Milliseconds 300

foreach ($line in Get-Content "$env:USERPROFILE\levye\input.txt") {
  $p = $line.Trim().Split(' ')
  switch ($p[0]) {
    'rclick' { [LevyeInput]::mouse_event(0x08, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 60; [LevyeInput]::mouse_event(0x10, 0, 0, 0, [UIntPtr]::Zero) }
    'lclick' { [LevyeInput]::mouse_event(0x02, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 60; [LevyeInput]::mouse_event(0x04, 0, 0, 0, [UIntPtr]::Zero) }
    'mclick' { [LevyeInput]::mouse_event(0x20, 0, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 60; [LevyeInput]::mouse_event(0x40, 0, 0, 0, [UIntPtr]::Zero) }
    'hold' {
      # hold <VK hex> <ms>: keep a key down, e.g. hold 0x57 800 walks forward
      $vk = [byte][Convert]::ToInt32($p[1], 16)
      $sc = [byte][LevyeInput]::MapVirtualKey($vk, 0)
      [LevyeInput]::keybd_event($vk, $sc, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds ([int]$p[2])
      [LevyeInput]::keybd_event($vk, $sc, 2, [UIntPtr]::Zero)
    }
    'key' {
      $vk = [byte][Convert]::ToInt32($p[1], 16)
      $sc = [byte][LevyeInput]::MapVirtualKey($vk, 0)
      [LevyeInput]::keybd_event($vk, $sc, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 60
      [LevyeInput]::keybd_event($vk, $sc, 2, [UIntPtr]::Zero)
    }
    'sleep' { Start-Sleep -Milliseconds ([int]$p[1]) }
  }
}
