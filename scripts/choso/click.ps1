# Press a button by its name in a window by its title (UI Automation). Usage: click.ps1 -Window "Windows Security" -Button "Allow"
param([string]$Window, [string]$Button)
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
$A = [System.Windows.Automation.AutomationElement]
$scope = [System.Windows.Automation.TreeScope]
$log = "$env:USERPROFILE\levye\click.log"
$win = $A::RootElement.FindFirst($scope::Children, (New-Object System.Windows.Automation.PropertyCondition($A::NameProperty, $Window)))
if (-not $win) { "window not found: $Window" | Out-File $log; exit 1 }
$btn = $win.FindFirst($scope::Descendants, (New-Object System.Windows.Automation.PropertyCondition($A::NameProperty, $Button)))
if (-not $btn) { "button not found: $Button" | Out-File $log; exit 1 }
$btn.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
"clicked $Button in $Window" | Out-File $log
