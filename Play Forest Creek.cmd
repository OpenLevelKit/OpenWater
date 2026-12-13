@echo off
setlocal
if exist "%~dp0Saved\StagedBuilds\Windows\WaterLab.exe" (
    "%~dp0Saved\StagedBuilds\Windows\WaterLab.exe" -WaterShowcase -Windowed -ResX=1920 -ResY=1080
    exit /b
)
where pwsh.exe >nul 2>nul
if errorlevel 1 (
    powershell.exe -NoProfile -File "%~dp0Tools\creek.ps1" Play
) else (
    pwsh.exe -NoProfile -File "%~dp0Tools\creek.ps1" Play
)
if errorlevel 1 pause
