[CmdletBinding()]
param([string]$EngineRoot=$env:UE_59_ROOT, [switch]$SkipBuild)
$ErrorActionPreference='Stop'
Push-Location "$PSScriptRoot/.."
try {
    $EngineRoot=& "$PSScriptRoot/engine.ps1" -Root $EngineRoot
    if (!$SkipBuild) { & ./Tools/lab.ps1 Build -EngineRoot $EngineRoot }
    . "$PSScriptRoot/render_checks.ps1"
    New-Item -ItemType Directory -Force build/Creek,build/Shore,build/Falls,build/Inlet,build/Survey | Out-Null
    & "$EngineRoot\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$PWD\WaterLab.uproject" -NoP4 -NoCompileEditor -SkipBuild -platform=Win64 -clientconfig=Development -cook "-map=/Engine/Maps/Entry" -stage -pak -iostore -package -NoDebugInfo -unattended -utf8output > build/cook.log 2>&1
    if ($LASTEXITCODE) { throw 'See build/cook.log' }
    $Root="$PWD\Saved\StagedBuilds\Windows"
    $Common=@('-WaterCapture','-Windowed','-ForceRes','-ResX=1920','-ResY=1080','-RenderOffscreen',
              '-unattended','-NoCrashDialog','-nosound','-UseFixedTimeStep','-FPS=30')
    foreach ($Test in 'Creek','Portable','Tank','Outlet','Shore','Sunset','Falls','Inlet','Survey','Dive') {
        $Scene=if ($Test -in 'Sunset','Dive') {'Shore'} elseif ($Test -in 'Portable','Tank','Outlet') {'Creek'} else {$Test}
        $Log="$PWD\build\cooked-$Test.log"
        $Options=$Common+@("-AbsLog=""$Log""")
        $Name='Packaged'
        $Options+=if ($Scene -eq 'Creek') { '-WaterShowcase' } else { "-Water$Scene" }
        if ($Test -eq 'Sunset') {
            $Options+='-WaterSunset'
            $Name+='Sunset'
        }
        $Checks=@{Scene=$Scene; Log=$Log; Sunset=($Test -eq 'Sunset')}
        if ($Test -eq 'Portable') {
            $Options+='-WaterPortable'
            $Checks.Portable=$true
            $Name+='Portable'
        }
        if ($Test -in 'Tank','Outlet') {
            $Options+=@('-WaterTank','-WaterCamera=1')
            if ($Test -eq 'Outlet') { $Options+=@('-WaterOutlet','-WaterFrame=480') }
            $Checks[$Test]=$true
            $Checks.FixedView=$true
            $Name+=$Test
        }
        if ($Scene -eq 'Inlet') { $Checks.Waves='Gentle' }
        if ($Scene -eq 'Survey') { $Checks.Waves='Off' }
        if ($Test -eq 'Dive') {
            $Options+=@('-WaterDive','-WaterDiveZ=-65')
            $Checks.DiveHeight=-65
            $Name+='Dive'
        }
        $Start=[DateTime]::UtcNow
        $Run=Start-Process -FilePath "$Root\WaterLab.exe" -ArgumentList $Options -WindowStyle Hidden -WorkingDirectory $Root -PassThru
        if (!$Run.WaitForExit(180000)) { throw "Capture timeout for $($Run.Id)" }
        $Capture=Get-Item -LiteralPath "$Root\WaterLab\Saved\$Scene.png"
        if ($Run.ExitCode -or $Capture.LastWriteTimeUtc -lt $Start) { throw "Check $Log" }
        Assert-WaterLabRender @Checks
        Copy-Item -LiteralPath $Capture.FullName "build/$Scene/$Name.png"
        Write-Output "Verified cooked $Test"
    }
    Copy-Item -LiteralPath LICENSE "$Root\OpenWater-LICENSE.txt"
    Get-Item -LiteralPath "$Root\WaterLab.exe"
} finally { Pop-Location }
