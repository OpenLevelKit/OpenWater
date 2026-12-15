# Exercise the drop-in source archive outside WaterLab. RunUAT owns its fresh output directory.
[CmdletBinding()]
param([string]$EngineRoot=$env:UE_59_ROOT)
$ErrorActionPreference='Stop'
Push-Location "$PSScriptRoot/.."
try {
    $EngineRoot=& "$PSScriptRoot/engine.ps1" -Root $EngineRoot
    python Tools/package.py
    if ($LASTEXITCODE) { throw 'Could not assemble the source archives.' }
    $Version=(Get-Content -Raw Plugins/OpenWater/OpenWater.uplugin | ConvertFrom-Json).VersionName
    $Archive="build/OpenWater-$Version-plugin.zip"
    $Check="$PWD\build\plugin-check-$([DateTime]::UtcNow.Ticks)"
    New-Item -ItemType Directory -Path $Check | Out-Null
    Expand-Archive -LiteralPath $Archive -DestinationPath "$Check\Source"
    $Output="$Check\Packaged"
    $Log="$Check\build.log"
    . "$PSScriptRoot/windows_paths.ps1"
    Invoke-WaterLabBuildPaths -EngineRoot $EngineRoot -ProjectRoot $Check -Command {
        param($UE,$Lab)
        & "$UE\Engine\Build\BatchFiles\RunUAT.bat" BuildPlugin "-Plugin=$Lab\Source\OpenWater\OpenWater.uplugin" "-Package=$Lab\Packaged" -TargetPlatforms=Win64 -StrictIncludes -NoP4 -utf8output > $Log 2>&1
        if ($LASTEXITCODE) { throw "Isolated plugin build failed. Check $Log" }
    }
    foreach ($File in 'OpenWater.uplugin','Binaries/Win64/UnrealEditor-OpenWater.dll',
                      'Content/Materials/M_OpenWaterSheet.uasset','Content/Materials/M_OpenWaterSpray.uasset',
                      'Source/OpenWater/Public/OpenWaterWake.h','Source/OpenWater/Public/OpenWaterTypes.h',
                      'Content/Materials/M_OpenWaterWakeSpray.uasset','Content/Materials/M_OpenWaterUnderwater.uasset',
                      'Content/Materials/M_OpenWaterSubmerged.uasset','Shaders/OpenWaterDepth.usf',
                      'Content/Materials/M_OpenWaterSides.uasset', 'Content/Materials/M_OpenWaterBreakers.uasset','Shaders/OpenWaterBreakers.usf',
                      'Source/OpenWater/Public/OpenWaterBreakers.h','Source/OpenWater/Public/OpenWaterTrace.h',
                      'Shaders/OpenWaterTrace.usf','Shaders/OpenWaterCell.ush',
                      'Content/Materials/M_OpenWaterPortable.uasset',
                      'Content/Materials/M_OpenWaterPreview.uasset','Content/Materials/RT_Field.uasset',
                      'Content/Materials/M_OpenWater.uasset','Shaders/OpenWater.usf',
                      'Shaders/OpenWaterCausticPattern.ush',
                      'Shaders/OpenWaterWindTest.usf','Shaders/OpenWaterLight.usf','Shaders/OpenWaterWind.ush','Shaders/OpenWaterRipples.ush') {
        if (!(Test-Path -LiteralPath "$Output/$File" -PathType Leaf)) { throw "Missing $File in $Output" }
    }
    Copy-Item -LiteralPath "$Check\Source\OpenWater\LICENSE" -Destination "$Output\LICENSE"
    python Tools/package_windows.py editor $Output
    if ($LASTEXITCODE) { throw 'Win64 editor package check failed.' }
    Write-Output "Verified isolated OpenWater $Version Win64 plugin"
} finally { Pop-Location }
