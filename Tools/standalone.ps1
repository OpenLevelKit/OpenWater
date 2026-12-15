[CmdletBinding()]
param([string]$EngineRoot=$env:UE_59_ROOT, [switch]$SkipBuild, [switch]$Shipping)
$ErrorActionPreference='Stop'
Push-Location "$PSScriptRoot/.."
try {
    $EngineRoot=& "$PSScriptRoot/engine.ps1" -Root $EngineRoot
    if (!$SkipBuild) { & ./Tools/lab.ps1 Build -EngineRoot $EngineRoot -Shipping:$Shipping }
    . "$PSScriptRoot/render_checks.ps1"
    . "$PSScriptRoot/windows_paths.ps1"
    New-Item -ItemType Directory -Force build/Creek,build/Shore,build/Falls,build/Inlet,build/Survey | Out-Null
    $Config=if ($Shipping) { 'Shipping' } else { 'Development' }
    $Stage=if ($Shipping) { 'Saved\Shipping' } else { 'Saved\StagedBuilds' }
    Invoke-WaterLabBuildPaths $EngineRoot {
        param($UE,$Lab)
        & "$UE\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$Lab\WaterLab.uproject" -NoP4 -NoCompileEditor -SkipBuild -platform=Win64 "-clientconfig=$Config" -cook "-map=/Engine/Maps/Entry" -stage "-stagingdirectory=$Lab\$Stage" -pak -iostore -package -NoDebugInfo -unattended -utf8output > build/cook.log 2>&1
        if ($LASTEXITCODE) { throw 'See build/cook.log' }
    }
    $Root="$PWD\$Stage\Windows"
    $UnrealPak="$EngineRoot\Engine\Binaries\Win64\UnrealPak.exe"
    Copy-Item -LiteralPath LICENSE "$Root\OpenWater-LICENSE.txt"
    $Common=@('-WaterCapture','-Windowed','-ForceRes','-ResX=1920','-ResY=1080','-RenderOffscreen',
              '-unattended','-NoCrashDialog','-nosound','-UseFixedTimeStep','-FPS=30')
    if ($Shipping) {
        python Tools/package_windows.py shipping $Root --unreal-pak $UnrealPak
        if ($LASTEXITCODE) { throw 'Win64 Shipping archive rejected.' }
        # Keep even the first launch's settings and screenshots outside the stage.
        . "$PSScriptRoot/verification.ps1"
        Invoke-WaterLabVerification -Purpose Shipping -Command {
            param($UserDir)
            $Options=$Common+@('-WaterShowcase',('-UserDir="'+$UserDir+'"'))
            Invoke-WaterLabStaged -Root $Root -Options $Options -Log "$UserDir\player.log"
            $Frame=Get-Item -LiteralPath "$UserDir\Saved\Creek.png"
            if ($Frame.Length -lt 102400) { throw 'Incomplete Win64 Shipping capture.' }
            Copy-Item -LiteralPath $Frame.FullName 'build/Creek/Shipping.png'
        }
        Write-Output 'Verified Shipping launch and Forest Creek capture'
        return
    }
    # Inspect the clean stage before the player writes captures, settings and saves.
    python Tools/release_check.py $Root --unreal-pak $UnrealPak
    if ($LASTEXITCODE) { throw 'Win64 Development stage rejected.' }
    foreach ($Test in 'Creek','Portable','Tank','Outlet','Shore','Sunset','Falls','Inlet','Survey','Dive') {
        $Scene=if ($Test -in 'Sunset','Dive') {'Shore'} elseif ($Test -in 'Portable','Tank','Outlet') {'Creek'} else {$Test}
        $Log="$PWD\build\cooked-$Test.log"
        $Options=$Common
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
        Invoke-WaterLabStaged -Root $Root -Options $Options -Log $Log
        $Capture=Get-Item -LiteralPath "$Root\WaterLab\Saved\$Scene.png"
        if ($Capture.LastWriteTimeUtc -lt $Start) { throw "Check $Log" }
        Assert-WaterLabRender @Checks
        Copy-Item -LiteralPath $Capture.FullName "build/$Scene/$Name.png"
        Write-Output "Verified cooked $Test"
    }
    Get-Item -LiteralPath "$Root\WaterLab.exe"
} finally { Pop-Location }
