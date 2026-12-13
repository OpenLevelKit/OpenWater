[CmdletBinding()]
param([string]$EngineRoot=$env:UE_59_ROOT, [switch]$SkipBuild)
$ErrorActionPreference='Stop'
Push-Location "$PSScriptRoot/.."
try {
    if (!$EngineRoot) {
        $EngineRoot=(Get-ItemProperty 'HKCU:\Software\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue).'5.9'
    }
    if (!$EngineRoot) { $EngineRoot="$env:ProgramFiles\Epic Games\UE_5.9" }
    if (!$SkipBuild) { & ./Tools/lab.ps1 Build -EngineRoot $EngineRoot }
    New-Item -ItemType Directory -Force build/Creek | Out-Null
    & "$EngineRoot\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun "-project=$PWD\WaterLab.uproject" -NoP4 -NoCompileEditor -SkipBuild -platform=Win64 -clientconfig=Development -cook "-map=/Engine/Maps/Entry" -stage -pak -iostore -package -NoDebugInfo -unattended -utf8output > build/cook.log 2>&1
    if ($LASTEXITCODE) { throw 'See build/cook.log' }
    $Root="$PWD\Saved\StagedBuilds\Windows"
    $Start=[DateTime]::UtcNow
    $Run=Start-Process -FilePath "$Root\WaterLab.exe" -ArgumentList @('-WaterShowcase','-WaterCapture','-Windowed','-ResX=1920','-ResY=1080','-RenderOffscreen','-unattended','-NoCrashDialog','-nosound','-UseFixedTimeStep','-FPS=30',"-AbsLog=""$PWD\build\cooked.log""") -WindowStyle Hidden -WorkingDirectory $Root -PassThru
    if (!$Run.WaitForExit(180000)) {throw "Capture timeout for $($Run.Id)"}
    $Trace=Get-Content -LiteralPath build/cooked.log -Raw
    $Capture=Get-Item -LiteralPath "$Root\WaterLab\Saved\Creek.png"
    if ($Run.ExitCode -or $Capture.LastWriteTimeUtc -lt $Start -or !$Trace.Contains("WaterLab: Nanite proxies 369/369, resident=1") -or
        $Trace -match 'LogTemp: Error:|Failed to compile Material|Assertion failed|Ensure condition failed') { throw 'Check build/cooked.log' }
    Copy-Item -LiteralPath $Capture.FullName build/Creek/Packaged.png
    Copy-Item -LiteralPath LICENSE "$Root\OpenWater-LICENSE.txt"
    Get-Item -LiteralPath "$Root\WaterLab.exe"
} finally { Pop-Location }
