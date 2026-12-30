# Runs INSIDE Windows Sandbox only. Installs, checks, toggles, reinstalls and removes the real installer.
param([string]$Out='C:\qt\out')
if ($env:USERNAME -ne 'WDAGUtilityAccount') { exit 2 }
Add-Type -AssemblyName UIAutomationClient,UIAutomationTypes,System.Windows.Forms,System.Drawing
$setup='C:\qtl\QuietTypeSetup.exe'
$dir="$env:LOCALAPPDATA\Programs\QuietType"; $exe="$dir\QuietType.exe"
$link=[Environment]::GetFolderPath('Programs')+'\QuietType.lnk'
$run='HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
$remove='HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\QuietType'
$app='HKCU:\Software\QuietType'
$script:failures=0
function Check($name,$ok) {
    if (!$ok) { $script:failures++ }
    "$(if ($ok) {'PASS'} else {'FAIL'})`tinstall`t$name" | Add-Content "$Out\results.txt" -Encoding ascii
}
function Value($key,$name) { (Get-ItemProperty $key -ErrorAction SilentlyContinue).$name }
function Shot($name) {
    $b=[Windows.Forms.SystemInformation]::VirtualScreen
    $i=New-Object Drawing.Bitmap $b.Width,$b.Height
    $g=[Drawing.Graphics]::FromImage($i); $g.CopyFromScreen($b.Location,[Drawing.Point]::Empty,$b.Size)
    $i.Save("$Out\$name.png"); $g.Dispose(); $i.Dispose()
}
function Dialog($title,$ownerId=0) {
    $c=New-Object Windows.Automation.PropertyCondition ([Windows.Automation.AutomationElement]::NameProperty),$title
    if ($ownerId) {
        $owner=New-Object Windows.Automation.PropertyCondition ([Windows.Automation.AutomationElement]::ProcessIdProperty),([int]$ownerId)
        $c=New-Object Windows.Automation.AndCondition $c,$owner
    }
    for ($i=0;$i -lt 40;$i++) {
        $w=[Windows.Automation.AutomationElement]::RootElement.FindFirst('Children',$c)
        if ($w) { return $w }
        Start-Sleep -Milliseconds 250
    }
}
function Press($w,$name) {
    $c=New-Object Windows.Automation.PropertyCondition ([Windows.Automation.AutomationElement]::NameProperty),$name
    $b=$w.FindFirst('Descendants',$c)
    if (!$b) { return $false }
    $b.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke()
    $true
}
Add-Type -Namespace QT -Name Keys -MemberDefinition @'
[DllImport("user32.dll")] public static extern bool RegisterHotKey(IntPtr h,int id,uint mods,uint vk);
[DllImport("user32.dll")] public static extern bool UnregisterHotKey(IntPtr h,int id);
[DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern IntPtr FindWindowW(string c,string t);
[DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h,uint m,IntPtr w,IntPtr l);
[DllImport("user32.dll")] public static extern void keybd_event(byte vk,byte scan,uint flags,UIntPtr extra);
'@
function Keys([byte[]]$k) {
    foreach ($v in $k) { [QT.Keys]::keybd_event($v,0,0,[UIntPtr]::Zero); Start-Sleep -Milliseconds 40 }
    foreach ($v in $k[($k.Count-1)..0]) { [QT.Keys]::keybd_event($v,0,2,[UIntPtr]::Zero); Start-Sleep -Milliseconds 40 }
}
function Tray($title) { [QT.Keys]::FindWindowW('QuietTypeLive',$title) }
function Off { (Tray 'QuietType (off)') -ne [IntPtr]::Zero }
function On { (Tray 'QuietType') -ne [IntPtr]::Zero }
function Running { @(Get-Process QuietType -ErrorAction SilentlyContinue).Count }
function Gone { for ($i=0;$i -lt 40 -and ((Test-Path $dir) -or (Running));$i++) { Start-Sleep -Milliseconds 250 }; !(Test-Path $dir) -and !(Running) }

# Cancel must leave nothing behind.
$p=Start-Process $setup -PassThru
$w=Dialog 'QuietType Setup' $p.Id
Start-Sleep 1; Shot 'setup'
Check 'cancelButton' ($w -and (Press $w 'Cancel'))
$null=$p.WaitForExit(5000)
Check 'cancelLeavesNothing' (!(Test-Path $dir) -and !(Test-Path $app) -and !(Value $run 'QuietType'))

$p=Start-Process $setup -PassThru
$w=Dialog 'QuietType Setup' $p.Id
Check 'installButton' ($w -and (Press $w 'Install and turn on'))
$null=$p.WaitForExit(15000)
Start-Sleep 3; Shot 'installed'
Check 'files' ((Test-Path $exe) -and (Get-Item "$dir\Notices.txt").Length -gt 500)
Check 'shortcut' (Test-Path $link)
# WM_COMMAND values pinned by static_assert in live_state.h.
Check 'startupDefault' ((Value $run 'QuietType') -eq "`"$exe`"")
$null=[QT.Keys]::PostMessageW((Tray 'QuietType'),0x111,[IntPtr]8,[IntPtr]::Zero); Start-Sleep 1
Check 'startupOff' (!(Value $run 'QuietType'))
$null=[QT.Keys]::PostMessageW((Tray 'QuietType'),0x111,[IntPtr]8,[IntPtr]::Zero); Start-Sleep 1
Check 'startsWithWindows' ((Value $run 'QuietType') -eq "`"$exe`"")
Check 'listedInApps' ((Value $remove 'DisplayName') -eq 'QuietType')
Check 'consentSaved' ((Value $app 'KeyboardConsent') -eq 1)
Check 'running' ((Running) -eq 1)

Check 'startsOn' (On)
Keys 0x11,0x10,0x20; Start-Sleep 2; Shot 'off'; Check 'shortcutTurnsOff' (Off)
Keys 0x11,0x10,0x20; Start-Sleep 2; Shot 'on'; Check 'shortcutTurnsOn' (On)
# Change the shortcut to Ctrl+Alt+K. A shortcut somebody owns cannot be claimed again.
function Taken($mods,$key) {
    $free=[QT.Keys]::RegisterHotKey([IntPtr]::Zero,99,$mods,[uint32][char]$key)
    if ($free) { $null=[QT.Keys]::UnregisterHotKey([IntPtr]::Zero,99) }
    !$free
}
Check 'defaultShortcut' ((Taken 6 ' ') -and !(Taken 3 'K'))
$tray=Tray 'QuietType'
$null=[QT.Keys]::PostMessageW($tray,0x111,[IntPtr]9,[IntPtr]::Zero)
$w=Dialog 'QuietType shortcut'; Start-Sleep 1
Keys 0x11,0x12,0x4B; Start-Sleep 1; Shot 'shortcut'
Check 'saveShortcut' ($w -and (Press $w 'Save'))
Start-Sleep 1
Check 'newShortcut' ((Taken 3 'K') -and !(Taken 6 ' ') -and (Value $app 'Shortcut') -eq 0x64B)
Keys 0x11,0x12,0x4B; Start-Sleep 2; Shot 'offNew'; Check 'newShortcutTurnsOff' (Off)
Keys 0x11,0x12,0x4B; Start-Sleep 1; Check 'newShortcutTurnsOn' (On)
Start-Process $link; Start-Sleep 2; Shot 'second'
Check 'onlyOneCopy' ((Running) -eq 1)

# Updating over a running copy.
$p=Start-Process $setup -PassThru
$w=Dialog 'QuietType Setup' $p.Id
Start-Sleep 1; Shot 'update'
Check 'updateButton' ($w -and (Press $w 'Install and turn on'))
$null=$p.WaitForExit(15000); Start-Sleep 3
Shot 'updated'
"update exit=$($p.ExitCode) running=$(Running)" | Add-Content "$Out/setup.txt"
Check 'updateWhileRunning' ($p.ExitCode -eq 0 -and (Running) -eq 1)
Check 'startupKept' ((Value $run 'QuietType') -eq "`"$exe`"")
Check 'shortcutKept' ((Taken 3 'K') -and !(Taken 6 ' '))

# Updating by hand: exit, replace the one file, start it from the Start menu.
$null=[QT.Keys]::PostMessageW((Tray 'QuietType'),0x111,[IntPtr]6,[IntPtr]::Zero); Start-Sleep 2
Check 'exits' ((Running) -eq 0)
Copy-Item $setup $exe -Force
Start-Process $link; Start-Sleep 3
Check 'replacedFile' ((Running) -eq 1 -and (On) -and (Taken 3 'K') -and (Value $run 'QuietType') -eq "`"$exe`"")

$p=Start-Process $exe '--uninstall' -PassThru
$w=Dialog 'QuietType' $p.Id
Check 'cancelUninstall' ($w -and (Press $w 'Cancel') -and $p.WaitForExit(5000) -and (Test-Path $exe) -and (Running))

# Failure must be visible and allow a retry. Only synthetic data in the guest.
$packDir=Join-Path $env:LOCALAPPDATA 'QuietType\packs'
New-Item -ItemType Directory -Force $packDir | Out-Null
$locked=[IO.File]::Open((Join-Path $packDir 'locked.qtpack'),'Create','Write','None')
try {
    $p=Start-Process $exe '--uninstall' -PassThru
    $w=Dialog 'QuietType' $p.Id
    Check 'lockedRemoveRequest' ($w -and (Press $w 'Remove everything'))
    Start-Sleep 2
    $w=Dialog 'QuietType' $p.Id
    if ($w) { $null=Press $w 'OK' }
    Check 'lockedRemoveFailed' ($p.WaitForExit(5000) -and $p.ExitCode -ne 0 -and (Test-Path $exe) -and (Test-Path $remove))
} finally { $locked.Dispose() }

$p=Start-Process $exe '--uninstall' -PassThru
$w=Dialog 'QuietType' $p.Id
Start-Sleep 1; Shot 'remove'
Check 'removeButton' ($w -and (Press $w 'Remove everything'))
Start-Sleep 2
$w=Dialog 'QuietType' $p.Id
if ($w) { $null=Press $w 'OK' }
Check 'removed' ((Gone) -and !(Test-Path $link) -and !(Test-Path $app) -and !(Test-Path $remove) -and !(Value $run 'QuietType'))
Check 'learnedErased' (!(Test-Path "$env:LOCALAPPDATA\QuietType-learned-v1.dat"))

# Quiet install must not turn anything on: nobody has agreed yet.
$p=Start-Process $setup '--silent' -PassThru -Wait
Check 'silentInstall' ($p.ExitCode -eq 0 -and (Test-Path $exe) -and !(Running) -and !(Value $run 'QuietType') -and !(Value $app 'KeyboardConsent'))
$sample=Join-Path $packDir 'sample.qtpack'
New-Item -ItemType Directory -Force $packDir | Out-Null
Set-Content $sample 'sample'
$p=Start-Process $exe '--uninstall' -PassThru
$w=Dialog 'QuietType' $p.Id
Check 'keepButton' ($w -and (Press $w 'Keep my data'))
Start-Sleep 2
$w=Dialog 'QuietType' $p.Id
if ($w) { $null=Press $w 'OK' }
Check 'keptData' ((Gone) -and (Test-Path $sample) -and !(Test-Path $app))
$p=Start-Process $setup '--silent' -PassThru -Wait
Check 'reinstalled' ($p.ExitCode -eq 0 -and (Test-Path $exe))
$p=Start-Process $exe '--uninstall --silent' -PassThru -Wait
Check 'silentRemove' ($p.ExitCode -eq 0 -and (Gone))
"SUMMARY`tinstall`tfailures=$script:failures" | Add-Content "$Out\results.txt" -Encoding ascii
