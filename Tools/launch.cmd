@echo off
setlocal
set "game=%~dp0..\Saved\StagedBuilds\Windows\WaterLab.exe"
set "size=-ResX=1920 -ResY=1080"
set "scene=-WaterShowcase"
set "script=creek.ps1"
set "options=-Scene %~1"
if "%~1"=="Shore" set "scene=-WaterShore"
if "%~1"=="Survey" set "scene=-WaterSurvey"
if "%~1"=="Inlet" set "scene=-WaterInlet"
if "%~1"=="Falls" set "scene=-WaterFalls"
if "%~1"=="Tank" (
    set "scene=-WaterShowcase -WaterTank"
    set "options=-Tank"
)
if "%~1"=="Outlet" (
    set "scene=-WaterShowcase -WaterTank -WaterOutlet"
    set "options=-Outlet"
)
if "%~1"=="Lab" (
    set "size=-ResX=1280 -ResY=720"
    set "scene="
    set "script=lab.ps1"
    set "options="
)
if exist "%game%" (
    "%game%" %scene% -Windowed %size%
    exit /b
)
set "shell=pwsh.exe"
where pwsh.exe >nul 2>nul
if errorlevel 1 set "shell=powershell.exe"
"%shell%" -NoProfile -File "%~dp0%script%" Play %options%
if errorlevel 1 pause
