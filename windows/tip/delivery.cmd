@echo off
setlocal
if /i not "%USERNAME%"=="WDAGUtilityAccount" exit /b 2
ver > C:\qt\out\setup.txt
xcopy /e /i /y /q C:\qt\bin C:\qtl >nul
C:\qtl\harness.exe delivery C:\qt\out\results.txt C:\qtl\tsf.html edge=C:\qt\edge\msedge.exe chrome=C:\qt\chrome\chrome.exe
echo done > C:\qt\out\DONE
