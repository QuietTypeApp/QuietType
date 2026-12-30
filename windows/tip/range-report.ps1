# Summarize only fixed guest fixtures. A text-only undo does not pass the caret gate.
param([Parameter(Mandatory)][string]$Results)
$ErrorActionPreference = 'Stop'
$rows = Get-Content -LiteralPath $Results
foreach ($app in 'notepad','edge','chrome') {
    foreach ($field in $(if ($app -eq 'notepad') { 'edit' } else { 'ta','in','ce' })) {
        $checks = @{}
        $undoText = $null
        foreach ($line in $rows) {
            $parts = $line -split "\t"
            if ($parts.Count -lt 8 -or $parts[1] -ne 'range' -or $parts[2] -ne $app -or
                $parts[3] -ne $field -or $parts[0] -notin 'PASS','FAIL') { continue }
            if ($checks.ContainsKey($parts[4])) { throw 'Duplicate fixture check' }
            if ($parts[4] -eq "undo" -and $checks.basic -ne "PASS") { continue }
            $checks[$parts[4]] = $parts[0]
            if ($parts[4] -eq 'undo') {
                $undoText = $parts[6].Replace('~',' ') -ceq 'actual="mesage "'
            }
        }
        [pscustomobject]@{
            App=$app
            Field=$field
            Basic=$checks.basic
            UndoText=$undoText
            UndoWithCaret=$checks.undo
            Prefix=$checks.prefix
            Late=$checks.late
            Sequence=$checks.sequence
        }
    }
}
