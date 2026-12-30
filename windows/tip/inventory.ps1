if ($env:USERNAME -ne 'WDAGUtilityAccount') { throw 'Guest only' }
function Measure-Editor($name,$exe,$processName,$arguments) {
    if (!(Test-Path $exe)) { Write-Output "SKIP $name"; return }
    # Visible only within the disposable guest so focus state can be observed.
    if ($arguments) { Start-Process $exe -ArgumentList $arguments }
    else { Start-Process $exe }
    for ($i=0;$i -lt 40;$i++) {
        Start-Sleep -Milliseconds 500
        $target = Get-Process -Name $processName -ErrorAction SilentlyContinue |
            Where-Object MainWindowHandle -ne 0 | Select-Object -First 1
        if ($target) { break }
    }
    if (!$target) { Write-Output "UNAVAILABLE $name"; return }
    Start-Sleep -Seconds 4
    $target.Refresh()
    & C:\qt\bin\inventory.exe $name $target.Id $target.MainWindowHandle.ToInt64()
}
Measure-Editor notepad "$env:windir\system32\notepad.exe" notepad ''
foreach ($browser in 'chrome','edge') {
    $exe = if ($browser -eq 'chrome') {'chrome'} else {'msedge'}
    Measure-Editor $browser "C:\qt\$browser\$exe.exe" $exe "--no-first-run --no-default-browser-check --force-renderer-accessibility --user-data-dir=C:\qt\$browser-profile --app=file:///C:/qt/bin/blank.html"
}
$env:Path = "C:\qt\bin\runtime;$env:Path"
& C:\qt\bin\inventory.exe --guest-accessibility
Measure-Editor writer 'C:\qt\office\program\soffice.exe' 'soffice.bin' '--writer --norestore --nologo -env:UserInstallation=file:///C:/qt/lo-profile'
