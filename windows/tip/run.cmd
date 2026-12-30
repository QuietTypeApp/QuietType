@echo off
rem Runs INSIDE Windows Sandbox only (LogonCommand). Everything here is discarded when the sandbox closes.
rem Quick mode: textarea and contenteditable in each browser plus Notepad, first four scenarios.
setlocal
set OUT=C:\qt\out
set KEY=HKCU\Software\QuietTypeExperiment
set QT_QUICK=1
xcopy /e /i /y /q C:\qt\bin C:\qtl >nul
set BROWSERS=
if exist C:\qt\edge\msedge.exe set BROWSERS=%BROWSERS% edge=C:\qt\edge\msedge.exe
if exist C:\qt\chrome\chrome.exe set BROWSERS=%BROWSERS% chrome=C:\qt\chrome\chrome.exe
ver > %OUT%\setup.txt
echo browsers=%BROWSERS% >> %OUT%\setup.txt

rem Pass 1: service not installed (baseline).
C:\qtl\harness.exe off %OUT%\results.txt C:\qtl\tsf.html %BROWSERS%

regsvr32 /s C:\qtl\qt_tip.dll
echo regsvr32=%errorlevel% >> %OUT%\setup.txt
C:\qtl\tipctl.exe activate >> %OUT%\setup.txt 2>&1

rem Pass 2: service on (measurement-only: AllowMissingScope + AllowUnarmedEdit so Chromium
rem InputScope, bounded GetText, SetText, caret and undo can be measured even when
rem ITfKeyEventSink receives 0 key events).
reg add %KEY% /v Enabled /t REG_DWORD /d 1 /f >nul
reg add %KEY% /v AllowMissingScope /t REG_DWORD /d 1 /f >nul
reg add %KEY% /v AllowUnarmedEdit /t REG_DWORD /d 1 /f >nul
C:\qtl\harness.exe on %OUT%\results.txt C:\qtl\tsf.html %BROWSERS%
mkdir %OUT%\tip 2>nul
move /y %TEMP%\qt-tip-*.txt %OUT%\tip\ >nul 2>&1

C:\qtl\tipctl.exe deactivate >> %OUT%\setup.txt 2>&1
regsvr32 /u /s C:\qtl\qt_tip.dll
echo unregister=%errorlevel% >> %OUT%\setup.txt
echo done > %OUT%\DONE
