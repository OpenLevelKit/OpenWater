param([string]$EngineRoot=$env:UE_59_ROOT, [switch]$SkipBuild)
$ErrorActionPreference='Stop'
Push-Location "$PSScriptRoot/.."
try {
    if (!$EngineRoot) {
        $EngineRoot=(Get-ItemProperty 'HKCU:\Software\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue).'5.9'
    }
    if (!$EngineRoot) { $EngineRoot="$env:ProgramFiles\Epic Games\UE_5.9" }
    if (!$SkipBuild) { & ./Tools/lab.ps1 Build -EngineRoot $EngineRoot }
    New-Item -ItemType Directory -Force Saved/Film,build | Out-Null
    $Start=[DateTime]::UtcNow
    & "$EngineRoot\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$PWD\WaterLab.uproject" -game '-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False' -NoLiveCoding -RenderOffscreen -Windowed -ResX=1280 -ResY=720 -unattended -NoCrashDialog -nosound -WaterFilm -UseFixedTimeStep -FPS=30 -stdout -FullStdOutLogOutput > build/film.log 2>&1
    if ($LASTEXITCODE -or @(Get-ChildItem Saved/Film -Filter 'Frame????.png' | Where-Object LastWriteTimeUtc -ge $Start).Count -ne 630) {
        throw 'Expected 630 frames. Check build/film.log'
    }
    ffmpeg -v error -y -framerate 30 -i Saved/Film/Frame%04d.png -frames:v 630 -c:v libx264 -threads 6 -crf 17 -preset fast -pix_fmt yuv420p -movflags +faststart build/WaterLab.mp4
    if ($LASTEXITCODE) { throw 'ffmpeg failed' }
    Get-Item build/WaterLab.mp4
} finally { Pop-Location }
