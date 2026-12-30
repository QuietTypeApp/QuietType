@echo off
setlocal
if /i not "%USERNAME%"=="WDAGUtilityAccount" exit /b 2
set OUT=C:\qt\out
set BROWSERS=
if exist C:\qt\edge\msedge.exe set BROWSERS=edge=C:\qt\edge\msedge.exe
if exist C:\qt\chrome\chrome.exe set BROWSERS=%BROWSERS% chrome=C:\qt\chrome\chrome.exe
xcopy /e /i /y /q C:\qt\bin C:\qtl >nul
ver > %OUT%\setup.txt
echo baseline >> %OUT%\setup.txt
C:\qtl\probe.exe >> %OUT%\setup.txt
C:\qtl\harness.exe acl-off %OUT%\results.txt C:\qtl\tsf.html %BROWSERS%
echo enabled >> %OUT%\setup.txt
powershell.exe -NoProfile -Command "$d=Join-Path $env:APPDATA 'Microsoft\Spelling\en-US'; New-Item -ItemType Directory -Force $d | Out-Null; 'qzmesage|message' | Set-Content -Encoding Unicode (Join-Path $d 'QuietTypeLab.acl'); Start-Sleep -Seconds 3"
C:\qtl\probe.exe >> %OUT%\setup.txt
C:\qtl\harness.exe acl-on %OUT%\results.txt C:\qtl\tsf.html %BROWSERS%
echo removed >> %OUT%\setup.txt
powershell.exe -NoProfile -Command "Remove-Item -LiteralPath (Join-Path $env:APPDATA 'Microsoft\Spelling\en-US\QuietTypeLab.acl'); Start-Sleep -Seconds 3"
C:\qtl\probe.exe >> %OUT%\setup.txt
echo done > %OUT%\DONE
