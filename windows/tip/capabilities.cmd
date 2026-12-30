@echo off
if /i not "%USERNAME%"=="WDAGUtilityAccount" exit /b 2
ver > C:\qt\out\setup.txt
powershell.exe -NoProfile -ExecutionPolicy Bypass -File C:\qt\bin\inventory.ps1 > C:\qt\out\results.txt 2>&1
echo done > C:\qt\out\DONE
