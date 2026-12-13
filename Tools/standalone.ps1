[CmdletBinding()]
param([string]$EngineRoot=$env:UE_59_ROOT, [switch]$SkipBuild)
$ErrorActionPreference='Stop'
Push-Location "$PSScriptRoot/.."
try {
    $EngineRoot=& "$PSScriptRoot/engine.ps1" -Root $EngineRoot
    if (!$SkipBuild) { & ./Tools/lab.ps1 Build -EngineRoot $EngineRoot }
    . "$PSScriptRoot/render_checks.ps1"
    New-Item -ItemType Directory -Force build/Creek,build/Shore | Out-Null
    & "$EngineRoot\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$PWD\WaterLab.uproject" -NoP4 -NoCompileEditor -SkipBuild -platform=Win64 -clientconfig=Development -cook "-map=/Engine/Maps/Entry" -stage -pak -iostore -package -NoDebugInfo -unattended -utf8output > build/cook.log 2>&1
    if ($LASTEXITCODE) { throw 'See build/cook.log' }
    $Root="$PWD\Saved\StagedBuilds\Windows"
    $Common=@('-WaterCapture','-Windowed','-ForceRes','-ResX=1920','-ResY=1080','-RenderOffscreen',
              '-unattended','-NoCrashDialog','-nosound','-UseFixedTimeStep','-FPS=30')
    foreach ($Test in 'Creek','Shore','Sunset') {
        $Scene=if ($Test -eq 'Creek') {'Creek'} else {'Shore'}
        $Log="$PWD\build\cooked-$Test.log"
        $Options=$Common+@("-AbsLog=""$Log""")
        $Name='Packaged'
        if ($Scene -eq 'Creek') { $Options+='-WaterShowcase' } else { $Options+='-WaterShore' }
        if ($Test -eq 'Sunset') {
            $Options+='-WaterSunset'
            $Name+='Sunset'
        }
        $Start=[DateTime]::UtcNow
        $Run=Start-Process -FilePath "$Root\WaterLab.exe" -ArgumentList $Options -WindowStyle Hidden -WorkingDirectory $Root -PassThru
        if (!$Run.WaitForExit(180000)) { throw "Capture timeout for $($Run.Id)" }
        $Capture=Get-Item -LiteralPath "$Root\WaterLab\Saved\$Scene.png"
        if ($Run.ExitCode -or $Capture.LastWriteTimeUtc -lt $Start) { throw "Check $Log" }
        Assert-WaterLabRender -Log $Log -Scene $Scene -Sunset:($Test -eq 'Sunset')
        Copy-Item -LiteralPath $Capture.FullName "build/$Scene/$Name.png"
        Write-Output "Verified cooked $Test"
    }
    Copy-Item -LiteralPath LICENSE "$Root\OpenWater-LICENSE.txt"
    Get-Item -LiteralPath "$Root\WaterLab.exe"
} finally { Pop-Location }
