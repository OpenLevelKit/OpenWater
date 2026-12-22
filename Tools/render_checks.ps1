# Validate the actual Unreal renderer state in editor and cooked captures.
function Get-WaterLabVulkanArguments {
    # Opt into this targeted shader format for one run without changing the project.
    @('-vulkan','-sm6','-ini:Engine:[/Script/WindowsTargetPlatform.WindowsTargetSettings]:VulkanTargetedShaderFormats=SF_VULKAN_SM6')
}

function Get-WaterLabMobileArguments {
    param([ValidateSet('DeferredFallback','Deferred','Forward')][string]$MobilePath='DeferredFallback')
    # Use one set of startup overrides. No edits to the project's cook settings.
    $Overrides='-ini:Engine:[DevOptions.Shaders]:bAllowAsynchronousShaderCompiling=False'
    $Overrides+=",[/Script/Engine.RendererSettings]:r.Mobile.ShadingPath=$([int]($MobilePath -ne 'Forward'))"
    $Overrides+=',[/Script/Engine.RendererSettings]:r.Mobile.AllowFramebufferFetch=0'
    $Overrides+=",[SystemSettings]:r.Water.SingleLayer.MobileFallback=$([int]($MobilePath -ne 'Deferred'))"
    # Desktop GBuffer visualization materials do not compile for ES3.1.
    $Overrides+=',[SystemSettings]:r.ForceDebugViewModes=2'
    @('-d3d11','-FeatureLevelES31',$Overrides)
}

function Get-WaterLabRayArguments {
    param([switch]$HardwareLumen,[switch]$PathTracing)
    # Apply startup settings to this D3D12 process only.
    $Overrides='-ini:Engine:[/Script/Engine.RendererSettings]:r.SkinCache.CompileShaders=True,[/Script/Engine.RendererSettings]:r.RayTracing=True,[/Script/Engine.RendererSettings]:r.PathTracing=True'
    if ($PathTracing) {
        # Switching view modes can request new material shaders after the
        # Lumen warm-up. Never accumulate a default material on a cold DDC.
        $Overrides+=',[SystemSettings]:r.Lumen.HardwareRayTracing=0,[DevOptions.Shaders]:bAllowAsynchronousShaderCompiling=False'
    }
    elseif ($HardwareLumen) { $Overrides+=',[SystemSettings]:r.Lumen.HardwareRayTracing=1' }
    @('-d3d12','-sm6',$Overrides)
}

function Assert-WaterLabBackend {
    param([string]$Log,[switch]$Vulkan,[switch]$SM5,[switch]$MobilePreview)
    $Backend=if ($Vulkan) { 'Vulkan' } elseif ($SM5 -or $MobilePreview) { 'D3D11' } else { 'D3D12' }
    $Level=if ($MobilePreview) { 'ES3_1' } elseif ($SM5) { 'SM5' } else { 'SM6' }
    if (!(Select-String -Quiet -LiteralPath $Log -Pattern "RHI $Backend with Feature Level $Level is supported and will be used")) {
        throw "$Backend $Level verification failed. Check $Log."
    }
    if (Select-String -Quiet -LiteralPath $Log -Pattern 'Log(?:D3D1[12]|Vulkan)?RHI: (?:Error|Fatal):|LogVulkanRHI:.*\*\* LEAK ') {
        throw "Graphics backend reported a failure in $Log"
    }
    if ($Vulkan) {
        $Pending='LogVulkanRHI:.*has unfreed'
        $Events=@(Select-String -LiteralPath $Log -Pattern "LogCore: Engine exit requested|LogExit: Exiting|$Pending")
        if ($Events.Count -and $Events[0].Line -match $Pending) {
            throw "Vulkan reported unfreed resources before a recorded exit request. Check $Log."
        }
        $Count=@($Events | Where-Object { $_.Line -match $Pending }).Count
        if ($Count) { Write-Warning "Vulkan allocator warnings at shutdown ($Count). Check $Log." }
    }
}

