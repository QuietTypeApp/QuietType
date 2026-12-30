# Report each surface independently. Never credit undo for an edit that failed.
param([Parameter(Mandatory)][string]$Results)
$ErrorActionPreference = 'Stop'
$checks = @{}
foreach ($line in Get-Content -LiteralPath $Results) {
    $p = $line -split "\t"
    if ($p.Count -lt 8 -or $p[1] -notin 'on','off' -or $p[0] -notin 'PASS','FAIL','INFO') { continue }
    $key = $p[1..4] -join '/'
    if ($checks.ContainsKey($key)) { throw "Repeated fixture $key" }
    $checks[$key] = $p
}
foreach ($surface in 'edge/ta','edge/ce','chrome/ta','chrome/ce','notepad/edit') {
    $record = [ordered]@{Target=$surface}
    foreach ($scenario in 'correction','sentence','burst','pasteSpace','undoOnce','redo','typedSpace','heldSpace','shortSpace','shiftPaste','fastPaste','seed','seedEdit','seedUndo','continuous','continuousUndo') {
        $baseline = $checks["off/$surface/$scenario"]
        $trial = $checks["on/$surface/$scenario"]
        $record[$scenario] = if ($scenario -eq 'seedUndo' -and
            ($record.seed -ne 'PASS' -or $record.seedEdit -ne 'PASS')) { 'skipped' }
            elseif ($scenario -eq 'continuousUndo' -and $record.continuous -ne 'PASS') { 'skipped' }
            elseif (!$baseline -or !$trial) { 'missing' }
            elseif ($baseline[0] -eq 'FAIL') { 'baseline' }
            elseif ($scenario -in 'undoOnce','redo' -and $record.correction -ne 'PASS') { 'skipped' }
            elseif ($scenario -eq 'redo' -and $record.undoOnce -ne 'PASS') { 'skipped' }
            elseif ($trial[0] -ne 'PASS') { 'FAIL' }
            elseif ($scenario -eq 'undoOnce' -and $trial[7] -ne 'caret=7') { 'caret' }
            elseif ($scenario -eq 'redo' -and $trial[7] -ne 'caret=8') { 'caret' }
            else { 'PASS' }
    }
    [pscustomobject]$record
}
