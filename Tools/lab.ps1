[CmdletBinding()]
param(
    [ValidateSet('Play','Editor','Test','Build','Capture','MCP')]
    [string]$Action='Play',
    [string]$EngineRoot=$env:UE_59_ROOT,
    [ValidateRange(0,6)][int]$Scene=2,
    [switch]$GPU,
    [switch]$SM5,
    [switch]$SkipBuild
)
$ErrorActionPreference='Stop'
Push-Location "$PSScriptRoot/.."
try {
    if (!$EngineRoot) {
        $EngineRoot=(Get-ItemProperty 'HKCU:\Software\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue).'5.9'
    }
    if (!$EngineRoot) { $EngineRoot="$env:ProgramFiles\Epic Games\UE_5.9" }
    $Engine="$EngineRoot\Engine"
    $Project="$PWD\WaterLab.uproject"
    $Editor="$Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
    if (!(Test-Path -LiteralPath $Editor)) { throw 'Set UE_59_ROOT to your UE_5.9 folder.' }
    New-Item -ItemType Directory -Force build | Out-Null
    if (!$SkipBuild) {
        $Targets=@('WaterLabEditor')
        if ($Action -in 'Build','Test') { $Targets+='WaterLab' }
        foreach ($Target in $Targets) {
            & "$Engine\Build\BatchFiles\Build.bat" $Target Win64 Development "-Project=$Project" -WaitMutex -MaxParallelActions=6
            if ($LASTEXITCODE) { throw "Build failed for $Target" }
        }
    }
    $Options=@($Project,'-NoSplash','-NoP4','-NoLiveCoding')
    if ($SM5) { $Options+=@('-d3d11','-sm5') }
    $SceneOptions=@('-game',"-WaterScene=$Scene",'-Windowed','-ResX=1280','-ResY=720')
    if ($GPU) { $SceneOptions+='-WaterGPU' }
    if ($Action -eq 'Build') { return }
    if ($Action -in 'Editor','Play') {
        if ($Action -eq 'Play') { $Options+=$SceneOptions }
        & "$Engine\Binaries\Win64\UnrealEditor.exe" @Options
        return
    }
    $Options+=@('-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False','-unattended','-NoCrashDialog','-RenderOffscreen','-nosound','-stdout','-FullStdOutLogOutput')
    if ($Action -eq 'MCP') {
        if ($SM5) { throw 'The MCP smoke test uses the project default RHI.' }
        python Tools/mcp_smoke.py $Editor $Project
        if ($LASTEXITCODE) { throw 'MCP integration failed' }
        return
    }
    if ($Action -eq 'Capture') {
        $Start=[DateTime]::UtcNow
        & $Editor @Options @SceneOptions -WaterCapture -UseFixedTimeStep -FPS=30 > build/capture.log 2>&1
        if ($LASTEXITCODE -or (Get-Item Saved/Lab.png).LastWriteTimeUtc -lt $Start) { throw 'See build/capture.log' }
        Get-Item Saved/Lab.png
        return
    }
    $Report="$PWD\build\report-$([DateTime]::UtcNow.Ticks)"
    & $Editor @Options '-ExecCmds=Automation RunTests OpenWater.' '-TestExit=Automation Test Queue Empty' "-ReportExportPath=$Report" > build/automation.log 2>&1
    if ($LASTEXITCODE -or !(Test-Path "$Report\index.json")) { throw 'See build/automation.log' }
    if ($SM5 -and !(Select-String -Quiet -Path build/automation.log -Pattern 'RHI D3D11 with Feature Level SM5')) {
        throw 'D3D11 SM5 verification failed. Check build/automation.log.'
    }
    $Results=Get-Content "$Report\index.json" -Raw | ConvertFrom-Json
    $Results.tests | Select-Object fullTestPath,state
    foreach ($Required in 'OpenWater.GPU.Parity','OpenWater.GPU.Swash','OpenWater.GPU.Resident','OpenWater.GPU.Probes','OpenWater.Editor.Tools','OpenWater.Simulation.Conservation') {
        if (!($Results.tests | Where-Object { $_.fullTestPath -eq $Required -and $_.state -eq 'Success' })) {
            throw "Missing or failed $Required in $Report"
        }
    }
    if (!(Select-String -Quiet -Path build/automation.log -Pattern 'Crest foam') -or
        !(Select-String -Quiet -Path build/automation.log -Pattern 'Resident dam relative depth L1') -or $Results.failed -or $Results.notRun -or !(Select-String -Quiet -Path build/automation.log -Pattern 'dam max cell L1 difference')) {
        throw "Incomplete regression suite in $Report"
    }
} finally { Pop-Location }
