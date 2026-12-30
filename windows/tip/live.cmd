@echo off
rem Runs INSIDE Windows Sandbox only. Types with QuietType off, then on.
setlocal
if /i not "%USERNAME%"=="WDAGUtilityAccount" exit /b 2
set OUT=C:\qt\out
xcopy /e /i /y /q C:\qt\bin C:\qtl >nul
ver > %OUT%\setup.txt
rem One app per run: sandbox.ps1 -Live -App edge, chrome, notepad, wordpad or writer.
set QT_APP=@APP@
set APPS=
if %QT_APP%==writer set PATH=C:\qtl\runtime;%PATH%
if %QT_APP%==edge set APPS=edge=C:\qt\edge\msedge.exe
if %QT_APP%==first set APPS=edge=C:\qt\edge\msedge.exe chrome=C:\qt\chrome\chrome.exe
if %QT_APP%==chrome set APPS=chrome=C:\qt\chrome\chrome.exe
if %QT_APP%==install goto install
if %QT_APP%==learn goto learn
rem These cases were written without capitals. The writer cases include them.
if not %QT_APP%==writer reg add HKCU\Software\QuietType /v Capitals /t REG_DWORD /d 0 /f >nul
C:\qtl\harness.exe off %OUT%\results.txt C:\qtl\tsf.html %APPS%
if errorlevel 9 goto done
start "" C:\qtl\live.exe
ping -n 4 127.0.0.1 >nul
C:\qtl\harness.exe on %OUT%\results.txt C:\qtl\tsf.html %APPS%
taskkill /im live.exe >> %OUT%\setup.txt 2>&1
ping -n 3 127.0.0.1 >nul
goto done
:install
powershell -NoProfile -ExecutionPolicy Bypass -File C:\qtl\install.ps1 >> %OUT%\setup.txt 2>&1
goto done
:learn
rem Remembering must survive a restart of the program.
for %%P in (1 2 3) do (
  set QT_PHASE=%%P
  start "" C:\qtl\live.exe
  ping -n 4 127.0.0.1 >nul
  C:\qtl\harness.exe on %OUT%\results.txt C:\qtl\tsf.html
  taskkill /im live.exe >> %OUT%\setup.txt 2>&1
  ping -n 4 127.0.0.1 >nul
)
dir "%LOCALAPPDATA%\QuietType-*" >> %OUT%\setup.txt 2>&1
findstr /i recieve "%LOCALAPPDATA%\QuietType-learned-v1.dat" >nul && echo READABLE >> %OUT%\setup.txt || echo sealed >> %OUT%\setup.txt
:done
echo done > %OUT%\DONE