function Invoke-WaterLabStaged {
    param([string]$Root,[string[]]$Options,[string]$Log,[int]$TimeoutMs=180000)
    $Exe=Join-Path $Root 'WaterLab.exe'
    if (!(Test-Path -LiteralPath $Exe -PathType Leaf)) {
        throw 'Run ./Tools/standalone.ps1 to stage the Windows game first.'
    }
    $Options+="-AbsLog=""$Log"""
    $Run=Start-Process -FilePath $Exe -ArgumentList $Options -WindowStyle Hidden -WorkingDirectory $Root -PassThru
    if (!$Run.WaitForExit($TimeoutMs)) { throw [TimeoutException]::new("Capture timeout for $($Run.Id). Check $Log") }
    if ($Run.ExitCode) { throw "Check $Log" }
}

function Get-WaterLabSequence {
    param([string]$Folder,[int[]]$Indices,[datetime]$Since,[string]$Log)
    $Actual=@(Get-ChildItem -LiteralPath $Folder -File -Filter 'Frame????.png' | Where-Object LastWriteTimeUtc -ge $Since)
    $Names=foreach ($Index in $Indices) { 'Frame{0:D4}.png' -f $Index }
    if (!$Actual.Count -or (Compare-Object @($Names) $Actual.Name)) {
        throw "Expected $($Indices.Count) new frames. Check $Log"
    }
    $Actual
}

