# One command: build the experimental TSF service, run it in a throwaway Windows Sandbox, collect results.
# Nothing is registered, installed or loaded on this computer. The sandbox has networking disabled
# and is discarded on close. Only the per-run output directory is writable.
# -Managed skips TSF registration and tests a guest-only synthetic spelling list.
#   powershell -NoProfile -ExecutionPolicy Bypass -File .\windows\tip\sandbox.ps1 [-KeepOpen]
[CmdletBinding()]
param([switch]$KeepOpen, [switch]$Managed, [switch]$Inventory, [switch]$Delivery, [switch]$RangeTest, [switch]$IncludeDelimiter, [switch]$SpaceState, [switch]$Hybrid, [switch]$Live, [ValidateSet('edge','chrome','notepad','wordpad','writer','first','learn','install')][string]$App = 'edge', [int]$TimeoutMinutes = 30)
if ($Hybrid -and ($SpaceState -or $IncludeDelimiter -or $RangeTest -or $Managed -or $Inventory -or $Delivery)) { throw 'Choose a single experiment' }
if ($Live -and ($Hybrid -or $SpaceState -or $IncludeDelimiter -or $RangeTest -or $Managed -or $Inventory -or $Delivery)) { throw 'Choose a single experiment' }
if ($SpaceState) { $IncludeDelimiter=$true }
if ($RangeTest) { $Delivery=$true }
if ($IncludeDelimiter -and ($Delivery -or $Inventory -or $Managed)) { throw 'Choose a single experiment' }
if ($Delivery -and ($Inventory -or $Managed)) { throw 'Choose a single experiment' }
$ErrorActionPreference = 'Stop'
$root = Resolve-Path "$PSScriptRoot/../.."
Push-Location $root
try {
    if (-not (Test-Path "$env:windir\System32\WindowsSandbox.exe")) {
        throw "Windows Sandbox is not enabled. In an elevated PowerShell run: Enable-WindowsOptionalFeature -Online -FeatureName Containers-DisposableClientVM -All, then reboot."
    }
    if (Get-Process WindowsSandbox, WindowsSandboxClient -ErrorAction SilentlyContinue) {
        throw 'A Windows Sandbox is already running. Close it first (only one can run at a time).'
    }

    $zig = Join-Path $root '.tools/ziglang/zig.exe'
    if (-not (Test-Path $zig)) { $zig = (Get-Command zig).Source }
    $run = Join-Path $root ('build/tsf/run-' + [guid]::NewGuid().ToString('N'))
    $bin = Join-Path $run 'bin'
    $out = Join-Path $run 'out'
    New-Item -ItemType Directory -Force $bin, $out | Out-Null

    $flags = '-target','x86_64-windows-gnu','-std=c++20','-Wall','-Wextra','-Werror','-O2','-fno-rtti','-fno-exceptions','-nostdlib++','-Icore'
    if ($Hybrid) { $flags += '-DQT_HYBRID','-DQT_INCLUDE_DELIMITER' }
    if ($Live) { $flags += '-DQT_LIVE' }
    if ($SpaceState) { $flags += '-DQT_SPACE_STATE' }
    if ($IncludeDelimiter) { $flags += '-DQT_INCLUDE_DELIMITER' }
    # LibreOffice needs these Microsoft libraries, which the guest lacks.
    if ($Inventory -or $App -eq 'writer') {
        New-Item -ItemType Directory "$bin/runtime" | Out-Null
        foreach ($dll in 'msvcp140','msvcp140_1','msvcp140_2','vcruntime140','vcruntime140_1','concrt140','msvcp140_atomic_wait','msvcp140_codecvt_ids') {
            $path = "$env:windir/System32/$dll.dll"
            if (!(Test-Path $path)) { continue }
            $signature = Get-AuthenticodeSignature $path
            if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -notmatch 'O=Microsoft Corporation,') {
                throw "Unexpected runtime signature for $dll"
            }
            Copy-Item $path "$bin/runtime"
        }
    }
    if ($Inventory) {
        if ($Managed) { throw 'Choose a single experiment' }
        & $zig c++ @flags windows/tip/capabilities.cpp -lole32 -loleaut32 -loleacc -luuid -luser32 -o "$bin/inventory.exe"
        if ($LASTEXITCODE) { throw 'Inventory build failed' }
        Copy-Item windows/tip/capabilities.cmd "$bin/run.cmd"
        Copy-Item windows/tip/inventory.ps1 $bin
        '<!doctype html><textarea autofocus></textarea>' | Set-Content "$bin/blank.html" -Encoding ascii
    } else {
        if ($Delivery) {
            if ($RangeTest) {
                (Get-Content windows/tip/delivery.cmd) -replace 'harness.exe delivery ', 'harness.exe range ' | Set-Content "$bin/run.cmd" -Encoding ascii
            } else { Copy-Item windows/tip/delivery.cmd "$bin/run.cmd" }
        } elseif ($Live) {
            node tools/pack/support.js build
            if ($LASTEXITCODE) { throw 'Support data failed' }
            node tools/pack/engine.js build
            if ($LASTEXITCODE) { throw 'Engine data failed' }
            node tools/pack/icon.js build
            if ($LASTEXITCODE) { throw 'Icons failed' }
            & $zig rc /i build /i windows /fo build/app.res windows/app.rc
            if ($LASTEXITCODE) { throw 'Resources failed' }
            if ($App -eq 'install') {
                # The real installer, exactly as handed out. It ignores simulated typing by design.
                Copy-Item build/QuietTypeLive.exe "$bin/QuietTypeSetup.exe" # the name makes it the installer
                Copy-Item windows/tip/install.ps1 $bin
            }
            & $zig c++ @flags -DQT_GUEST -Ibuild windows/live.cpp core/engine.cpp core/english.cpp build/app.res -luser32 -lgdi32 -lcomdlg32 -lole32 -loleaut32 -loleacc -lshell32 -ladvapi32 -luuid -lcrypt32 -lcomctl32 -lversion '-Wl,--subsystem,windows' -o "$bin/live.exe"
            if ($LASTEXITCODE) { throw 'Live build failed' }
        } elseif ($Managed) {
            & $zig c++ @flags -DMANAGED_FIXTURE windows/spelling_probe.cpp core/english.cpp -lole32 -o "$bin/probe.exe"
            if ($LASTEXITCODE) { throw 'Spelling probe build failed' }
        } else {
            & $zig c++ @flags -shared windows/tip/tip.cpp core/english.cpp windows/tip/tip.def -lole32 -loleaut32 -ladvapi32 -luser32 -o "$bin/qt_tip.dll"
            if ($LASTEXITCODE) { throw 'TSF service build failed' }
            & $zig c++ @flags windows/tip/tipctl.cpp -lole32 -luser32 -o "$bin/tipctl.exe"
            if ($LASTEXITCODE) { throw 'tipctl build failed' }
        }
        & $zig c++ @flags -municode windows/tip/harness.cpp core/english.cpp -luser32 -lole32 -loleaut32 -luuid -o "$bin/harness.exe"
        if ($LASTEXITCODE) { throw 'harness build failed' }
        Copy-Item windows/tip/tsf.html $bin
        if ($Managed) { Copy-Item windows/tip/managed.cmd "$bin/run.cmd" }
        elseif ($Live) { (Get-Content windows/tip/live.cmd) -replace '@APP@', $App | Set-Content "$bin/run.cmd" -Encoding ascii }
        elseif (!$Delivery) { Copy-Item windows/tip/run.cmd $bin }
    }
    Remove-Item "$bin/*.pdb", "$bin/*.lib" -ErrorAction SilentlyContinue

    function Map($hostPath, $sandboxPath, $readOnly) {
        "    <MappedFolder><HostFolder>$hostPath</HostFolder><SandboxFolder>$sandboxPath</SandboxFolder><ReadOnly>$($readOnly.ToString().ToLower())</ReadOnly></MappedFolder>"
    }
    $maps = @((Map $bin 'C:\qt\bin' $true), (Map $out 'C:\qt\out' $false))
    $edge = "${env:ProgramFiles(x86)}\Microsoft\Edge\Application"
    if (Test-Path "$edge\msedge.exe") { $maps += Map $edge 'C:\qt\edge' $true }
    $chrome = "$env:ProgramFiles\Google\Chrome\Application"
    if (Test-Path "$chrome\chrome.exe") { $maps += Map $chrome 'C:\qt\chrome' $true }
    $office = "$env:ProgramFiles\LibreOffice"
    if (($Inventory -or $App -eq 'writer') -and (Test-Path "$office\program\soffice.exe")) { $maps += Map $office 'C:\qt\office' $true }

    $wsb = Join-Path $run 'QuietType.wsb'
    @"
