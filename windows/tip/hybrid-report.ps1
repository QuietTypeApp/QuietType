# Evaluate the fixed guest corpus only. Missing cases always disqualify an arm.
param([Parameter(Mandatory)][string]$Results)
$ErrorActionPreference='Stop'
$rows=Get-Content -LiteralPath $Results
foreach ($arm in 'off','on') {
    $seen=@{}
    $passed=@{basic=0;undo=0;protected=0;rapid=0;paste=0}
    $missed=0
    $other=0
    $focus=0
    foreach ($line in $rows) {
        $p=$line -split "\t"
        if ($p.Count -lt 5 -or $p[1] -ne $arm) { continue }
        if ($p[4] -eq 'focus' -and $p[5] -eq 'foreground=1') { ++$focus; continue }
        if ($p[0] -notin 'PASS','FAIL' -or $p.Count -lt 8) { continue }
        $key=$p[2..4] -join '/'
        if ($seen.ContainsKey($key)) { throw "Duplicate $key" }
        $seen[$key]=$p[0]
        $kind=$p[4] -replace '^rapid[0-9]+$','rapid' -replace '^paste(Ctrl|Shift|Whole)$','paste'
        if ($p[0] -eq 'PASS') { ++$passed[$kind] }
        elseif ($kind -eq 'rapid') {
            # Accept each original or corrected spelling only for integrity
            # classification. The actual qualification still requires every fix.
            if ($p[6].Replace('~',' ') -cmatch '^actual="(becuase|because) (adn|and) (teh|the) "$' -and
                $p[7] -eq 'caret=16') { ++$missed } else { ++$other }
        }
    }
    $missing=0
    foreach ($app in 'chrome','edge') {
        if (!$seen.ContainsKey("$app/pw/protected")) { ++$missing }
        foreach ($field in 'ta','ce') {
            foreach ($label in @('basic','undo','pasteCtrl','pasteShift','pasteWhole') + @(0..24 | ForEach-Object { "rapid$_" })) {
                if (!$seen.ContainsKey("$app/$field/$label")) { ++$missing }
            }
        }
    }
    [pscustomobject]@{
        Arm=if ($arm -eq 'on') {'Hybrid'} else {'Scripted replay'}
        Basic=$passed.basic
        Undo=$passed.undo
        Paste=$passed.paste
        Protected=$passed.protected
        Rapid=$passed.rapid
        MissedOnly=$missed
        OtherMismatch=$other
        Missing=$missing
        Qualified=($missing -eq 0 -and $focus -eq 6 -and $seen.Count -eq 122 -and
            $seen.Values -notcontains 'FAIL' -and ($rows -contains "SUMMARY`t$arm`tfailures=0"))
    }
}