function Assert-WaterLabRender {
    param(
        [string]$Log,
        [ValidateSet('Creek','Shore','Falls','Inlet','Survey')][string]$Scene,
        [string]$Variant='Lumen',
        [int]$Height=1080,
        [switch]$Vulkan,
        [switch]$Caustics,
        [switch]$Portable,
        [switch]$MobilePreview,
        [switch]$MobileDistortion,
        [ValidateSet('DeferredFallback','Deferred','Forward')][string]$MobilePath='DeferredFallback',
        [switch]$NoShallows,
        [int]$PortableWidth,
        [int]$PortableRows,
        [int]$CaptureFrame=135,
        [int]$FilmFrame=-1,
        [switch]$FixedView,
        [switch]$RayTracing,
        [int]$PathSamples,
        [switch]$FlatControl,
        [switch]$RawPath,
        [switch]$Sunset,
        [switch]$Reel,
        [double]$DiveHeight,
        [switch]$Far,
        [switch]$NoView,
        [switch]$NoBed,
        [switch]$HideSurface,
        [switch]$BedNormals,
        [int]$TsrHistory,
        [int]$InputPercent,
        [ValidateSet('Separate','Instanced')][string]$Stereo,
        [switch]$Buoy,
        [switch]$Tank,
        [switch]$Outlet,
        [switch]$ValveClosed,
        [switch]$NoSlosh,
        [switch]$NoLoad,
        [switch]$NoSpray,
        [string]$Solver,
        [string]$Waves='Rolling'
    )
    Assert-WaterLabBackend -Log $Log -Vulkan:$Vulkan -MobilePreview:$MobilePreview
    $Trace=Get-Content -LiteralPath $Log -Raw
    if ($Stereo) {
        $State=if ($Stereo -eq 'Instanced') { 'Enabled' } else { 'Disabled' }
        if ($Trace -notmatch 'LogInit: Command Line:.*\s-emulatestereo(\s|$)' -or
            !$Trace.Contains("XR: Instanced Stereo Rendering is $State")) {
            throw "Check stereo settings in $Log"
        }
    }
    # The unattended editor host creates its meshes on the first game tick,
    # after engine startup. Cooked games do not use this delay.
    $Worker=$Trace.IndexOf("InternalLoadLibrary: 'AutomationWorker'")
    if ($Worker -ge 0) {
        $Begin=$Trace.IndexOf('WaterLab: Scene start on game tick running=1')
        if ($Begin -lt $Worker) { throw "Scene started before engine initialization finished in $Log" }
    }
    if ($FixedView) {
        $Reset=[regex]::Matches($Trace,'WaterLab reset view at tick (\d+)')
        $Start=[regex]::Match($Trace,'WaterLab first view ready at tick (\d+)')
        if (!$Reset.Count -or !$Start.Success) { throw "Missing view warm-up in $Log" }
        $Tick=[int]$Reset[$Reset.Count-1].Groups[1].Value
        if ($Tick%64 -or [int]$Start.Groups[1].Value -ne $Tick+128) { throw "Unexpected view history in $Log" }
        if ($Scene -eq 'Survey') {
            if ($Tick -lt 320) { throw "Early Survey view reset in $Log" }
            if ($Variant -eq 'Clear' -and $Trace -notmatch '-WaterDelay=256\b') { throw "Missing delayed repeat in $Log" }
        }
    }
    $Width=[int]($Height*16/9)
    $Instances=@{Shore=390; Survey=390; Falls=454; Creek=369; Inlet=442}[$Scene]
    $Pines=@{Shore=30; Survey=30; Falls=92; Creek=92; Inlet=94}[$Scene]
    $ExpectedPines=if ($Portable -or $Variant -eq 'Fallback') {0} else {$Pines}
    $Expected=if ($Portable -or $Variant -eq 'Fallback') {0} else {$Instances}
    $Mode=if ($Variant -eq 'SSR') {3} elseif ($Variant -eq 'NoReflections') {0} else {1}
    $GI=if ($Variant -eq 'NoGI') {0} else {1}
    if (!$Solver) { $Solver=if ($Portable -and $Scene -eq 'Shore') { 'Limited' } else { 'FirstOrder' } }
    $Checks=@(
        "Solver $Solver",
        "View $Scene $Width x $Height,", "Nanite wet instances $Expected/$Instances, resident=$([int](!$Portable))",
        "Nanite pines $ExpectedPines/$Pines"
    )
    $FilmSunset=$FilmFrame -ge 0 -and $CaptureFrame -gt 450 -and $Scene -in 'Shore','Inlet','Survey'
    if ($FilmFrame -ge 0) {
        $Camera=@(0,2,1,3)[[math]::Floor($FilmFrame/120)]
        $Checks+="Film index=$FilmFrame step=$CaptureFrame camera=$Camera sunset=$([int]($Sunset -or $FilmSunset))"
    }
    if ($BedNormals -and (!$HideSurface -or
        $Trace -notmatch '(?m)ShowFlag\.VisualizeBuffer = "1"\s*$' -or
        $Trace -notmatch '(?m)r\.BufferVisualizationTarget = "WorldNormal"\s*$')) {
        throw "Missing bed normal visualization in $Log"
    }
    if (!$MobilePreview -and !$PathSamples) {
        $Visible=[int](!$HideSurface)
        if ($Trace -notmatch "WaterLab: r\.Water\.SingleLayer=$Visible(\.0+)?(\s|$)") {
            throw "Expected r.Water.SingleLayer=$Visible in $Log"
        }
    }
    if ($MobilePreview) {
        $Deferred=[int]($MobilePath -ne 'Forward')
        $Fallback=[int]($MobilePath -ne 'Deferred')
        $Checks+="Mobile deferred=$Deferred fetch=0 fallback=$Fallback hdr=1"
        if (!$Fallback) {
            $Checks+='Mobile SSR camera roughness=0.350'
            if ($Trace -notmatch 'WaterLab: r\.SSR\.MaxRoughness=-1(\.0+)?\s') {
                throw "Check for a global SSR roughness override in $Log"
            }
        }
        $Bend=[int]$MobileDistortion.IsPresent
        $Checks+="Mobile distortion enabled=$Bend active=$Bend"
    }
    if ($Portable) {
        if (!$PortableWidth) { $PortableWidth=if ($Scene -eq 'Creek') {64} else {96} }
        $Rows=if ($PortableRows) { $PortableRows } else { [int][math]::Floor(3*$PortableWidth/4) }
        $Cells=$PortableWidth*$Rows
        $Checks+="Grid $PortableWidth x $Rows,"
        if ($Scene -in 'Shore','Inlet','Survey') {
            $Checks+="Portable horizon matched=$Rows/$Rows vertices=$((88+$Rows)*11)"
            if ($Trace -notmatch 'WaterLab: Portable bed wet=(\d+) damp=(\d+) cells=(\d+) seconds=([0-9.]+) receivers=(\d+)' -or
                [int]$Matches[3] -ne $Cells -or [int]$Matches[1] -le 0 -or ([int]$Matches[1]+[int]$Matches[2]) -gt $Cells -or
                [math]::Abs([double]$Matches[4]-$CaptureFrame/30.0) -gt .001 -or
                ([int]$Matches[5] -gt 0) -ne ($MobilePreview -and !$NoShallows)) {
                throw "Portable shore texture, lighting or clock check failed in $Log"
            }
        }
        if ($Trace -notmatch 'WaterLab: Portable active=1 gpu=0 resident=0 seconds=([0-9.]+) litres=([0-9.]+) error=([-0-9.]+)' -or
            [math]::Abs([double]$Matches[1]-$CaptureFrame/30.0) -gt .001 -or [double]$Matches[2] -le 0 -or
            [math]::Abs([double]$Matches[3]) -gt [double]$Matches[2]*.00002) {
            throw "Portable surface, CPU simulation or clock check failed in $Log"
        }
    }
    else {
        $Checks+=@("r.Shadow.Virtual.Enable=1","r.Shadow.Virtual.NonNanite.UseHZB=0")
        # A screenshot with the wrong shader permutations can look like a
        # surface regression. Check both compile support and runtime filtering.
        if (!$PathSamples) {
            $Checks+=@("r.Water.SingleLayer.ShadersSupportVSMFiltering=1","r.Water.SingleLayer.VSMFiltering=1",
                "r.Water.SingleLayer.DepthPrepass=1","r.Water.SingleLayer.Reflection.Denoising=1")
        }
        $Checks+=@("r.DynamicGlobalIlluminationMethod=1","r.Nanite=1","r.Lumen.DiffuseIndirect.Allow=$GI",
            "r.Water.SingleLayer.Reflection=$Mode","r.Lumen.Reflections.Allow=1","r.ReflectionMethod=1")
    }
    # r.Lumen.HardwareRayTracing is a preference. Even a software reference
    # can log 1. Verify what the renderer started before labelling the shot.
    if (!$Portable) {
        $Enabled=$Trace.Contains('LogRendererCore: Ray tracing is enabled.')
        $Disabled=$Trace.Contains('LogRendererCore: Ray tracing is disabled.')
        if ($Enabled -eq $Disabled -or $Enabled -ne [bool]$RayTracing) {
            $Expected=if ($RayTracing) { 'enabled' } else { 'disabled' }
            throw "Expected an unambiguous ray tracing startup state of $Expected in $Log"
        }
    }
    if ($RayTracing) {
        $Checks+="r.Lumen.HardwareRayTracing=$([int](!$PathSamples))"
        $Coast=$Scene -in 'Shore','Inlet','Survey'
        $Checks+='Displaced ray mesh created in'
        if ($Coast) { $Checks+='Displaced offshore mesh created in' }
        if ($FlatControl) { $Checks+="Disabled wave displacement on $(1+[int]$Coast) grids" }
        if (($RawPath -or ($FixedView -and !$PathSamples)) -and !$Trace.Contains('FValidationRHI on, intercepting D3D12 RHI')) {
            throw "Missing RHI validation for traced capture in $Log"
        }
        if ($PathSamples) {
            $Checks+="r.PathTracing.Denoiser=$([int](!$RawPath))"
            $Checks+=@('r.RayTracing.NonBlockingPipelineCreation=0','Path async shaders=0')
            $Atmosphere=$Coast -and !$Sunset -and !$FilmSunset
            $Checks+="r.PathTracing.EnableReferenceAtmosphere=$([int]$Atmosphere)"
            if (!$Atmosphere) {
                $Angle=if ($Sunset -or $FilmSunset) {207} elseif ($Scene -eq 'Falls') {225} else {0}
                $Checks+="Path sky resolution=1024 angle=$Angle"
            }
            if (!$Trace.Contains('Set new viewmode: PathTracing') -or
                $Trace -match '(?s)Set new viewmode: PathTracing.*Ray Tracing PSO is not ready' -or
                $Trace -notmatch 'WaterLab: Path traced frame=(\d+) samples=(\d+) seconds=([\d.]+) displaced=([01])' -or
                [int]$Matches[2] -ne $PathSamples -or [int]$Matches[4] -ne [int](!$FlatControl) -or
                [math]::Abs([double]$Matches[3]-[int]$Matches[1]/30.0) -gt .001 -or
                ($CaptureFrame -and [int]$Matches[1] -ne $CaptureFrame)) {
                throw "Missing or incomplete path-traced frame in $Log"
            }
        }
    }
    if ($Caustics) { $Checks+='Caustics projected=1 strength=0.820' }
    elseif ($Trace -like '*WaterLab: Caustics projected=1*') { throw "Unexpected projected caustics in $Log" }
    if ($PSBoundParameters.ContainsKey('DiveHeight')) {
        $Z=$DiveHeight.ToString('F3',[CultureInfo]::InvariantCulture)
        $Checks+="Dive z=$Z view=$([int](!$NoView))"
        if ($Far) { $Checks+='Far origin X=5000000.125 Y=-11000000.250 Z=12500000.375' }
        elseif ($Trace.Contains('WaterLab: Far origin')) { throw "Unexpected world offset in $Log" }
        if (!$NoView) { $Checks+="Bed reflection=$([int](!$NoBed))" }
    }
    if ($Outlet) {
        $Checks+="Paired basins 100 x 75 closed=$([int]$ValveClosed.IsPresent) sides=1 ray=$([int]$RayTracing.IsPresent)"
        if ($FixedView) { $Checks+='Outlet seconds=* stale=0' }
    }
    if ($Tank) {
        $Checks+="Tank 100 x 75 drive=$([int](!$NoSlosh)) sides=1 ray=$([int]$RayTracing.IsPresent)"
        if ($FixedView) { $Checks+='Stroke seconds=* stale=0' }
    }
    if ($Scene -eq 'Creek' -and
        ($Trace -notmatch 'WaterLab: Creek supply=(\d+\.\d+) demand=(\d+\.\d+)\s' -or
        [math]::Abs([double]$Matches[1]-1.75) -gt .00001 -or
        [math]::Abs([double]$Matches[2]-1.75) -gt .00001)) {
        throw "Creek expects a 1.75 m3/s source and drain in $Log"
    }
    if ($Scene -eq 'Falls') { $Checks+='Falls flow=' }
    if ($Scene -eq 'Inlet') { $Checks+='Inlet supply=' }
    if ($InputPercent -and ($Trace -notmatch "WaterLab: r\.ScreenPercentage=$InputPercent(\.0+)?\s" -or
        $Trace -notmatch 'WaterLab: r\.DynamicRes\.OperationMode=0\s')) { throw "Expected fixed $InputPercent% input in $Log" }
    if ($TsrHistory -and ($Trace -notmatch "WaterLab: r\.TSR\.History\.ScreenPercentage=$TsrHistory(\.0+)?\s" -or
        $Trace -notmatch 'WaterLab: r\.AntiAliasingMethod=4\s')) { throw "Expected TSR with history $TsrHistory in $Log" }
    if ($Scene -eq 'Survey') {
        if ($Buoy) { $Checks+="Flotation mass=* points=4 * resident=$([int](!$Portable))" }
        $Checks+="Launch load=$([int](!$NoLoad))"
        if ($Portable) {
            if ($Trace -notmatch 'WaterLab: Portable hull y=([-\d.]+) z=([-\d.]+) pitch=([-\d.]+) roll=([-\d.]+)' -or
                [math]::Abs([double]$Matches[1]) -gt 5.51 -or [math]::Abs([double]$Matches[2]) -gt 1 -or
                [math]::Abs([double]$Matches[3]) -gt 45 -or [math]::Abs([double]$Matches[4]) -gt 45) {
                throw "Missing or invalid portable hull transform in $Log"
            }
        }
        $Spray=[int](!$NoLoad -and !$NoSpray -and !$Portable)
        if ($Trace -notmatch "WaterLab: Launch load=[01] .* spray=$Spray") { throw "Check survey spray in $Log" }
    }
    if ($Scene -in 'Shore','Inlet','Survey') {
        $Checks+="Waves $Waves, sunset=$([int]$Sunset.IsPresent)"
        if (!$Sunset) {
            $Checks+=if ($MobilePreview) { 'Sky Captured coast' } else { 'Sky /Game/WaterLab/Scans/secluded_beach' }
        }
        if ($Sunset -or $Reel -or $FilmSunset) { $Checks+='Sky /Game/WaterLab/Scans/qwantani_sunset_puresky' }
    }
    foreach ($Check in $Checks) {
        if ($Trace -notlike "*WaterLab: $Check*") { throw "Missing $Check in $Log" }
    }
    if ($Trace -match 'Failed to compile Material|missing usage flag (Nanite|InstancedStaticMeshes)|missing the usage flag bUsedWithInstancedStaticMeshes|Assertion failed|Ensure condition failed|LogLoad: Error:|LogEnhancedInput: Error:|LogTemp: Error:') {
        throw "See $Log"
    }
}
