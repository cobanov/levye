# Debug: list top-level windows (name, class, process) into levye\windows.log
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
$A = [System.Windows.Automation.AutomationElement]
$all = $A::RootElement.FindAll([System.Windows.Automation.TreeScope]::Children, [System.Windows.Automation.Condition]::TrueCondition)
$out = foreach ($w in $all) { $c = $w.Current; $p = (Get-Process -Id $c.ProcessId -ErrorAction SilentlyContinue).ProcessName; "{0} | {1} | {2}" -f $c.Name, $c.ClassName, $p }
$out | Out-File "$env:USERPROFILE\levye\windows.log"
