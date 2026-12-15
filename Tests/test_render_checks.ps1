# Exercise the graphics log checks without an Unreal Engine installation.
$ErrorActionPreference='Stop'
. "$PSScriptRoot/../Tools/render_checks.ps1"

$LogFile=New-TemporaryFile
try {
    $D3D='LogRHI: RHI D3D12 with Feature Level SM6 is supported and will be used.'
    function Test-BackendLog([string]$Body,[bool]$Expected,[hashtable]$Options=@{}) {
        Set-Content -LiteralPath $LogFile.FullName -Value $Body -Encoding utf8
        $Passed=$true
        try { Assert-WaterLabBackend -Log $LogFile.FullName @Options }
        catch { $Passed=$false }
        if ($Passed -ne $Expected) { throw "Incorrect graphics log result for $Body" }
    }

    Test-BackendLog $D3D $true
    Test-BackendLog $D3D $false @{SM5=$true}
    foreach ($Invalid in @(
        @{Action='Reel'}, @{Action='Reel'; SampleFrames=0; Vulkan=$true},
        @{Action='Reel'; SampleFrames=0; MobilePreview=$true}, @{Action='Reel'; SampleFrames=0; RayTracing=$true},
        @{Action='Capture'; Vulkan=$true}, @{Action='Capture'; MobilePreview=$true},
        @{Action='Capture'; RayTracing=$true}, @{Action='Profile'}
    )) {
        try {
            & "$PSScriptRoot/../Tools/creek.ps1" -Packaged @Invalid
            throw 'Accepted an unsupported packaged capture.'
        } catch {
            if ($_.Exception.Message -notlike 'Packaged uses the staged Windows D3D12 game*') { throw }
        }
    }
    $Mobile=$D3D.Replace('D3D12','D3D11').Replace('SM6','ES3_1')
    Test-BackendLog $Mobile $true @{MobilePreview=$true}
    Test-BackendLog $Mobile $false @{SM5=$true}
    Test-BackendLog $D3D $false @{MobilePreview=$true}
    Test-BackendLog 'LogRHI: Checking if RHI D3D12 with Feature Level SM6 is supported by your system.' $false
    Test-BackendLog ($D3D.Replace('D3D12','D3D11').Replace('SM6','SM5')) $true @{SM5=$true}
    Test-BackendLog "$D3D`nLogRHI: Error: Missing copy source flag on a buffer" $false
    Test-BackendLog "$D3D`nLogD3D12RHI: Error: GPU crash detected" $false
    $Vk=$D3D.Replace('D3D12','Vulkan')
    Test-BackendLog $Vk $true @{Vulkan=$true}
    Test-BackendLog $Vk $false
    Test-BackendLog "$Vk`nLogVulkanRHI: Warning: ** LEAK 001" $false @{Vulkan=$true}
    Test-BackendLog "$Vk`nLogVulkanRHI: Fatal: Device lost" $false @{Vulkan=$true}
    $ExitLine='LogCore: Engine exit requested (reason: Win RequestExit)'
    $Unfreed='LogVulkanRHI: Warning: FVulkanSubresourceAllocator 0001 has unfreed Buffer resources'
    Test-BackendLog "$Vk`n$Unfreed" $false @{Vulkan=$true}
    Test-BackendLog "$Vk`n$Unfreed`n$ExitLine`n$Unfreed" $false @{Vulkan=$true}
    Test-BackendLog "$Vk`n$ExitLine`n$Unfreed" $true @{Vulkan=$true} 3>$null
    Test-BackendLog "$Vk`n$ExitLine`n$Unfreed`nLogVulkanRHI: Warning: ** LEAK 001" $false @{Vulkan=$true}
    function Test-PortableLog([string]$Body,[bool]$Expected,[string]$Scene='Creek',[hashtable]$Options=@{}) {
        Set-Content -LiteralPath $LogFile.FullName -Value $Body -Encoding utf8
        $Passed=$true
        $Waves=if ($Scene -eq 'Survey') { 'Off' } else { 'Rolling' }
        try { Assert-WaterLabRender -Log $LogFile.FullName -Scene $Scene -Waves $Waves -Portable -MobilePreview -FixedView @Options }
        catch { $Passed=$false }
        if ($Passed -ne $Expected) { throw "Incorrect portable renderer result for $Body" }
    }
    $PortableTrace=@"
$Mobile
WaterLab: Mobile deferred=1 fetch=0 fallback=1 hdr=1
WaterLab: Mobile distortion enabled=0 active=0
WaterLab reset view at tick 64
WaterLab first view ready at tick 192 after 160 steady frames
WaterLab: Solver FirstOrder
WaterLab: View Creek 1920 x 1080,
WaterLab: Creek supply=1.750000020 demand=1.749999998
WaterLab: Nanite wet instances 0/369, resident=0
WaterLab: r.Water.SingleLayer=1
WaterLab: Nanite pines 0/92
WaterLab: Grid 64 x 48, cell 0.375000 m
WaterLab: Portable active=1 gpu=0 resident=0 seconds=4.500000 litres=40000.00 error=-0.025
"@
    Test-PortableLog $PortableTrace $true
    $Narrow=$PortableTrace.Replace('64 x 48','64 x 32')
    Test-PortableLog $Narrow $false
    Test-PortableLog $Narrow $true Creek @{PortableRows=32}
    $Bending=$PortableTrace.Replace('enabled=0 active=0','enabled=1 active=1')
    Test-PortableLog $Bending $false
    Test-PortableLog $Bending $true Creek @{MobileDistortion=$true}
    Test-PortableLog ($Bending.Replace('enabled=1 active=1','enabled=1 active=0')) $false Creek @{MobileDistortion=$true}
    Test-PortableLog $PortableTrace $false Creek @{MobileDistortion=$true}
    $Full=$PortableTrace.Replace('fallback=1','fallback=0')
    $Full+="`nWaterLab: Mobile SSR camera roughness=0.350`nWaterLab: r.SSR.MaxRoughness=-1`n"
    $Forward=$PortableTrace.Replace('deferred=1','deferred=0')
    Test-PortableLog $Full $false
    Test-PortableLog $Full $true Creek @{MobilePath='Deferred'}
    Test-PortableLog ($Full.Replace('roughness=0.350','roughness=0.6')) $false Creek @{MobilePath='Deferred'}
    Test-PortableLog ($Full.Replace('MaxRoughness=-1','MaxRoughness=0.6')) $false Creek @{MobilePath='Deferred'}
    Test-PortableLog $PortableTrace $false Creek @{MobilePath='Deferred'}
    Test-PortableLog $PortableTrace $false Creek @{MobilePath='Forward'}
    Test-PortableLog $Forward $true Creek @{MobilePath='Forward'}
    Test-PortableLog ($Full.Replace('fetch=0','fetch=1')) $false Creek @{MobilePath='Deferred'}
    Test-PortableLog ($Full.Replace('hdr=1','hdr=0')) $false Creek @{MobilePath='Deferred'}
    Test-PortableLog ($PortableTrace.Replace('Mobile deferred=','missing=')) $false
    $Draw='WaterLab: Scene start on game tick running=1'
    $Worker="LogModuleManager: InternalLoadLibrary: 'AutomationWorker'"
    Test-PortableLog "$Draw`n$Worker`n$PortableTrace" $false
    Test-PortableLog "$Worker`n$Draw`n$PortableTrace" $true
    Test-PortableLog "$Worker`n$($Draw.Replace('running=1','running=0'))`n$PortableTrace" $false
    Test-PortableLog "$Worker`n$Draw`n$PortableTrace`nLogOutputDevice: Error: Ensure condition failed" $false
    Test-PortableLog "$Worker`n$PortableTrace" $false
    Test-PortableLog ($PortableTrace.Replace('supply=1.750000020','supply=1.9125')) $false
    Test-PortableLog ($PortableTrace.Replace('demand=1.749999998','demand=0.0')) $false
    Test-PortableLog ($PortableTrace.Replace('Creek supply','missing')) $false
    Test-PortableLog ($PortableTrace.Replace('reset view','no reset')) $false
    Test-PortableLog ($PortableTrace.Replace('tick 192','tick 193')) $false
    Test-PortableLog ($PortableTrace.Replace('tick 192','tick 193').Replace('tick 64','tick 65')) $false
    Test-PortableLog ($PortableTrace.Replace('active=1','active=0')) $false
    Test-PortableLog ($PortableTrace.Replace('gpu=0','gpu=1')) $false
    Test-PortableLog ($PortableTrace.Replace('4.500000','3.000000')) $false
    Test-PortableLog ($PortableTrace.Replace('-0.025','-50.000')) $false
    Test-PortableLog ($PortableTrace.Replace('40000.00','0')) $false
    Test-PortableLog ($PortableTrace.Replace('64 x 48','32 x 24')) $false
    $ShoreTrace=$PortableTrace.Replace('Creek','Shore').Replace('FirstOrder','Limited').Replace('0/369','0/390').Replace('0/92','0/30').Replace('64 x 48','96 x 72')+@"
`nWaterLab: Sky Captured coast
WaterLab: Waves Rolling, sunset=0
WaterLab: Portable bed wet=5122 damp=33 cells=6912 seconds=4.5 receivers=3
WaterLab: Portable horizon matched=72/72 vertices=1760
"@
    Test-PortableLog $ShoreTrace $true Shore
    Test-PortableLog ($ShoreTrace.Replace('Captured coast','/Game/WaterLab/Scans/secluded_beach')) $false Shore
    Test-PortableLog ($ShoreTrace.Replace('Limited','FirstOrder')) $false Shore
    Test-PortableLog ($ShoreTrace.Replace('receivers=3','receivers=0')) $false Shore
    Test-PortableLog ($ShoreTrace.Replace('cells=6912','cells=6144')) $false Shore
    Test-PortableLog ($ShoreTrace.Replace('72/72','71/72')) $false Shore
    Test-PortableLog ($ShoreTrace.Replace('wet=5122','wet=0')) $false Shore
    Test-PortableLog ($ShoreTrace.Replace('damp=33','damp=2100')) $false Shore
    Test-PortableLog ($ShoreTrace.Replace('6912 seconds=4.5','6912 seconds=4.4')) $false Shore
    $LaunchTrace=$ShoreTrace.Replace('View Shore','View Survey').Replace('Limited','FirstOrder').Replace('Waves Rolling','Waves Off').Replace('tick 64','tick 320').Replace('tick 192','tick 448')+@"
`nWaterLab: Launch load=1 length=2.440 beam=1.000 head=0.235 speed=4.000 spray=0
WaterLab: Portable hull y=2.5000 z=-0.01260 pitch=3.2934 roll=-0.1729
"@
    Test-PortableLog $LaunchTrace $true Survey
    Test-PortableLog ($LaunchTrace.Replace('spray=0','spray=1')) $false Survey
    Test-PortableLog ($LaunchTrace.Replace('z=-0.01260','z=-4')) $false Survey
    $RayTrace=@"
$D3D
LogRendererCore: Ray tracing is enabled.
WaterLab: Solver FirstOrder
WaterLab: View Shore 1920 x 1080,
WaterLab: Nanite wet instances 390/390, resident=1
WaterLab: Nanite pines 30/30
WaterLab: Waves Rolling, sunset=0
WaterLab: Sky /Game/WaterLab/Scans/secluded_beach
WaterLab: r.Shadow.Virtual.Enable=1
WaterLab: r.Shadow.Virtual.NonNanite.UseHZB=0
WaterLab: r.DynamicGlobalIlluminationMethod=1
WaterLab: r.Nanite=1
WaterLab: r.Lumen.DiffuseIndirect.Allow=1
WaterLab: r.Water.SingleLayer=1
WaterLab: r.Water.SingleLayer.Reflection=1
WaterLab: r.Water.SingleLayer.Reflection.Denoising=1
WaterLab: r.Water.SingleLayer.ShadersSupportVSMFiltering=1
WaterLab: r.Water.SingleLayer.VSMFiltering=1
WaterLab: r.Water.SingleLayer.DepthPrepass=1
WaterLab: r.Lumen.Reflections.Allow=1
WaterLab: r.ReflectionMethod=1
WaterLab: r.PathTracing.EnableReferenceAtmosphere=1
WaterLab: r.RayTracing.NonBlockingPipelineCreation=0
WaterLab: r.Lumen.HardwareRayTracing=0
"@
    # The hardware Lumen preference can be on while project ray tracing is off.
    $Software=$RayTrace.Replace('Ray tracing is enabled.', 'Ray tracing is disabled.').Replace('HardwareRayTracing=0','HardwareRayTracing=1')
    $Fixture=$Software.Replace("Shore","Creek").Replace('390/390','369/369').Replace('30/30','92/92')
    $Pair=@"
$Fixture
WaterLab: Creek supply=1.75 demand=1.75
WaterLab reset view at tick 64
WaterLab first view ready at tick 192 after 160 steady frames
WaterLab: Paired basins 100 x 75 closed=0 sides=1 ray=0
WaterLab: Outlet seconds=16.0000008 travel=1.0000 balance=0.00000000 stale=0
"@
    function Test-OutletLog([string]$Body,[bool]$Expected,[switch]$Closed) {
        Set-Content -LiteralPath $LogFile.FullName -Value $Body -Encoding utf8
        $Passed=$true
        try { Assert-WaterLabRender -Log $LogFile.FullName -Scene Creek -FixedView -Outlet -ValveClosed:$Closed }
        catch { $Passed=$false }
        if ($Passed -ne $Expected) { throw "Incorrect outlet check for $Body" }
    }
    Test-OutletLog $Pair $true
    Test-OutletLog ($Pair.Replace('Ray tracing is disabled.', 'Ray tracing is enabled.')) $false
    Test-OutletLog ($Pair.Replace('Ray tracing is disabled.', 'missing')) $false
    Test-OutletLog "$Pair`nLogRendererCore: Ray tracing is enabled." $false
    foreach ($Setting in 'ShadersSupportVSMFiltering','VSMFiltering','DepthPrepass','Reflection.Denoising') {
        $Flag="r.Water.SingleLayer.$Setting"
        Test-OutletLog ($Pair.Replace("$Flag=1","$Flag=0")) $false
    }
    Test-OutletLog $Pair $false -Closed
    Test-OutletLog ($Pair.Replace('closed=0','closed=1').Replace('travel=1','travel=0')) $true -Closed
    foreach ($Value in 'Paired basins','sides=1','Outlet seconds=','stale=0') {
        Test-OutletLog ($Pair.Replace($Value,'missing')) $false
    }
    function Test-InputScaleLog([int]$InputScale,[int]$Dynamic,[bool]$Expected,[switch]$HideSurface,[string]$Visible='1',
                                [switch]$BedNormals,[string]$BufferLog,[string]$Stereo) {
        $ScaleLog="$Software`nWaterLab: r.ScreenPercentage=$InputScale`nWaterLab: r.DynamicRes.OperationMode=$Dynamic`n"
        $ScaleLog=$ScaleLog.Replace('r.Water.SingleLayer=1',"r.Water.SingleLayer=$Visible")+$BufferLog
        Set-Content -LiteralPath $LogFile.FullName -Value $ScaleLog -Encoding utf8
        $Passed=$true
        $Extra=@{}
        if ($Stereo) { $Extra.Stereo=$Stereo }
        try { Assert-WaterLabRender -Log $LogFile.FullName -Scene Shore -InputPercent 50 -HideSurface:$HideSurface -BedNormals:$BedNormals @Extra }
        catch { $Passed=$false }
        if ($Passed -ne $Expected) { throw "Incorrect input scale result for $InputScale, dynamic mode $Dynamic" }
    }
    Test-InputScaleLog 50 0 $true
    $Eyes="LogInit: Command Line: -game -emulatestereo`nLogInit: XR: Instanced Stereo Rendering is Enabled"
    Test-InputScaleLog 50 0 $true -Stereo Instanced -BufferLog $Eyes
    Test-InputScaleLog 50 0 $false -Stereo Separate -BufferLog $Eyes
    Test-InputScaleLog 50 0 $false -Stereo Instanced -BufferLog ($Eyes.Replace('-emulatestereo',''))
    Test-InputScaleLog 100 0 $false
    Test-InputScaleLog 50 2 $false
    Test-InputScaleLog 50 0 $true -HideSurface -Visible 0
    Test-InputScaleLog 50 0 $false -HideSurface
    Test-InputScaleLog 50 0 $false -Visible 0
    Test-InputScaleLog 50 0 $false -Visible ''
    $Flag='ShowFlag.VisualizeBuffer = "1"'
    $Target='r.BufferVisualizationTarget = "WorldNormal"'
    $Bed=@{HideSurface=$true;Visible='0';BedNormals=$true}
    Test-InputScaleLog 50 0 $true @Bed -BufferLog "$Flag`n$Target`n"
    Test-InputScaleLog 50 0 $false @Bed -BufferLog $Target
    Test-InputScaleLog 50 0 $false @Bed -BufferLog $Flag
    Test-InputScaleLog 50 0 $false @Bed -BufferLog "$Flag`nr.BufferVisualizationTarget = `"BaseColor`""
    $Mesh=@"
WaterLab: Displaced ray mesh created in 236 ms
WaterLab: Displaced offshore mesh created in 190 ms
"@
    $Still=@"
WaterLab: Path async shaders=0
WaterLab: r.PathTracing.Denoiser=1
Set new viewmode: PathTracing
WaterLab: Path traced frame=343 samples=96 seconds=11.433334 displaced=1
"@
    function Test-RayLog([string]$Body,[bool]$Expected,[int]$Samples=96,[switch]$Flat,[switch]$Raw) {
        Set-Content -LiteralPath $LogFile.FullName -Value $Body -Encoding utf8
        $Passed=$true
        try { Assert-WaterLabRender -Log $LogFile.FullName -Scene Shore -PathSamples $Samples -RayTracing -CaptureFrame 343 -FlatControl:$Flat -RawPath:$Raw }
        catch { $Passed=$false }
        if ($Passed -ne $Expected) { throw "Incorrect ray tracing result for $Body" }
    }
    $Trace="$RayTrace`n$Mesh`n$Still"
    Test-RayLog $Trace $true
    Test-RayLog "$Trace`nLogRendererCore: Ray tracing is disabled." $false
    Test-RayLog "$Trace`nLogEnhancedInput: Error: [AppendTagsToInputMode] Null player input" $false
    foreach ($Value in 'Ray tracing is enabled','Displaced ray mesh','Displaced offshore mesh','viewmode: PathTracing',
             'Path async shaders=0','PathTracing.Denoiser=1','EnableReferenceAtmosphere=1','samples=96','frame=343','seconds=11.433334','displaced=1','HardwareRayTracing=0','NonBlockingPipelineCreation=0') {
        Test-RayLog ($Trace.Replace($Value,'missing')) $false
    }
    Test-RayLog ($Trace.Replace('seconds=11.433334','seconds=11.399999')) $false
    Test-RayLog "$Trace`nLogRenderer: Ray Tracing PSO is not ready yet, using fallback." $false
    Test-RayLog $Trace $false -Flat
    $FlatTrace="$($Trace.Replace('displaced=1','displaced=0'))`nWaterLab: Disabled wave displacement on 2 grids"
    Test-RayLog $FlatTrace $true -Flat
    Test-RayLog ($FlatTrace.Replace('2 grids','1 grids')) $false -Flat
    $Unfiltered=$Trace.Replace('Denoiser=1','Denoiser=0')
    Test-RayLog $Unfiltered $false -Raw
    Test-RayLog $Unfiltered $false
    $Checked="$Unfiltered`nLogRHI: FValidationRHI on, intercepting D3D12 RHI!"
    Test-RayLog $Checked $true -Raw
    Test-RayLog "$Checked`nLogRHI: Error: RHI validation failed for resource" $false -Raw
    Test-RayLog "$RayTrace`n$Mesh" $false 0
    Test-RayLog "$($RayTrace.Replace('HardwareRayTracing=0','HardwareRayTracing=1'))`n$Mesh" $true 0
    $Folder=New-Item -ItemType Directory -Path ($LogFile.FullName+'.frames')
    $Files=foreach ($Index in 283,284,285) {
        New-Item -ItemType File -Path (Join-Path $Folder.FullName ('Frame{0:D4}.png' -f $Index))
    }
    try {
        $Now=[datetime]::UtcNow
        $Files[0].LastWriteTimeUtc=$Now.AddMinutes(-2)
        $Since=$Now.AddMinutes(-1)
        $Received=Get-WaterLabSequence $Folder.FullName (284..285) $Since $LogFile.Name
        if ($Received.Count -ne 2) { throw 'Expected the two fresh frames' }
        foreach ($Indices in @((283..285),(284..286),@(284))) {
            $Accepted=$true
            try { Get-WaterLabSequence $Folder.FullName $Indices $Since $LogFile.Name | Out-Null }
            catch { $Accepted=$false }
            if ($Accepted) { throw "Accepted stale, missing or extra frames for $Indices" }
        }
        $Files[1].LastWriteTimeUtc=$Now.AddMinutes(-2)
        $Result=Get-WaterLabSequence $Folder.FullName @(285) $Since $LogFile.Name
        if ($Result.Name -ne 'Frame0285.png') { throw 'Expected one sample' }
    } finally {
        Remove-Item -LiteralPath $Files.FullName
        Remove-Item -LiteralPath $Folder.FullName
    }
    Write-Output 'Graphics log checks passed'
} finally {
    Remove-Item -LiteralPath $LogFile.FullName
}
