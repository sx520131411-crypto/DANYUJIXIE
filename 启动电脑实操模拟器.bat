@echo off
chcp 65001 >nul
cd /d "%~dp0"
if not exist "build\danyu_sim_gui.exe" (
    powershell -ExecutionPolicy Bypass -File "tools\build_gui_sim.ps1"
)
start "" "build\danyu_sim_gui.exe"
