[CmdletBinding()]
param(
    [ValidateSet('Play','Compare','Reel','Capture','Profile','Effects','Swash','Delivery','Dive','Exchange','Wake','Buoyancy','Precision','Pick','Breakers','Transmission','Slosh','Drain')][string]$Action='Play',
    [ValidateSet('Creek','Shore','Falls','Inlet','Survey')][string]$Scene='Creek',
    [ValidateSet('Rolling','Oblique','Gentle','Short','Off')][string]$Waves='Rolling',
    [ValidateSet('FirstOrder','Limited')][string]$Solver,
    [switch]$Sunset,
    [switch]$Underwater,
    [ValidateRange(-75,120)][int]$EyeCM=0,
    [switch]$NoView,
    [switch]$NoBed,
    [switch]$HideSurface,
    [switch]$BedNormals,
    [switch]$NoLoad,
    [switch]$NoSpray,
    [switch]$Buoy,
    [switch]$Tank,
    [switch]$NoSlosh,
    [switch]$Outlet,
    [switch]$ValveClosed,
    [switch]$Breakers,
    [switch]$HideBreakers,
    [switch]$HideFoam,
    [ValidateSet('Layer','Solid','Standard','Empty','Restored','Replaced','PosedLayer','PosedSolid','Faint')][string]$LayerMode,
    [switch]$Record,
    [switch]$Vulkan,
    [ValidateSet('Separate','Instanced')][string]$Stereo,
    [switch]$RayTracing,
    [ValidateRange(1,4096)][int]$PathSamples,
    [switch]$FlatControl,
    [switch]$RawPath,
    [switch]$Caustics,
    [ValidateRange(0,500)][int]$Rain=0,
    [switch]$Portable,
    [switch]$NoShallows,
    [switch]$MobilePreview,
    [switch]$MobileDistortion,
    [ValidateSet('DeferredFallback','Deferred','Forward')][string]$MobilePath='DeferredFallback',
    [ValidateSet(100,200)][int]$TsrHistory,
    [ValidateRange(25,100)][int]$InputPercent,
    [ValidateSet(720,1080,1440,2160)][int]$Height=1080,
    [ValidateRange(90,3600)][int]$Frame,
    [ValidateRange(0,479)][int]$FilmFrame,
    [ValidateRange(0,479)][int[]]$SampleFrames,
    [ValidateRange(2,480)][int]$ClipFrames,
    [string]$EngineRoot=$env:UE_59_ROOT,
    [ValidateRange(0,3)][int]$Camera=0,
    [ValidateRange(0,2)][int]$Optics=0,
    [ValidateRange(1,100)][int]$Runs=1,
    [ValidateRange(32,1024)][int[]]$Widths=@(64,128,192,256,512),
    [ValidateRange(24,1024)][int]$GridRows,
    [switch]$Packaged,
    [switch]$SkipBuild
)
$ErrorActionPreference='Stop'
Push-Location "$PSScriptRoot/.."
try {
    if ($MobileDistortion -and $MobilePath -eq 'Deferred') { throw 'Full mobile water already refracts. Use MobileDistortion with Forward or DeferredFallback.' }
    if ($MobileDistortion -or $PSBoundParameters.ContainsKey('MobilePath')) { $MobilePreview=$true }
    if ($MobilePreview) {
        $Portable=$true
        # PowerShell's ValidateSet accepts lowercase names. Keep output paths canonical.
        $Paths=($MyInvocation.MyCommand.Parameters['MobilePath'].Attributes |
            Where-Object {$_ -is [System.Management.Automation.ValidateSetAttribute]}).ValidValues
        $MobilePath=$Paths -eq $MobilePath | Select-Object -First 1
    }
    $FilmCamera=$PSBoundParameters.ContainsKey('FilmFrame')
    if ($FilmCamera -and ($Action -ne 'Capture' -or $Frame -or $ClipFrames -or $LayerMode -or
        $PSBoundParameters.ContainsKey('Camera') -or $PSBoundParameters.ContainsKey('EyeCM'))) {
        throw 'FilmFrame selects a still from the moving film. Use Capture without Frame, ClipFrames, Camera, EyeCM or LayerMode.'
    }
    if ($PathSamples) {
        if ($Action -ne 'Capture') { throw 'PathSamples applies to still captures.' }
        $RayTracing=$true
        if ($Underwater) { $NoView=$true } # The path tracer handles transmission itself.
    }
    if ($RawPath -and !$PathSamples) { throw 'RawPath requires PathSamples.' }
    if ($FlatControl -and !$PathSamples) { throw 'FlatControl requires PathSamples.' }
    if ($RayTracing -and ($Portable -or $Vulkan -or $Action -notin 'Play','Capture','Profile','Reel')) {
        throw 'Use RayTracing with D3D12 SM6 for Play, Capture, Profile or Reel.'
    }
    $LayerCases=($MyInvocation.MyCommand.Parameters['LayerMode'].Attributes |
        Where-Object {$_ -is [System.Management.Automation.ValidateSetAttribute]}).ValidValues
    if ($LayerMode) {
        if (!$PSBoundParameters.ContainsKey('Scene')) { $Scene='Shore' }
        if ($Scene -ne 'Shore' -or $Action -notin 'Capture','Profile','Play' -or $Camera -or $Underwater -or $PathSamples) {
            throw 'LayerMode has a fixed camera on Shore for Capture, Profile and Play.'
        }
        $LayerMode=$LayerCases -eq $LayerMode | Select-Object -First 1
    }
    if ($ValveClosed) { $Outlet=$true }
    if ($Outlet -and $NoSlosh) { throw 'NoSlosh requires the moving basin.' }
    if ($NoSlosh -or $Outlet) { $Tank=$true }
    if ($Tank -and ($Scene -ne 'Creek' -or $Action -notin 'Play','Capture','Profile','Reel','Effects' -or
        ($Portable -and $Action -notin 'Play','Capture') -or
        $FlatControl -or $Underwater -or $Sunset -or $PSBoundParameters.ContainsKey('Waves'))) {
        throw 'Tank uses Creek. Portable and MobilePreview support Play and Capture. Use resident water for Profile, Effects and Reel.'
    }
    if ($Record -and $Action -ne 'Buoyancy') { throw 'Use Record with the Buoyancy test.' }
    if ($Solver -and $Action -notin 'Play','Capture','Reel','Profile','Swash') {
        throw 'Solver comparisons use Play, Capture, Reel, Profile or Swash.'
    }
    if ($ClipFrames -and ($Action -ne 'Capture' -or !$Frame -or $PathSamples)) {
        throw 'ClipFrames needs a real-time Capture and a starting Frame.'
    }
    if ($SampleFrames.Count -and $Action -ne 'Reel') { throw 'SampleFrames only applies to Reel.' }
    if ($Portable -and ($Action -notin 'Play','Capture','Effects','Reel','Profile','Delivery','Swash','Exchange','Breakers','Dive','Precision' -or $Vulkan -or
        $Caustics -or $LayerMode)) {
        throw 'Portable and MobilePreview support Play, Capture, Effects, Reel, Delivery, Swash, Exchange, Breakers, Dive, Precision and Profile, without Vulkan, Caustics or LayerMode.'
    }
    if ($Stereo) {
        if ($Action -notin 'Capture','Play','Profile' -or $Portable -or $Vulkan -or $RayTracing -or $Packaged) {
            throw 'Stereo uses the resident desktop D3D12 renderer in Play, Capture or Profile.'
        }
        $Stereo=if ($Stereo -eq 'Instanced') { 'Instanced' } else { 'Separate' }
    }
    if ($InputPercent -and ($Action -notin 'Capture','Play' -or $PathSamples -or $MobilePreview)) {
        throw 'InputPercent selects the desktop real-time input resolution for Capture and Play.'
    }
    if ($BedNormals) {
        if ($Packaged) { throw 'BedNormals uses the editor buffer visualization pass.' }
        $HideSurface=$true
        if ($Underwater) { $NoView=$true }
    }
    if ($HideSurface -and ($MobilePreview -or $PathSamples -or
        ($Action -notin 'Capture','Play' -and !($Action -eq 'Reel' -and $SampleFrames.Count)))) {
        throw 'Use HideSurface or BedNormals with desktop real-time Capture, Play or Reel -SampleFrames.'
    }
    $CaptureRoot='Saved'
    if ($Packaged) {
        $SampleReel=$Action -eq 'Reel' -and $SampleFrames.Count
        if ((!$SampleReel -and $Action -ne 'Capture') -or $Vulkan -or $MobilePreview -or $RayTracing) {
            throw 'Packaged uses the staged Windows D3D12 game with Capture or Reel -SampleFrames.'
        }
        $Stage="$PWD\Saved\StagedBuilds\Windows"
        $CaptureRoot="$Stage/WaterLab/Saved"
    } else {
        $EngineRoot=& "$PSScriptRoot/engine.ps1" -Root $EngineRoot
        if (!$SkipBuild) { & ./Tools/lab.ps1 Build -EngineRoot $EngineRoot }
    }
    $Regression=@{Drain='Creek'; Slosh='Creek'; Swash='Shore'; Breakers='Shore'; Transmission='Shore'; Delivery='Falls'; Dive='Shore'; Precision='Shore'; Pick='Shore'; Exchange='Inlet'; Wake='Survey'; Buoyancy='Survey'}[$Action]
    if ($Regression -and $Caustics) { throw 'Caustics supports Play, Capture, Reel, Compare, Effects and Profile.' }
    if ($Regression -and $Vulkan) { throw 'Vulkan supports Play, Capture, Reel, Compare, Effects and Profile. Use lab.ps1 Test -Vulkan for solver checks.' }
    if ($Regression) {
        $Scene=$Regression
        if ($Camera -or $Optics -or $Frame -or $Sunset -or $PSBoundParameters.ContainsKey('Waves')) { throw "$Action uses a fixed view, wave preset and capture schedule." }
        if ($Action -eq 'Slosh') { $Tank=$true }
        if ($Action -eq 'Drain') { $Tank=$true; $Outlet=$true }
        if ($Action -eq 'Exchange') { $Camera=2 }
        if ($Action -eq 'Breakers') { $Camera=1; $Frame=211 }
    }
    if ($Underwater -and ($Camera -or $Action -notin 'Play','Capture','Profile','Reel')) { throw 'Underwater uses its own camera for Play, Capture, Profile and Reel.' }
    if ($Underwater -and $Action -eq 'Reel' -and (($NoView -and !$SampleFrames.Count) -or $PSBoundParameters.ContainsKey('EyeCM'))) { throw 'The dive film sets its own camera heights. Use SampleFrames for a NoView control.' }
    if (!$Underwater -and ($NoView -or $PSBoundParameters.ContainsKey('EyeCM'))) { throw 'Use Underwater with EyeCM or NoView.' }
    if ($NoBed -and (!$Underwater -or $NoView)) { throw 'Use NoBed with the underwater view enabled.' }
    if ($Action -eq 'Buoyancy') { $Buoy=$true }
    if ($Buoy -and ($Scene -ne 'Survey' -or $Action -notin 'Buoyancy','Play','Capture','Profile','Reel')) {
        throw 'Buoy supports Survey Play, Capture, Profile and Reel, or the Buoyancy test.'
    }
    if ($HideBreakers) { $Breakers=$true }
    if ($HideFoam -and !($Portable -or $MobilePreview)) { throw 'HideFoam needs Portable or a mobile view.' }
    if ($Breakers -and !$PSBoundParameters.ContainsKey('Scene')) { $Scene='Shore' }
    if ($Breakers -and ($Scene -notin 'Shore','Inlet' -or $Action -notin 'Play','Capture','Profile','Reel')) {
        throw 'Breakers use Shore or Inlet with Play, Capture, Profile or Reel.'
    }
    if ($NoLoad -and $NoSpray) { throw 'NoLoad already disables spray.' }
    if (($NoLoad -or $NoSpray) -and ($Scene -ne 'Survey' -or $Action -notin 'Play','Profile','Capture')) { throw 'NoLoad and NoSpray require Survey with Play, Capture or Profile.' }
    $NeedsBeach=$Sunset -or $Underwater -or $PSBoundParameters.ContainsKey('Waves')
    if (!$Regression -and !$PSBoundParameters.ContainsKey('Scene') -and $NeedsBeach) { $Scene='Shore' }
    $Coast=$Scene -in 'Shore','Inlet','Survey'
    if ($NoShallows -and (!$MobilePreview -or !$Coast)) { throw 'NoShallows is a MobilePreview coast control.' }
    if (!$Coast -and $NeedsBeach) { throw 'Sunset, Underwater and Waves require a coast.' }
    $DefaultWaves=if ($Scene -eq 'Inlet') { 'Gentle' } elseif ($Scene -eq 'Survey') { 'Off' } else { 'Rolling' }
    if (!$PSBoundParameters.ContainsKey('Waves')) { $Waves=$DefaultWaves }
    if ($Action -in 'Dive','Precision') { $Waves='Off'; $Frame=180 }
    if ($Action -eq 'Pick') { $Frame=343 }
    if ($Action -eq 'Transmission') { $Frame=343; $Waves='Off' }
    if ($Height -ne 1080 -and $Action -notin 'Profile','Play','Capture' -and !$SampleFrames.Count) {
        throw 'Custom heights need Profile, Capture, Play or Reel with SampleFrames.'
    }
    # Normalize case for log checks and keep custom runs away from reference images.
    $Scene=@('Shore','Creek','Falls','Inlet','Survey') -eq $Scene | Select-Object -First 1
    if ($GridRows -and ($Action -ne 'Profile' -or $Scene -ne 'Creek' -or $Outlet -or $Tank)) {
        throw 'Use GridRows with Profile -Scene Creek.'
    }
    if ($Runs -ne 1 -and $Action -ne 'Profile') { throw 'Runs applies to Profile.' }
    $SizeX=[int]($Height*16/9)
    $Bin="$EngineRoot\Engine\Binaries\Win64"
    $Options=@()
    if (!$Packaged) { $Options+=@("$PWD\WaterLab.uproject","-game","-NoLiveCoding") }
    $Options+=@("-Windowed","-ResX=$SizeX","-ResY=$Height","-WaterShowcase","-WaterCamera=$Camera","-WaterOptics=$Optics")
    . "$PSScriptRoot/render_checks.ps1"
    if ($FilmCamera) {
        # The engine checks the inverse mapping at the actual capture step.
        $Preroll=if ($Scene -in 'Shore','Inlet') { 150 } else { 0 }
        $FilmStep=$Preroll+31+150*[math]::Floor($FilmFrame/120)+($FilmFrame%120)
        $Options+=@('-WaterFilmCamera',"-WaterFrame=$FilmStep")
    }
    if ($TsrHistory) {
        if ($Portable -or $Action -notin 'Play','Profile','Capture') {
            throw 'TsrHistory is for desktop Play, Profile and Capture.'
        }
        $Options+="-ini:Engine:[SystemSettings]:r.TSR.History.ScreenPercentage=$TsrHistory"
    }
    if ($Solver) {
        $Solver=if ($Solver -eq 'Limited') { 'Limited' } else { 'FirstOrder' }
        $Options+=if ($Solver -eq 'Limited') { '-WaterReconstruct' } else { '-WaterFirstOrder' }
    }
    if ($Portable) { $Options+='-WaterPortable' }
    if ($NoShallows) { $Options+='-WaterNoShallows' }
    if ($MobilePreview) { $Options+=Get-WaterLabMobileArguments $MobilePath }
    if ($MobileDistortion) { $Options+='-WaterDistortion' }
    if ($Caustics) { $Options+='-WaterCaustics' }
    if ($Rain) { $Options+="-WaterRain=$Rain" }
    if ($Stereo) {
        $Instanced=$Stereo -eq 'Instanced'
        $Options+=@('-emulatestereo',"-ini:Engine:[/Script/Engine.RendererSettings]:vr.InstancedStereo=$Instanced")
        if ($Action -eq 'Capture') { $Options+='-rhivalidation' }
    }
    if ($Vulkan) { $Options+=Get-WaterLabVulkanArguments }
    if ($RayTracing) {
        $Options+=Get-WaterLabRayArguments -HardwareLumen:(!$PathSamples) -PathTracing:([bool]$PathSamples)
        $Options+='-WaterRays'
        if ($FlatControl) { $Options+='-WaterFlatControl' }
        if ($Action -eq 'Capture' -and (!$PathSamples -or $RawPath)) { $Options+='-rhivalidation' }
        if ($PathSamples) {
            # A reference atmosphere replaces the environment light. Keep
            # the forest and sunset skies in their respective shots.
            $Atmosphere=[int]($Coast -and !$Sunset -and !($FilmCamera -and $FilmStep -gt 450))
            $Options+="-WaterPathSamples=$PathSamples"
            $Options+="-ExecCmds=r.RayTracing.NonBlockingPipelineCreation 0,r.PathTracing.ProgressDisplay 0,r.PathTracing.SamplesPerPixel $PathSamples,r.PathTracing.MaxBounces 5,r.PathTracing.Denoiser $([int](!$RawPath)),r.PathTracing.VisibleLights 2,r.PathTracing.EnableReferenceAtmosphere $Atmosphere"
        }
    }
    $Movie="OpenWater.mp4"
    if ($Tank) {
        $Options+='-WaterTank'
        if ($NoSlosh) { $Options+='-WaterNoSlosh' }
        $Movie="OpenWaterTank.mp4"
        if ($Outlet) { $Options+='-WaterOutlet'; $Movie="OpenWaterOutlet.mp4" }
        if ($ValveClosed) { $Options+='-WaterValveClosed' }
    }
    if ($Coast) {
        $Options+=@("-Water$Scene","-WaterWaves=$Waves")
        if ($Sunset) { $Options+='-WaterSunset' }
        $Movie="OpenWater$Scene.mp4"
        if (!$PSBoundParameters.ContainsKey('Widths')) { $Widths=@(128,192,256,384,512) }
    }
    if ($Scene -eq 'Falls') {
        $Options+='-WaterFalls'
        $Movie="OpenWaterFalls.mp4"
        if (!$PSBoundParameters.ContainsKey('Widths')) { $Widths=@(128,192,288,384,512) }
    }
    if ($Portable -and !$PSBoundParameters.ContainsKey('Widths')) {
        $Widths=if ($Scene -eq 'Creek') { @(64) } else { @(96) }
    }
    if ($Scene -eq 'Survey') {
        if ($Action -eq 'Profile' -and ($Widths | Where-Object { $_ -lt 96 })) { throw 'Survey requires width 96 or higher for four cells across the beam.' }
        if ($Buoy) { $Options+='-WaterBuoy' }
        if ($NoLoad) { $Options+='-WaterNoLoad' }
        if ($NoSpray) { $Options+='-WaterNoSpray' }
    }
    if ($Underwater) {
        $Options+=@('-WaterDive',"-WaterDiveZ=$EyeCM")
        if ($NoView) { $Options+='-WaterNoView' }
        if ($NoBed) { $Options+='-WaterNoBed' }
        $Movie="OpenWaterDive.mp4"
    }
    if ($Breakers -or $Action -eq 'Breakers') { $Options+='-WaterBreakers' }
    if ($HideBreakers) { $Options+='-WaterHideBreakers' }
    if ($LayerMode) { $Options+="-WaterTransmission=$LayerMode" }
    if ($Frame) { $Options+="-WaterFrame=$Frame" }
    if (($FilmCamera -or $Action -eq 'Reel') -and $Scene -eq 'Creek' -and !$Tank) { $Options+='-WaterRipple' }
    $Commands=@()
    if ($InputPercent) { $Commands+="r.ScreenPercentage $InputPercent",'r.DynamicRes.OperationMode 0' }
    if ($HideFoam) { $Commands+='OpenWater.PortableFoam 0' }
    if ($HideSurface) { $Commands+='r.Water.SingleLayer 0' }
    if ($BedNormals) { $Commands+='ShowFlag.VisualizeBuffer 1','r.BufferVisualizationTarget WorldNormal' }
    if ($Commands.Count) {
        $CommandList=$Commands -join ','
        # Start-Process joins ArgumentList before invoking the staged game.
        if ($Packaged) { $CommandList='"'+$CommandList+'"' }
        $Options+="-ExecCmds=$CommandList"
    }
    if ($Action -eq 'Play') {
        & "$Bin\UnrealEditor.exe" @Options
        return
    }
    $OutputDir="build/$Scene"
    if ($Packaged) { $OutputDir+="/Packaged" }
    if ($MobilePreview) {
        $OutputDir+='/MobilePreview'
        if ($MobilePath -ne 'DeferredFallback') { $OutputDir+="/$MobilePath" }
        if ($MobileDistortion) { $OutputDir+='/Distortion' }
    }
    elseif ($Portable) { $OutputDir+='/Portable' }
    if ($Solver) { $OutputDir+="/$Solver" }
    if ($Stereo) { $OutputDir+="/Stereo/$Stereo" }
    if ($Vulkan) { $OutputDir+='/Vulkan' }
    if ($RayTracing) { $OutputDir+='/RayTracing' }
    if ($Caustics) { $OutputDir+='/Projected' }
    if ($Rain) { $OutputDir+="/Rain$Rain" }
    if ($Outlet) { $OutputDir+='/Outlet' }
    elseif ($Tank) { $OutputDir+='/Tank' }
    if ($ValveClosed) { $OutputDir+='/Closed' }
    if ($Action -in 'Slosh','Drain') { $OutputDir+='/Check' }
    if ($NoSlosh) { $OutputDir+='/NoSlosh' }
    if ($Buoy) { $OutputDir+='/Buoy' }
    if ($Breakers) { $OutputDir+='/Breakers' }
    if ($Action -eq 'Breakers') { $OutputDir+='/Breakers/Check' }
    if ($HideBreakers) { $OutputDir+='/Hidden' }
    if ($HideFoam) { $OutputDir+='/NoFoam' }
    if ($Record) { $OutputDir+='/Film' }
    if ($NoLoad) { $OutputDir+='/NoLoad' }
    if ($NoShallows) { $OutputDir+='/NoShallows' }
    if ($NoSpray) { $OutputDir+='/NoSpray' }
    if ($Action -in 'Dive','Precision','Pick') { $OutputDir+='/Dive' }
    if ($Action -eq 'Pick') { $OutputDir+='/Pick' }
    if ($Underwater) {
        $OutputDir+="/Dive"
        if ($Action -ne 'Reel' -and !$FilmCamera) { $OutputDir+="/Eye$EyeCM" }
        if ($NoView) { $OutputDir+='/NoView' }
        if ($NoBed) { $OutputDir+='/NoBed' }
    }
    if ($HideSurface) { $OutputDir+='/NoSurface' }
    if ($BedNormals) { $OutputDir+='/WorldNormal' }
    if ($Sunset) { $OutputDir+='/Sunset' }
    if ($Waves -ne $DefaultWaves) { $OutputDir+="/$Waves" }
    if ($Action -eq 'Precision') { $OutputDir+='/Precision' }
    if ($Action -eq 'Transmission') { $OutputDir+='/Transmission' }
    if ($LayerMode) { $OutputDir+="/Layers/$LayerMode" }
    if ($TsrHistory) { $OutputDir+="/TSR$TsrHistory" }
    if ($Height -ne 1080) { $OutputDir+="/${Height}p" }
    if ($Action -in 'Capture','Profile') {
        if ($Camera) { $OutputDir+="/Camera$Camera" }
        if ($Optics) { $OutputDir+="/Optics$Optics" }
        if ($FilmCamera) { $OutputDir+="/FilmFrame$FilmFrame" }
        elseif ($Frame -and $Action -eq 'Capture') { $OutputDir+="/Frame$Frame" }
    }
    if ($InputPercent) { $OutputDir+="/Input$InputPercent" }
    if ($ClipFrames) {
        $OutputDir+="/Clip$ClipFrames"
        $Options+="-WaterClipFrames=$ClipFrames"
        New-Item -ItemType Directory -Force "$CaptureRoot/WaterClip" | Out-Null
    }
    New-Item -ItemType Directory -Force $OutputDir | Out-Null
    $Settings=@{Scene=$Scene; Height=$Height; Sunset=$Sunset; Waves=$Waves; Vulkan=$Vulkan; Caustics=$Caustics; Portable=$Portable; MobilePreview=$MobilePreview}
    if ($MobilePreview) {
        $Settings.MobilePath=$MobilePath
        $Settings.MobileDistortion=$MobileDistortion
    }
    if ($Solver) { $Settings.Solver=$Solver }
    if ($Stereo) { $Settings.Stereo=$Stereo }
    if ($RayTracing) {
        $Settings.RayTracing=$true
        $Settings.FlatControl=$FlatControl
        $Settings.RawPath=$RawPath
        $Settings.PathSamples=$PathSamples
        $Settings.CaptureFrame=$Frame
    }
    if ($Portable) {
        $Settings.NoShallows=$NoShallows
        $Settings.CaptureFrame=if ($Action -in 'Reel','Profile','Delivery','Swash','Exchange') { 90 } elseif ($Frame) { $Frame }
            else { @{Creek=135; Falls=135; Shore=343; Inlet=486; Survey=90}[$Scene] }
    }
    if ($FilmCamera) {
        $Settings.CaptureFrame=$FilmStep
        $Settings.FilmFrame=$FilmFrame
    }
    $Options+='-ForceRes'
    $Options+=@("-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False","-RenderOffscreen","-unattended","-NoCrashDialog","-nosound","-UseFixedTimeStep","-FPS=30","-stdout","-FullStdOutLogOutput")
    if ($Underwater) { $Settings.DiveHeight=$EyeCM; $Settings.NoView=$NoView; $Settings.NoBed=$NoBed }
    if ($TsrHistory) { $Settings.TsrHistory=$TsrHistory }
    if ($InputPercent) { $Settings.InputPercent=$InputPercent }
    if ($HideSurface) { $Settings.HideSurface=$true }
    if ($BedNormals) { $Settings.BedNormals=$true }
    if ($Buoy) { $Settings.Buoy=$true }
    if ($Outlet) { $Settings.Outlet=$true; $Settings.ValveClosed=$ValveClosed }
    elseif ($Tank) { $Settings.Tank=$true; $Settings.NoSlosh=$NoSlosh }
    if ($Action -eq 'Buoyancy') {
        $Check=@()
        if ($Record) {
            New-Item -ItemType Directory -Force Saved/BuoyFilm | Out-Null
            $Check+='--film'
        }
        foreach ($Case in 'CPU','GPU','Control','Wake') {
            $FloatTest=$Case -in 'CPU','GPU'
            if ($FloatTest) { $Extra=@('-WaterFloatTest') } else { $Extra=@('-WaterBuoyTest') }
            if ($Case -eq 'GPU') { $Extra+='-WaterGPU' }
            if ($Record -and !$FloatTest) { $Extra+='-WaterFloatFilm' }
            $Start=[DateTime]::UtcNow
            if ($Case -eq 'Control') { $Extra+='-WaterNoLoad' }
            $Log="$OutputDir/$Case.log"
            & "$Bin\UnrealEditor-Cmd.exe" @Options @Extra > $Log 2>&1
            if ($LASTEXITCODE) { throw "See $Log" }
            if ($FloatTest) { Assert-WaterLabBackend -Log $Log }
            else { Assert-WaterLabRender @Settings -Log $Log -NoLoad:($Case -eq 'Control') }
            if ($Record -and !$FloatTest) {
                foreach ($Index in 1..180) {
                    $Path="Saved/BuoyFilm/Frame{0:D4}.png" -f $Index
                    if ((Get-Item -LiteralPath $Path).LastWriteTimeUtc -lt $Start) { throw "Stale $Path" }
                }
                ffmpeg -v error -xerror -y -framerate 30 -start_number 1 -i Saved/BuoyFilm/Frame%04d.png -frames:v 180 -c:v libx264 -threads 8 -crf 16 -preset medium -pix_fmt yuv420p -movflags +faststart $OutputDir/$Case.mp4
                if ($LASTEXITCODE) { throw "Failed to encode $Case" }
            }
        }
        python Tools/check_float.py @Check
        if ($LASTEXITCODE) { throw 'Buoyancy regression failed' }
        return
    }
    if ($Action -eq 'Wake') {
        foreach ($Case in 'SurveySeries','SurveyControl','SurveyNoSpray') {
            $Control=$Case -eq 'SurveyControl'
            $Extra=@('-WaterWakeTest')
            if ($Control) { $Extra+='-WaterNoLoad' }
            if ($Case -eq 'SurveyNoSpray') { $Extra+='-WaterNoSpray' }
            New-Item -ItemType Directory -Force "Saved/$Case" | Out-Null
            $Start=[DateTime]::UtcNow
            $Log="$OutputDir/$Case.log"
            & "$Bin\UnrealEditor-Cmd.exe" @Options @Extra > $Log 2>&1
            if ($LASTEXITCODE) { throw "See $Log" }
            Assert-WaterLabRender @Settings -Log $Log -NoLoad:$Control -NoSpray:($Case -eq 'SurveyNoSpray')
            foreach ($FrameNumber in 15,45,69,90,114,144) {
                $Path="Saved/$Case/Frame{0:D4}.png" -f $FrameNumber
                if ((Get-Item -LiteralPath $Path).LastWriteTimeUtc -lt $Start) { throw "Stale $Path" }
            }
        }
        python Tools/check_wake.py
        if ($LASTEXITCODE) { throw 'Survey wake regression failed' }
        return
    }
    if ($NoLoad) { $Settings.NoLoad=$true }
    if ($NoSpray) { $Settings.NoSpray=$true }
    if ($Action -eq 'Delivery') {
        New-Item -ItemType Directory -Force Saved/FallsSeries | Out-Null
        $Start=[DateTime]::UtcNow
        & "$Bin\UnrealEditor-Cmd.exe" @Options -WaterDelivery '-WaterPourSeconds=2.5' > $OutputDir/Delivery.log 2>&1
        if ($LASTEXITCODE) { throw "See $OutputDir/Delivery.log" }
        Assert-WaterLabRender @Settings -Log $OutputDir/Delivery.log
        New-Item -ItemType Directory -Force "$OutputDir/Delivery" | Out-Null
        foreach ($Index in 12,45,60,90,105,150) {
            $Path='Saved/FallsSeries/Frame{0:D4}.png' -f $Index
            if ((Get-Item -LiteralPath $Path).LastWriteTimeUtc -lt $Start) { throw "Stale $Path" }
            Copy-Item -LiteralPath $Path -Destination "$OutputDir/Delivery"
        }
        # Check the shelf from the end of the high moving shot, where a
        # projecting rock can look detached in front of the falling sheet.
        $Start=[DateTime]::UtcNow
        $EndShot=@($Options | Where-Object {$_ -notlike '-WaterCamera=*'})
        & "$Bin\UnrealEditor-Cmd.exe" @EndShot -WaterCapture -WaterShotEnd '-WaterCamera=2' '-WaterFrame=299' > $OutputDir/Shelf.log 2>&1
        if ($LASTEXITCODE -or (Get-Item Saved/Falls.png).LastWriteTimeUtc -lt $Start) { throw "See $OutputDir/Shelf.log" }
        if ($Portable) { $Settings.CaptureFrame=299 }
        Assert-WaterLabRender @Settings -Log $OutputDir/Shelf.log
        Copy-Item Saved/Falls.png $OutputDir/Shelf.png
        python Tools/check_falls.py $OutputDir
        if ($LASTEXITCODE) { throw 'Delivery regression failed' }
        return
    }
    if ($Action -in 'Swash','Exchange') {
        $Series="Saved/${Scene}Series"
        $Log="$OutputDir/$Action.log"
        New-Item -ItemType Directory -Force $Series | Out-Null
        $Start=[DateTime]::UtcNow
        & "$Bin\UnrealEditor-Cmd.exe" @Options "-Water$Action" > $Log 2>&1
        if ($LASTEXITCODE) { throw "See $Log" }
        Assert-WaterLabRender @Settings -Log $Log
        $Frames=if ($Action -eq 'Swash') { 4..13 | ForEach-Object { $_*45 } } else { 0..5 | ForEach-Object { 150+$_*270 } }
        New-Item -ItemType Directory -Force "$OutputDir/$Action" | Out-Null
        foreach ($Index in $Frames) {
            $Path="$Series/Frame{0:D4}.png" -f $Index
            if ((Get-Item -LiteralPath $Path).LastWriteTimeUtc -lt $Start) { throw "Stale $Path" }
            Copy-Item -LiteralPath $Path -Destination "$OutputDir/$Action"
        }
        python "Tools/check_$($Scene.ToLowerInvariant()).py" $OutputDir
        if ($LASTEXITCODE) { throw "$Scene regression failed" }
        return
    }
    if ($Action -eq 'Reel') {
        $Film=if ($Underwater) { 'DiveFilm' } else { $Scene+'Film' }
        $Frames=if ($SampleFrames.Count) { "$CaptureRoot/WaterSamples" } else { "$CaptureRoot/$Film" }
        New-Item -ItemType Directory -Force -Path $Frames | Out-Null
        $Start=[DateTime]::UtcNow
        $Selected=if ($SampleFrames.Count) { @($SampleFrames | Sort-Object -Unique) } else { 0..479 }
        if ($SampleFrames.Count) {
            $Options+="-WaterReelSamples=$($Selected -join ':')"
            $OutputDir+='/Samples'
            New-Item -ItemType Directory -Force $OutputDir | Out-Null
        }
        if ($Packaged) {
            Invoke-WaterLabStaged -Root $Stage -Options ($Options+'-WaterReel') -Log "$PWD/$OutputDir/reel.log" -TimeoutMs (180000+1500*$Selected.Count)
        } else {
            & "$Bin\UnrealEditor-Cmd.exe" @Options -WaterReel > $OutputDir/reel.log 2>&1
            if ($LASTEXITCODE) { throw "See $OutputDir/reel.log" }
        }
        $Actual=Get-WaterLabSequence $Frames $Selected $Start "$OutputDir/reel.log"
        Assert-WaterLabRender @Settings -Log "$OutputDir/reel.log" -Reel
        if ($SampleFrames.Count) {
            $Actual | Copy-Item -Destination $OutputDir
            Write-Output "Verified $($Selected.Count) frames in $OutputDir"
            return
        }
        if ($Outlet -and !$Optics -and !$ValveClosed -and !$RayTracing -and !$Vulkan -and !$Caustics) {
            python Tools/check_outlet.py --reel "$Frames/Frame0232.png"
            if ($LASTEXITCODE) { throw 'Outlet grate film regression failed' }
        }
        if ($Underwater -and $Scene -eq 'Shore' -and !$Sunset -and $Waves -eq 'Rolling' -and !$Optics) {
            $Check=@('--folder',$OutputDir,'--reel')
            if ($Portable) { $Check+='--portable' }
            python Tools/check_dive.py @Check
            if ($LASTEXITCODE) { throw 'Underwater film regression failed' }
        }
        ffmpeg -v error -y -framerate 30 -i "$Frames/Frame%04d.png" -frames:v 480 -c:v libx264 -threads 8 -crf 16 -preset medium -pix_fmt yuv420p -movflags +faststart $OutputDir/$Movie
        if ($LASTEXITCODE) { throw 'ffmpeg failed' }
        python Tools/check_film.py $OutputDir/$Movie
        if ($LASTEXITCODE) { throw "Film check failed for $OutputDir/$Movie" }
        Get-Item $OutputDir/$Movie
        return
    }
    if ($Action -eq 'Profile') {
        $Options+='-ExecCmds=r.ScreenPercentage 100,r.DynamicRes.OperationMode 0'
        if ($GridRows) {
            $Options+="-WaterRows=$GridRows"
            $OutputDir+="/Rows$GridRows"
            New-Item -ItemType Directory -Force $OutputDir | Out-Null
            if ($Portable) { $Settings.PortableRows=$GridRows }
        }
        foreach ($Width in $Widths) {
            $Rows=if ($GridRows) { $GridRows } else { [int][math]::Floor(3*$Width/4) }
            if ($Portable) { $Settings.PortableWidth=$Width }
            $Records=@()
            $Base="$OutputDir/profile-$Width"
            foreach ($Run in 1..$Runs) {
                $Prefix=if ($Runs -eq 1) { $Base } else { "$Base-run$Run" }
                $Log="$Prefix.log"
                & "$Bin\UnrealEditor-Cmd.exe" @Options -WaterProfile "-WaterWidth=$Width" -csvGpuStats -csvCaptureFrames=360 > $Log 2>&1
                if ($LASTEXITCODE) { throw "Check $Log" }
                Assert-WaterLabRender @Settings -Log $Log
                $Trace=Get-Content $Log -Raw
                if ($Trace -notmatch 'WaterLab: Profile scheduled=([0-9.]+) seconds=([0-9.]+)' -or
                    [Math]::Abs([double]$Matches[1]-[double]$Matches[2]) -gt .001) { throw "Solver behind schedule in $Log" }
                if (!$Trace.Contains("WaterLab: View $Scene $SizeX x $Height, camera=$Camera, optics=$Optics") -or
                    !$Trace.Contains("WaterLab: Grid $Width x $Rows,") -or
                    $Trace -notmatch 'Writing CSV to file\s*:\s*([^\r\n]+\.csv)') { throw "Invalid capture in $Log" }
                $File=$Matches[1].Trim()
                if (![System.IO.Path]::IsPathRooted($File)) { $File=Join-Path $Bin $File }
                python Tools/profile.py $File $Width "$Prefix.json" $Log
                if ($LASTEXITCODE) { throw "Missing profile data for grid width $Width" }
                $Records+="$Prefix.json"
            }
            if ($Runs -gt 1) {
                python Tools/profile.py --combine "$Base.json" @Records
                if ($LASTEXITCODE) { throw "Inconsistent runs for width $Width" }
            }
        }
        return
    }
    $BaseView=if ($Portable) { 'Base' } else { 'Lumen' }
    $Cases=[ordered]@{$BaseView=@()}
    if ($PathSamples) {
        $Mode="Path$PathSamples"
        if ($FlatControl) { $Mode+='-Flat' }
        if ($RawPath) { $Mode+='-Raw' }
        $Cases=[ordered]@{ $Mode=@() }
    }
    if ($Action -eq 'Breakers') {
        $Options=@($Options | Where-Object {$_ -notlike '-WaterWaves=*'})
        $Cases=[ordered]@{$BaseView=@('-WaterWaves=Rolling');Hidden=@('-WaterWaves=Rolling','-WaterHideBreakers');Quiet=@('-WaterWaves=Off')}
    }
    if ($Action -eq 'Drain') {
        $Options=@($Options | Where-Object {$_ -notlike '-WaterCamera=*' -and $_ -notlike '-WaterOptics=*'})
        $Options+='-rhivalidation'
        $Cases=[ordered]@{
            Before=@('-WaterCamera=1','-WaterFrame=90')
            Opening=@('-WaterCamera=1','-WaterFrame=162')
            Crossing=@('-WaterCamera=1','-WaterFrame=258')
            Late=@('-WaterCamera=1','-WaterFrame=480')
            Closed=@('-WaterCamera=1','-WaterFrame=480','-WaterValveClosed')
        }
        $Angles=[ordered]@{Stand=0,212;Overhead=2,212;Handle=3,328}
        foreach ($Name in $Angles.Keys) {
            $Cam,$At=$Angles[$Name]
            $Cases[$Name]=@("-WaterCamera=$Cam","-WaterFrame=$At")
            $Cases["${Name}Closed"]=$Cases[$Name]+'-WaterValveClosed'
        }
    }
    if ($Action -eq 'Slosh') {
        $Options=@($Options | Where-Object {$_ -notlike '-WaterCamera=*' -and $_ -notlike '-WaterOptics=*'})
        $Cases=[ordered]@{
            Push=@('-WaterCamera=1','-WaterFrame=204')
            Brake=@('-WaterCamera=1','-WaterFrame=222')
            Rebound=@('-WaterCamera=1','-WaterFrame=249')
            Level=@('-WaterCamera=1','-WaterFrame=222','-WaterNoSlosh')
            Coffee=@('-WaterCamera=1','-WaterFrame=222','-WaterOptics=2')
            Oblique=@('-WaterCamera=3','-WaterFrame=222')
            Still=@('-WaterCamera=3','-WaterFrame=222','-WaterNoSlosh')
        }
    }
    if ($Action -eq 'Transmission') {
        $Options+='-rhivalidation'
        $Cases=[ordered]@{}
        foreach ($Test in $LayerCases) {
            $Cases[$Test]=@("-WaterTransmission=$Test")
        }
    }
    if ($Action -in 'Dive','Precision') { $Options+=@('-WaterDive','-WaterNoWind') }
    if ($Action -eq 'Precision') {
        $Options+='-WaterDiveZ=0.375'
        $Cases=[ordered]@{Near=@(); 'Near-Control'=@('-WaterNoView')
            Far=@('-WaterFar'); 'Far-Control'=@('-WaterFar','-WaterNoView')}
    }
    if ($Action -eq 'Pick') {
        $Options+='-WaterDive'
        $Cases=[ordered]@{Above=@('-WaterDiveZ=54','-WaterPickY=0.72'); 'Above-Control'=@('-WaterDiveZ=54')
            Below=@('-WaterDiveZ=-65','-WaterPickY=0.25'); 'Below-Control'=@('-WaterDiveZ=-65')}
    }
    if ($Action -eq 'Dive') {
        $Cases=[ordered]@{}
        foreach ($Z in 54,0,-65) {
            $Cases["Eye$Z"]=@("-WaterDiveZ=$Z")
            $Cases["Eye$Z-Control"]=@("-WaterDiveZ=$Z",'-WaterNoView')
        }
        if ($Portable) { $Cases["Eye-65-NoBed"]=@("-WaterDiveZ=-65",'-WaterNoBed') }
        else { $Cases["Eye-65-Caustics"]=@("-WaterDiveZ=-65",'-WaterCaustics') }
    }
    if ($Action -eq 'Effects') {
        $Options=@($Options | Where-Object {$_ -notlike '-WaterOptics=*'})
        $Cases=[ordered]@{Clear=@();Ripple=@('-WaterRipple');Tannins=@('-WaterOptics=1');Coffee=@('-WaterOptics=2')}
        # Exercise mismatched startup lengths in every Survey comparison.
        if ($Scene -eq 'Survey') { $Cases['Clear']=@('-WaterDelay=256') }
    }
    if ($Action -eq 'Compare') {
        if (!$Caustics) { $Cases['Caustics']=@('-WaterCaustics') }
        $Cases['SSR']=@('-ExecCmds=r.Water.SingleLayer.Reflection 3')
        $Cases['NoReflections']=@('-ExecCmds=r.Water.SingleLayer.Reflection 0')
        $Cases['NoGI']=@('-ExecCmds=r.Lumen.DiffuseIndirect.Allow 0')
        $Cases['Fallback']=@('-WaterFallback')
        if ($Coast) { $Cases['NoWind']=@('-WaterNoWind') }
        if ($Scene -eq 'Survey') {
            $Cases['NoLoad']=@('-WaterNoLoad')
            $Cases['NoSpray']=@('-WaterNoSpray')
        }
    }
    foreach ($Name in $Cases.Keys) {
        $Extra=$Cases[$Name]
        $Settings.Caustics=$Caustics -or $Extra -contains '-WaterCaustics'
        if ($Action -eq 'Drain') { $Settings.ValveClosed=$Extra -contains '-WaterValveClosed' }
        if ($Action -eq 'Slosh') { $Settings.NoSlosh=$Extra -contains '-WaterNoSlosh' }
        if ($Action -eq 'Breakers') { $Settings.Waves=$Extra[0].Split('=')[1] }
        $Log="$OutputDir/$Name.log"
        $Start=[DateTime]::UtcNow
        if ($Packaged) {
            Invoke-WaterLabStaged -Root $Stage -Options ($Options+$Extra+'-WaterCapture') -Log "$PWD/$Log" -TimeoutMs (180000+1500*$ClipFrames)
        } else {
            & "$Bin\UnrealEditor-Cmd.exe" @Options @Extra -WaterCapture > $Log 2>&1
            if ($LASTEXITCODE) { throw "Check $Log" }
        }
        if ($Action -in 'Dive','Precision','Pick') {
            $Settings.DiveHeight=if ($Action -eq 'Precision') { 0.375 } else { [int]($Extra[0].Split('=')[1]) }
            $Settings.Far=$Extra -contains '-WaterFar'
            $Settings.NoView=$Extra -contains '-WaterNoView'
            $Settings.NoBed=$Extra -contains '-WaterNoBed'
        }
        if ($Scene -eq 'Survey') {
            $Settings.NoLoad=$Extra -contains '-WaterNoLoad' -or $NoLoad
            $Settings.NoSpray=$Extra -contains '-WaterNoSpray' -or $NoSpray
        }
        if ($Action -eq 'Transmission' -and !(Select-String -Path $Log -Quiet -SimpleMatch "WaterLab: Transmission $Name active=")) {
            throw "Missing transmission fixture in $Log"
        }
        Assert-WaterLabRender @Settings -Log $Log -Variant $Name -FixedView
        if ($ClipFrames) {
            $Indices=$Frame..($Frame+$ClipFrames-1)
            Get-WaterLabSequence "$CaptureRoot/WaterClip" $Indices $Start $Log | Copy-Item -Destination $OutputDir
            Write-Output "Verified $ClipFrames frames in $OutputDir"
            return
        }
        $Image=Get-Item -LiteralPath "$CaptureRoot/$Scene.png"
        if ($Image.LastWriteTimeUtc -lt $Start) { throw "Stale image in $Log" }
        Copy-Item -LiteralPath $Image.FullName -Destination "$OutputDir/$Name.png"
        Write-Output "Verified $Name"
    }
    if ($Action -eq 'Drain') {
        python Tools/check_outlet.py
        if ($LASTEXITCODE) { throw 'Check basin inlet, valve and meter readings' }
    }
    if ($Action -eq 'Slosh') {
        python Tools/check_tank.py
        if ($LASTEXITCODE) { throw 'Check the sliding basin and ledger' }
    }
    if ($Action -eq 'Transmission') {
        python Tools/check_transmission.py
        if ($LASTEXITCODE) { throw 'Check submerged layers' }
    }
    if ($Action -eq 'Breakers') {
        $Check=@($OutputDir)
        if ($Portable) { $Check+='--portable' }
        python Tools/check_breakers.py @Check
        if ($LASTEXITCODE) { throw 'Check breaking crests' }
    }
    if ($Action -eq 'Pick') {
        python Tools/check_pick.py
        if ($LASTEXITCODE) { throw 'Check surface picking' }
    }
    if ($Action -in 'Dive','Precision') {
        $Check=@('--folder',$OutputDir)
        if ($Portable) { $Check+='--portable' }
        if ($Action -eq 'Precision') { $Check+='--precision' }
        python Tools/check_dive.py @Check
        if ($LASTEXITCODE) { throw "Check the underwater controls in $OutputDir" }
    }
    if ($Action -eq 'Compare') {
        $Titles=@{Creek='Forest Creek'; Falls='Fern Falls'; Inlet='Driftwood Inlet'; Survey='Survey Launch'; Shore='Tidepool Cove'}
        $Variants=[ordered]@{NoLoad='Hull pressure off'; NoSpray='Spray off'; NoReflections='Water reflections off'
            SSR='Screen-space reflections'; NoGI='Lumen indirect lighting off'; Fallback='Nanite fallback meshes'
            Caustics='Projected sunlight'; NoWind='Wind waves off'}
        $Modes=[ordered]@{}
        foreach ($Key in $Variants.Keys) {
            if ($Cases.Contains($Key)) { $Modes[$Key]=$Variants[$Key] }
        }
        if ($Scene -in 'Creek','Shore','Inlet' -and !$Vulkan -and !$Caustics) {
            $CPU=[ordered]@{Portable='CPU grid / desktop lighting'; MobilePreview='CPU grid / Windows ES3.1 preview'}
            foreach ($Mode in $CPU.Keys) {
                if (Test-Path "$OutputDir/$Mode/Clear.png") { $Modes["$Mode/Clear"]=$CPU[$Mode] }
            }
        }
        $Meshes=if ($Coast) { 'pines and rocks' } else { 'pines, rocks and fallen timber' }
        $Config=@{title=$Titles[$Scene]; file='Lumen'; label='Lumen + Nanite'; modes=$Modes
            description="The water uses a displaced grid. Nanite renders $Meshes."}
        $Page=Get-Content Tools/compare.html -Raw -Encoding UTF8
        $Page=$Page.Replace('__CONFIG__',($Config | ConvertTo-Json -Compress))
        Set-Content -Path "$OutputDir/compare.html" -Encoding UTF8 -Value $Page
        Get-Item $OutputDir/compare.html
    }
} finally { Pop-Location }
