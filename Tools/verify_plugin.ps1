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
    . "$PSScriptRoot/verification.ps1"
    Invoke-WaterLabVerification -Purpose Plugin -Command {
        param($Check)
        Expand-Archive -LiteralPath $Archive -DestinationPath "$Check\Source"
        $Output="$Check\Packaged"
        $Log="$Check\build.log"
        . "$PSScriptRoot/windows_paths.ps1"
        Invoke-WaterLabBuildPaths -EngineRoot $EngineRoot -ProjectRoot $Check -Command {
            param($UE,$Lab)
            & "$UE\Engine\Build\BatchFiles\RunUAT.bat" BuildPlugin "-Plugin=$Lab\Source\OpenWater\OpenWater.uplugin" "-Package=$Lab\Packaged" -TargetPlatforms=Win64 -StrictIncludes -NoP4 -utf8output > $Log 2>&1
            if ($LASTEXITCODE) { throw 'Isolated plugin build failed.' }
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

        # A fresh content-only project must load the exact editor ZIP without any
        # of the original build tree, local symbols or intermediate files.
        $Trial="$Check\Trial"
        New-Item -ItemType Directory -Path "$Trial\Content","$Trial\Plugins" | Out-Null
        $Project="$Trial\WaterTest.uproject"
        '{"FileVersion":3,"EngineAssociation":"5.9","Plugins":[{"Name":"OpenWater","Enabled":true},{"Name":"PythonScriptPlugin","Enabled":true}]}' |
            Set-Content -LiteralPath $Project -Encoding ascii
        Expand-Archive -LiteralPath "build/OpenWater-$Version-Win64-Editor.zip" -DestinationPath "$Trial\Plugins"
        $Probe="$Check\probe.log"
        & "$EngineRoot\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" $Project -run=pythonscript "-script=$PWD\Tests\probe_plugin.py" -nullrhi -unattended -NoCrashDialog -nosound -nop4 -stdout -FullStdOutLogOutput > $Probe 2>&1
        if ($LASTEXITCODE -or !(Select-String -LiteralPath $Probe -Quiet 'OpenWater packaged plugin probe passed')) {
            throw 'Win64 editor archive failed to load in the isolated project.'
        }
        python Tools/package_windows.py confirm-editor $Check
        if ($LASTEXITCODE) { throw 'Could not match the tested plugin to the editor ZIP.' }
    }
    Write-Output "Verified isolated OpenWater $Version Win64 plugin and material"
} finally { Pop-Location }