<Configuration>
  <Networking>Disable</Networking>
  <vGPU>Disable</vGPU>
  <ClipboardRedirection>Disable</ClipboardRedirection>
  <AudioInput>Disable</AudioInput>
  <VideoInput>Disable</VideoInput>
  <PrinterRedirection>Disable</PrinterRedirection>
  <MappedFolders>
$($maps -join "`n")
  </MappedFolders>
  <LogonCommand><Command>C:\qt\bin\run.cmd</Command></LogonCommand>
</Configuration>
"@ | Set-Content -Encoding utf8 $wsb

    Write-Output 'Starting Windows Sandbox. Leave its window open and do not type into it; the test types by itself.'
    $started = Get-Date
    Start-Process $wsb -WindowStyle Hidden
    $deadline = $started.AddMinutes($TimeoutMinutes)
    # Read-only: a minimized Sandbox window or a locked PC removes the guest desktop. Record which.
    Add-Type -Namespace QT -Name Win -MemberDefinition '[DllImport("user32.dll")] public static extern bool IsIconic(System.IntPtr h);'
    $last = ''
    while (-not (Test-Path "$out/DONE") -and (Get-Date) -lt $deadline) {
        Start-Sleep -Seconds 2
        $client = Get-Process WindowsSandboxClient -ErrorAction SilentlyContinue | Where-Object { $_.StartTime -ge $started } | Select-Object -First 1
        $state = if (Get-Process LogonUI -ErrorAction SilentlyContinue) { 'PC locked' } elseif (!$client) { 'no window yet' } elseif ([QT.Win]::IsIconic($client.MainWindowHandle)) { 'minimized' } else { 'visible' }
        if ($state -ne $last) { "$(Get-Date -Format HH:mm:ss) $state" | Add-Content "$run/window.txt"; $last = $state }
    }
    $finished = Test-Path "$out/DONE"

    if (-not $KeepOpen) {
        Get-Process WindowsSandbox, WindowsSandboxClient -ErrorAction SilentlyContinue |
            Where-Object { $_.StartTime -ge $started } | Stop-Process -Force
    }
    Write-Output "`n=== setup ==="
    Get-Content "$out/setup.txt" -ErrorAction SilentlyContinue
    Write-Output "`n=== results ==="
    Get-Content "$out/results.txt" -ErrorAction SilentlyContinue
    Write-Output "`nFull output, including per-process counters: $out"
    if (-not $finished) { throw "Timed out after $TimeoutMinutes minutes. Rerun with -KeepOpen to watch the sandbox." }
    $summary = @(Get-Content "$out/results.txt" | Where-Object { $_ -match '^SUMMARY' })
    if ($Delivery) {
        $rows = Get-Content "$out/results.txt"
        if ($RangeTest) {
            $events = @($rows -match '^EVENTS')
            if ($events.Count -ne 35 -or ($events -match '\s(-1|0)$') -or
                ($rows -match '^RANGE').Count -ne 35 -or ($rows -match '^PASS').Count -ne 35 -or
                ($rows -match 'foreground=0|^FAIL') -or $summary.Count -ne 1 -or
                $summary[0] -notmatch '^SUMMARY\s+range\s+failures=0$') { throw 'Failed or incomplete range test' }
            return
        }
        if (($rows -match '^PASS').Count -ne 28 -or ($rows -match 'foreground=0|^FAIL') -or
            $summary.Count -ne 1 -or $summary[0] -ne "SUMMARY`tdelivery`tfailures=0") { throw 'Failed or incomplete delivery test' }
        return
    }
    if ($Inventory) {
        if ($summary.Count -ne 4 -or ($summary -match 'focused=0$')) { throw 'Incomplete inventory. Check individual results.' }
        return
    }
    if ($Managed) {
        & "$PSScriptRoot/check-managed.ps1" -OutputFolder $out
        if ($summary.Count -ne 2 -or $summary[0] -ne "SUMMARY`tacl-off`tfailures=0" -or
            $summary[1] -ne "SUMMARY`tacl-on`tfailures=0") { throw 'Managed edit qualification failed or incomplete' }
        return
    }
    if ($Live -and $App -eq 'install') {
        if ($summary.Count -ne 1 -or $summary[0] -ne "SUMMARY`tinstall`tfailures=0") { throw 'Installer test failed or incomplete' }
        return
    }
    if ($Live -and $App -eq 'learn') {
        if ($summary.Count -ne 3 -or ($summary -ne "SUMMARY`ton`tfailures=0") -or !(Select-String -Quiet '^sealed' "$out/setup.txt")) { throw 'Learning test failed or incomplete' }
        return
    }
    if ($Hybrid) {
        $matrix = & "$PSScriptRoot/hybrid-report.ps1" -Results "$out/results.txt"
        $matrix | Format-List | Out-Host
        if ($matrix.Count -ne 2 -or $matrix.Qualified -contains $false) {
            throw 'Hybrid qualification failed or incomplete'
        }
    }
    if ($IncludeDelimiter) {
        $matrix = & "$PSScriptRoot/delimiter-report.ps1" -Results "$out/results.txt"
        $matrix | Format-Table -AutoSize | Out-Host
        foreach ($row in $matrix) {
            foreach ($check in 'correction','sentence','burst','pasteSpace','undoOnce','redo','typedSpace','heldSpace','shortSpace','shiftPaste','fastPaste','seed','seedEdit','seedUndo','continuous','continuousUndo') {
                if ($row.$check -ne 'PASS') { throw 'Incomplete or failed native delimiter experiment' }
            }
        }
    }
    if ($summary.Count -ne 2 -or $summary[0] -ne "SUMMARY`toff`tfailures=0" -or
        $summary[1] -ne "SUMMARY`ton`tfailures=0") { throw 'Fixture checks failed or incomplete. Inspect results.txt.' }
} finally {
    Pop-Location
}
