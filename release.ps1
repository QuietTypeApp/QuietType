# Run from a fresh checkout of the exact approved tag. No network or publication.
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
$version = '1.0.0'
$tag = "v$version"
if ((zig version) -ne '0.14.1') { throw 'Expected Zig 0.14.1' }
if ((node --version) -ne 'v24.11.0') { throw 'Expected Node 24.11.0' }
if ((git describe --tags --exact-match HEAD) -ne $tag) { throw "Expected $tag" }
if ((git status --porcelain) -or (Test-Path build) -or (Test-Path release)) { throw 'Use a fresh checkout' }
node tools/pack/funding.js --check
if ($LASTEXITCODE) { throw 'README funding data mismatch' }
& ./verify.ps1 -ReleaseBuild
if ($LASTEXITCODE -or (git status --porcelain)) { throw 'Verification failed or modified tracked files' }
$dir = "release/$version"
New-Item -ItemType Directory -Path $dir | Out-Null
$setup = "QuietTypeSetup-$version.exe"
$source = "QuietType-$version-source.zip"
Copy-Item build/QuietTypeLive.exe "$dir/$setup"
Copy-Item docs/Release-Notes.md "$dir/Release-Notes.md"
# Git stores a local DOS timestamp alongside UTC. Keep both in UTC.
$oldTZ = $env:TZ
try {
    $env:TZ = 'UTC0'
    git archive --format=zip -o "$dir/$source" HEAD
    if ($LASTEXITCODE) { throw 'Source archive failed' }
} finally { $env:TZ = $oldTZ }
Add-Type -AssemblyName System.IO.Compression.FileSystem
$epoch = [long](git log -1 --format=%ct)
$expected = [DateTimeOffset]::FromUnixTimeSeconds($epoch - ($epoch % 2)).UtcDateTime
$zip = [IO.Compression.ZipFile]::OpenRead((Resolve-Path "$dir/$source").Path)
try {
    foreach ($entry in $zip.Entries) {
        if ($entry.LastWriteTime.DateTime.Ticks -ne $expected.Ticks) { throw 'ZIP timestamp is not UTC' }
    }
} finally { $zip.Dispose() }
$lines = foreach ($file in $setup,$source,'Release-Notes.md') {
    $digest = (Get-FileHash "$dir/$file" -Algorithm SHA256).Hash.ToLowerInvariant()
    "$digest  $file"
}
$lines | Set-Content "$dir/SHA256SUMS.txt" -Encoding ASCII
Write-Output $lines

