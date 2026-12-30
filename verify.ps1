param([switch]$ReleaseBuild)
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    $compiler = Join-Path $PSScriptRoot '.tools/ziglang/zig.exe'
    if (!(Test-Path $compiler)) { $compiler = (Get-Command zig).Source }
    New-Item -ItemType Directory -Force build | Out-Null
    node tests/support.js build
    if ($LASTEXITCODE) { throw 'Support tests failed' }
    if ($ReleaseBuild) { node tools/pack/support.js build --release } else { node tools/pack/support.js build }
    if ($LASTEXITCODE) { throw 'Support data generation failed' }
    node tools/pack/build.js
    if ($LASTEXITCODE) { throw 'English validation failed' }
    node tools/pack/engine.js build
    if ($LASTEXITCODE) { throw 'Engine data generation failed' }
    node tools/pack/engine.js build/test tests/language
    if ($LASTEXITCODE) { throw 'Test language generation failed' }
    node tools/pack/wordfreq.js packs/es
    if ($LASTEXITCODE) { throw 'Spanish word list failed' }
    node tools/pack/engine.js build/test packs/es
    if ($LASTEXITCODE) { throw 'Spanish generation failed' }
    node tools/pack/icon.js build
    if ($LASTEXITCODE) { throw 'Icon generation failed' }
    & $compiler rc /i build /i windows /fo build/app.res windows/app.rc
    if ($LASTEXITCODE) { throw 'Resource build failed' }
    foreach ($target in 'support_controls','support_fixture','tests','session','language','spanish','habits_store_test','engine_probe','spaces_probe','QuietTypeLive','profile','profile_store_test','interruptions','control_test','store_test','benchmark') {
        $sources = switch ($target) {
            'support_controls' { 'tests/support_controls.cpp','-Iwindows','-Ibuild','-luser32','-lgdi32','-ladvapi32','-lcomctl32' }
            'support_fixture' { 'tests/support_controls.cpp','-Iwindows','-Ibuild/support-fixture','-luser32','-lgdi32','-ladvapi32','-lcomctl32' }
            'profile_store_test' { 'windows/profile_store_test.cpp','core/english.cpp','-lcrypt32','-lshell32' }
            'profile' { 'tests/profile.cpp','core/english.cpp' }
            'interruptions' { 'tests/interruptions.cpp','core/english.cpp' }
            'session' { 'tests/session.cpp','core/engine.cpp','core/english.cpp','-Ibuild' }
            'language' { 'tests/language.cpp','-lcrypt32','core/engine.cpp','core/english.cpp','-Ibuild','-lshell32' }
            'spanish' { 'tests/spanish.cpp','core/engine.cpp','core/english.cpp','-Ibuild','-lshell32' }
            'habits_store_test' { 'windows/habits_store_test.cpp','core/english.cpp','-lcrypt32','-lshell32' }
            'engine_probe' { 'tests/engine_probe.cpp','core/engine.cpp','-Ibuild' }
            'spaces_probe' { 'tests/spaces_probe.cpp','core/engine.cpp','core/english.cpp','-Ibuild' }
            'QuietTypeLive' { 'windows/live.cpp','core/engine.cpp','core/english.cpp','build/app.res','-Ibuild','-luser32','-lgdi32','-lcomdlg32','-lole32','-loleaut32','-loleacc','-lshell32','-ladvapi32','-luuid','-lcrypt32','-lcomctl32','-lversion','-Wl,--subsystem,windows','-s' }
            'tests' { 'tests/tests.cpp','core/english.cpp' }
            'control_test' { 'windows/control_test.cpp','core/english.cpp','-luser32' }
            'store_test' { 'windows/store_test.cpp','core/english.cpp','-luser32','-lole32' }
            'benchmark' { 'tests/benchmark.cpp','core/english.cpp' }
        }
        & $compiler c++ -std=c++20 -Wall -Wextra -Werror -O2 -fno-rtti -fno-exceptions -nostdlib++ -Icore @sources -o "build/$target.exe"
        if ($LASTEXITCODE) { throw "Build failed for $target" }
        # Hooks the keyboard, so it is only built here. Test with windows/tip/sandbox.ps1 -Live.
        if ($target -eq 'QuietTypeLive') {
            # Normalize the COFF timestamp on the newly linked unsigned binary, before hashing.
            $exePath = Join-Path $PSScriptRoot 'build/QuietTypeLive.exe'
            $bytes = [IO.File]::ReadAllBytes($exePath)
            $pe = [BitConverter]::ToInt32($bytes,60)
            if ([BitConverter]::ToUInt32($bytes,$pe) -ne 0x4550) { throw 'Invalid PE' }
            [Array]::Clear($bytes,($pe+8),4)
            [IO.File]::WriteAllBytes($exePath,$bytes)
            node -e "const fs=require('fs'),exe=fs.readFileSync('build/QuietTypeLive.exe'); for(const id of ['casual-chat','coding','work-polish','fast-typing']) require('assert')(exe.includes(fs.readFileSync('packs/overlays/'+id+'.qtpack')),id+' missing from app')"
            if ($LASTEXITCODE) { throw 'Starter pack embedding failed' }
            continue
        }
        if ($target -eq 'engine_probe') {
            node tests/engine.js
            if ($LASTEXITCODE) { throw 'Engine accuracy regressed' }
            node tests/pack_words.js
            if ($LASTEXITCODE) { throw 'Added words regressed' }
            node tests/habits.js
            if ($LASTEXITCODE) { throw 'Learning regressed' }
            continue
        }
        if ($target -eq 'spaces_probe') {
            node tests/spaces.js
            if ($LASTEXITCODE) { throw 'Misplaced spaces regressed' }
            node tests/real_words.js
            if ($LASTEXITCODE) { throw 'Real-word slips regressed' }
            continue
        }
        & ".\build\$target.exe"
        if ($LASTEXITCODE) { throw "Verification failed for $target" }
    }
} finally {
    Pop-Location
}
