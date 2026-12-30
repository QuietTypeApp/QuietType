# Test result parsing with isolated synthetic rows. No browser or VM required.
$ErrorActionPreference = 'Stop'
$dir = Join-Path $PSScriptRoot ("../../build/check-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $dir | Out-Null
New-Item -ItemType File -Path "$dir/DONE" | Out-Null
function Assert-ManagedCheck([string]$Expected) {
    $result = 'pass'
    try { & "$PSScriptRoot/check-managed.ps1" -OutputFolder $dir | Out-Null }
    catch { $result = $_.Exception.Message }
    if ($result -notlike $Expected) { throw "Expected $Expected, got $result" }
}
$provider = 0,1,0 | ForEach-Object { "en-US factory=00000000 rules=1 exact=$_" }
$provider | Set-Content "$dir/setup.txt"
$rows = foreach ($mode in 'acl-off','acl-on') {
    foreach ($target in 'edge ta','edge in','edge ce','chrome ta','chrome in','chrome ce','notepad edit') {
        $field = $target.Replace(' ',"`t")
        "INFO`t$mode`t$field`tfocus`tforeground=1`tfocusClass=Test"
        "PASS`t$mode`t$field`tcustom`treadable"
    }
}
$rows | Set-Content "$dir/results.txt"
Assert-ManagedCheck 'pass'
$rows -replace 'PASS\tacl-on',"FAIL`tacl-on" | Set-Content "$dir/results.txt"
Assert-ManagedCheck 'Managed editing*'
$rows -replace 'foreground=1','foreground=0' | Set-Content "$dir/results.txt"
Assert-ManagedCheck 'Incomplete or unfocused*'
$rows[0..24] | Set-Content "$dir/results.txt"
Assert-ManagedCheck 'Incomplete or unfocused*'
$provider -replace 'exact=1','exact=0' | Set-Content "$dir/setup.txt"
Assert-ManagedCheck 'Provider did not confirm*'
Write-Output 'Managed checker: five checks passed'
