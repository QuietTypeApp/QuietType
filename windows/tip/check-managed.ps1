param([Parameter(Mandatory)][string]$OutputFolder)
$ErrorActionPreference = 'Stop'
if (!(Test-Path -LiteralPath "$OutputFolder/DONE")) { throw 'Incomplete Sandbox run' }
$setup = @(Get-Content -LiteralPath "$OutputFolder/setup.txt" | Where-Object { $_ -match '^en-US factory=00000000 rules=1 ' })
if ($setup.Count -ne 3 -or $setup[0] -notmatch ' exact=0$' -or
    $setup[1] -notmatch ' exact=1$' -or $setup[2] -notmatch ' exact=0$') {
    throw 'Provider did not confirm absent, active and removed. Do not infer editor compatibility.'
}
$rows = Get-Content -LiteralPath "$OutputFolder/results.txt"
$missed = 0
foreach ($surface in 'edge ta','edge in','edge ce','chrome ta','chrome in','chrome ce','notepad edit') {
    $key = $surface.Replace(' ',"`t")
    foreach ($mode in 'acl-off','acl-on') {
        $prefix = "$mode`t$key`t"
        $focus = @($rows | Where-Object { $_.StartsWith("INFO`t${prefix}focus`tforeground=1`t") })
        $custom = @($rows | Where-Object { $_ -match "^(PASS|FAIL)`t${prefix}custom`t" })
        if ($focus.Count -ne 1 -or $custom.Count -ne 1 -or $custom[0] -match '<unreadable>') {
            throw "Incomplete or unfocused $surface $mode"
        }
        if ($custom[0].StartsWith("FAIL")) {
            if ($mode -eq 'acl-off') { throw "Invalid baseline for $surface" }
            $missed++
        }
    }
}
Write-Output "Provider activation and removal verified. Custom edit failures: $missed of 7."
if ($missed) { throw 'Managed editing did not pass every surface' }
