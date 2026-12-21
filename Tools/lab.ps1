[CmdletBinding()]
param(
    [ValidateSet('Play','Editor','Test','Build','Capture','MCP','Server')]
    [string]$Action='Play',
    [string]$EngineRoot=$env:UE_59_ROOT,
    [ValidateRange(0,6)][int]$Scene=2,
    [switch]$GPU,
    [switch]$SM5,
    [switch]$Vulkan,
    [switch]$RayTracing,
    [switch]$MobilePreview,
    [switch]$Shipping,
    [switch]$SkipBuild
)
$ErrorActionPreference='Stop'
Push-Location "$PSScriptRoot/.."
try {
    if ($Shipping -and ($Action -ne 'Build' -or $SkipBuild)) {
        throw 'Shipping requires the Build action.'
    }
    if ($Action -eq 'Server' -and ($GPU -or $SM5 -or $Vulkan -or $RayTracing -or $MobilePreview)) {
        throw 'The Server regression uses CPU water without a rendering device.'
    }
    if ($RayTracing -and ($SM5 -or $MobilePreview -or $Vulkan -or $Action -notin 'Editor','Test','MCP')) {
        throw 'RayTracing uses D3D12 SM6 in Editor, Test or MCP.'
    }
    if ($Vulkan -and ($SM5 -or $MobilePreview -or $Action -ne 'Test')) {
        throw 'Vulkan uses SM6 in Test. Omit SM5 and MobilePreview.'
    }
    if ($MobilePreview -and ($SM5 -or $Action -notin 'Play','Capture')) {
        throw 'MobilePreview uses D3D11 ES3.1 with Play or Capture. Omit SM5.'
    }
    $EngineRoot=& "$PSScriptRoot/engine.ps1" -Root $EngineRoot
    $Engine="$EngineRoot\Engine"
    $Project="$PWD\WaterLab.uproject"
    $Editor="$Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
    New-Item -ItemType Directory -Force build | Out-Null
    if (!$SkipBuild) {
        $Targets=@('WaterLabEditor')
        if ($Action -in 'Build','Test') { $Targets+='WaterLab' }
        . "$PSScriptRoot/windows_paths.ps1"
        Invoke-WaterLabBuildPaths $EngineRoot {
            param($UE,$Lab)
            foreach ($Target in $Targets) {
                $Config=if ($Shipping -and $Target -eq 'WaterLab') { 'Shipping' } else { 'Development' }
                & "$UE\Engine\Build\BatchFiles\Build.bat" $Target Win64 $Config "-Project=$Lab\WaterLab.uproject" -WaitMutex -MaxParallelActions=6
                if ($LASTEXITCODE) { throw "Build failed for $Target" }
            }
        }
        $Check=@('Binaries/Win64/UnrealEditor-WaterLab.dll',
                 'Plugins/OpenWater/Binaries/Win64/UnrealEditor-OpenWater.dll',
                 'Plugins/OpenWaterAgents/Binaries/Win64/UnrealEditor-OpenWaterAgents.dll')
        if ($Shipping) { $Check+='Binaries/Win64/WaterLab-Win64-Shipping.exe' }
        elseif ('WaterLab' -in $Targets) { $Check+='Binaries/Win64/WaterLab.exe' }
        python Tools/release_check.py @Check --unreal-pak "$Engine\Binaries\Win64\UnrealPak.exe"
        if ($LASTEXITCODE) { throw 'Win64 executable or plugin privacy check failed.' }
    }
    $Options=@($Project,'-NoSplash','-NoP4','-NoLiveCoding')
    . "$PSScriptRoot/render_checks.ps1"
    $RayArgs=@()
    if ($RayTracing) {
        $RayArgs=Get-WaterLabRayArguments
        $Options+=$RayArgs
        if ($Action -eq 'Test') { $Options+='-WaterRequireRays' }
    }
    if ($Vulkan) { $Options+=Get-WaterLabVulkanArguments }
    if ($SM5) { $Options+=@('-d3d11','-sm5') }
    if ($MobilePreview) { $Options+=@('-d3d11','-FeatureLevelES31') }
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
        python Tools/mcp_smoke.py $Editor $Project @RayArgs
        if ($LASTEXITCODE) { throw 'MCP integration failed' }
        return
    }
    if ($Action -eq 'Capture') {
        $Start=[DateTime]::UtcNow
        $Options+=@('-ForceRes','-ini:Engine:[DevOptions.Shaders]:bAllowAsynchronousShaderCompiling=False')
        & $Editor @Options @SceneOptions -WaterCapture -UseFixedTimeStep -FPS=30 > build/capture.log 2>&1
        if ($LASTEXITCODE -or (Get-Item Saved/Lab.png).LastWriteTimeUtc -lt $Start) { throw 'See build/capture.log' }
        if ($MobilePreview) {
            $Trace=Get-Content build/capture.log -Raw
            if ($Trace -notmatch 'RHI D3D11 with Feature Level ES3_1 is supported and will be used' -or
                $Trace -notmatch 'WaterLab: Lab (\w+) 32x24 gpu=0 resident=0 seconds=([0-9.]+) litres=([0-9.]+) error=([-0-9.]+) broken=([01])') {
                throw 'Missing ES3.1 or CPU fallback in build/capture.log'
            }
            $ExpectedScene=@('Sink','Drain','Breach','Beach','River','Lake','Dam')[$Scene]
            if ($Matches[1] -ne $ExpectedScene -or [double]$Matches[2] -lt .8 -or [double]$Matches[3] -le 0 -or
                [Math]::Abs([double]$Matches[4]) -gt [double]$Matches[3]*.00002 -or
                ($Scene -eq 2 -and $Matches[5] -ne '1')) { throw "Unexpected simulation result $($Matches[0])" }
            Write-Output $Matches[0]
        }
        # A cold shader cache can produce a correctly sized image with only the HUD.
        Add-Type -AssemblyName System.Drawing
        $Frame=[System.Drawing.Bitmap]::new("$PWD/Saved/Lab.png")
        try {
            $Lit=0
            foreach ($U in 0..19) { foreach ($V in 0..11) {
                if ($Frame.GetPixel(260+40*$U,190+30*$V).GetBrightness() -gt .075) { ++$Lit }
            } }
            if ($Frame.Width -ne 1280 -or $Frame.Height -ne 720 -or $Lit -lt 100) { throw 'Incomplete WaterLab view' }
        } finally { $Frame.Dispose() }
        Get-Item Saved/Lab.png
        return
    }
    $Report="$PWD\build\report-$([DateTime]::UtcNow.Ticks)"
    if ($Action -eq 'Server') {
        $Log='build/server.log'
        $Options+=@('/Engine/Maps/Entry','-server','-nullrhi','-MULTIHOME=127.0.0.1','-port=0',
                    '-ExecCmds=Automation RunTests OpenWater.Server.')
    } else {
        $Log='build/automation.log'
        $Options+=@('-rhivalidation','-ExecCmds=Automation RunTests OpenWater.')
    }
    & $Editor @Options '-TestExit=Automation Test Queue Empty' "-ReportExportPath=$Report" > $Log 2>&1
    if ($LASTEXITCODE -or !(Test-Path "$Report\index.json")) { throw "See $Log" }
    $Results=Get-Content "$Report\index.json" -Raw | ConvertFrom-Json
    $Results.tests | Select-Object fullTestPath,state
    if ($Action -eq 'Server') {
        $Passed=($Results.tests | Where-Object state -eq 'Success').fullTestPath
        if ($Results.failed -or $Results.notRun -or $Passed -notcontains 'OpenWater.Server.Breach' -or
            $Passed -notcontains 'OpenWater.Server.Channel') {
            throw "Missing or failed server regression in $Report. See $Log"
        }
        return
    }
    # Readback usage and barrier errors can be logged even if Unreal exits successfully.
    Assert-WaterLabBackend -Log $Log -Vulkan:$Vulkan -SM5:$SM5
    $RequiredTests=@(
        'OpenWater.GPU.Caustics', 'OpenWater.GPU.Parity', 'OpenWater.GPU.Ledger', 'OpenWater.GPU.GridSize', 'OpenWater.GPU.Rainfall',
        'OpenWater.GPU.Motion', 'OpenWater.GPU.Ocean', 'OpenWater.GPU.Outlet',
        'OpenWater.GPU.Pour', 'OpenWater.GPU.Breakers', 'OpenWater.GPU.BreakerDraw',
        'OpenWater.GPU.Swash', 'OpenWater.GPU.SurfaceReconstruction', 'OpenWater.GPU.Wake',
        'OpenWater.GPU.Resident', 'OpenWater.GPU.Probes', 'OpenWater.GPU.Traces',
        'OpenWater.GPU.SurfaceImpulse', 'OpenWater.GPU.Wind', 'OpenWater.GPU.PortableLight',
        'OpenWater.Editor.Traces', 'OpenWater.Editor.Tools', 'OpenWater.Editor.Portable',
        'OpenWater.Editor.Buoyancy', 'OpenWater.Editor.Layers', 'OpenWater.Editor.Checkpoints',
        'OpenWater.Editor.SubmergedMeshes', 'OpenWater.Editor.RaySurface',
        'OpenWater.Simulation.Conservation', 'OpenWater.Simulation.SprayAnchors', 'OpenWater.Simulation.TankSides',
        'OpenWater.Simulation.PortableOpticsFrame', 'OpenWater.Simulation.MobileGridOrder', 'OpenWater.Simulation.PortableBreakerFrame'
    )
    foreach ($Required in $RequiredTests) {
        if (!($Results.tests | Where-Object { $_.fullTestPath -eq $Required -and $_.state -eq 'Success' })) {
            throw "Missing or failed $Required in $Report"
        }
    }
    if (!(Select-String -Quiet -Path build/automation.log -Pattern 'Projected light mean=') -or
        !(Select-String -Quiet -Path build/automation.log -Pattern 'Crest foam') -or
        !(Select-String -Quiet -Path build/automation.log -Pattern 'Wake oblique frame 45') -or
        !(Select-String -Quiet -Path build/automation.log -Pattern 'Ocean river relative depth L1') -or
        !(Select-String -Quiet -Path build/automation.log -Pattern 'Tank balance=1') -or
        !(Select-String -Quiet -Path build/automation.log -Pattern 'Ledger 150 s') -or
        !(Select-String -Quiet -Path build/automation.log -Pattern 'Pour falls relative depth L1') -or
        !(Select-String -Quiet -Path build/automation.log -Pattern 'Resident dam relative depth L1') -or $Results.failed -or $Results.notRun -or !(Select-String -Quiet -Path build/automation.log -Pattern 'dam max cell L1 difference')) {
        throw "Incomplete regression suite in $Report"
    }
} finally { Pop-Location }
