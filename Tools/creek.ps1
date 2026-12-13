[CmdletBinding()]
param(
    [ValidateSet('Play','Compare','Reel','Capture','Profile','Effects','Swash','Delivery')][string]$Action='Play',
    [ValidateSet('Creek','Shore','Falls')][string]$Scene='Creek',
    [ValidateSet('Rolling','Oblique','Gentle','Short','Off')][string]$Waves='Rolling',
    [switch]$Sunset,
    [ValidateSet(1080,1440,2160)][int]$Height=1080,
    [ValidateRange(90,3600)][int]$Frame,
    [string]$EngineRoot=$env:UE_59_ROOT,
    [ValidateRange(0,3)][int]$Camera=0,
    [ValidateRange(0,2)][int]$Optics=0,
    [ValidateRange(1,100)][int]$Runs=1,
    [ValidateRange(32,512)][int[]]$Widths=@(64,128,192,256,512),
    [switch]$SkipBuild
)
$ErrorActionPreference='Stop'
Push-Location "$PSScriptRoot/.."
try {
    $EngineRoot=& "$PSScriptRoot/engine.ps1" -Root $EngineRoot
    if (!$SkipBuild) { & ./Tools/lab.ps1 Build -EngineRoot $EngineRoot }
    if ($Action -in 'Swash','Delivery') {
        $Scene=if ($Action -eq 'Swash') { 'Shore' } else { 'Falls' }
        if ($Camera -or $Optics -or $Frame -or $Sunset -or $Waves -ne 'Rolling') { throw "$Action uses the default view and an automatic capture schedule." }
    }
    if ($Action -ne 'Delivery' -and !$PSBoundParameters.ContainsKey('Scene') -and ($Sunset -or $PSBoundParameters.ContainsKey('Waves'))) { $Scene='Shore' }
    if ($Scene -ne 'Shore' -and ($Sunset -or $PSBoundParameters.ContainsKey('Waves'))) { throw 'Sunset and Waves require Shore.' }
    if ($Height -ne 1080 -and $Action -notin 'Profile','Play','Capture') { throw 'Only Profile, Capture and Play take custom heights.' }
    # Normalize case for log checks and keep custom runs away from reference images.
    $Scene=if ($Scene -eq 'Shore') { 'Shore' } elseif ($Scene -eq 'Falls') { 'Falls' } else { 'Creek' }
    if ($Runs -ne 1 -and $Action -ne 'Profile') { throw 'Runs applies to Profile.' }
    $SizeX=[int]($Height*16/9)
    $Bin="$EngineRoot\Engine\Binaries\Win64"
    $Options=@("$PWD\WaterLab.uproject","-game","-NoLiveCoding","-Windowed","-ResX=$SizeX","-ResY=$Height","-WaterShowcase","-WaterCamera=$Camera","-WaterOptics=$Optics")
    $Movie="OpenWater.mp4"
    if ($Scene -eq 'Shore') {
        $Options+=@('-WaterShore',"-WaterWaves=$Waves")
        if ($Sunset) { $Options+='-WaterSunset' }
        $Movie="OpenWaterShore.mp4"
        if (!$PSBoundParameters.ContainsKey('Widths')) { $Widths=@(128,192,256,384,512) }
    }
    if ($Scene -eq 'Falls') {
        $Options+='-WaterFalls'
        $Movie="OpenWaterFalls.mp4"
        if (!$PSBoundParameters.ContainsKey('Widths')) { $Widths=@(128,192,288,384,512) }
    }
    if ($Frame) { $Options+="-WaterFrame=$Frame" }
    if ($Action -eq 'Play') {
        & "$Bin\UnrealEditor.exe" @Options
        return
    }
    $OutputDir="build/$Scene"
    if ($Sunset) { $OutputDir+='/Sunset' }
    if ($Waves -ne 'Rolling') { $OutputDir+="/$Waves" }
    if ($Height -ne 1080) { $OutputDir+="/${Height}p" }
    if ($Action -eq 'Capture') {
        if ($Camera) { $OutputDir+="/Camera$Camera" }
        if ($Optics) { $OutputDir+="/Optics$Optics" }
        if ($Frame) { $OutputDir+="/Frame$Frame" }
    }
    New-Item -ItemType Directory -Force $OutputDir | Out-Null
    . "$PSScriptRoot/render_checks.ps1"
    $Settings=@{Scene=$Scene; Height=$Height; Sunset=$Sunset; Waves=$Waves}
    $Options+='-ForceRes'
    $Options+=@("-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False","-RenderOffscreen","-unattended","-NoCrashDialog","-nosound","-UseFixedTimeStep","-FPS=30","-stdout","-FullStdOutLogOutput")
    if ($Action -eq 'Delivery') {
        New-Item -ItemType Directory -Force Saved/FallsSeries | Out-Null
        $Start=[DateTime]::UtcNow
        & "$Bin\UnrealEditor-Cmd.exe" @Options -WaterDelivery '-WaterPourSeconds=2.5' > build/Falls/Delivery.log 2>&1
        if ($LASTEXITCODE) { throw 'See build/Falls/Delivery.log' }
        Assert-WaterLabRender @Settings -Log build/Falls/Delivery.log
        foreach ($Index in 12,45,60,90,105,150) {
            $Path='Saved/FallsSeries/Frame{0:D4}.png' -f $Index
            if ((Get-Item -LiteralPath $Path).LastWriteTimeUtc -lt $Start) { throw "Stale $Path" }
        }
        # Check the shelf from the end of the high moving shot, where a
        # projecting rock can look detached in front of the falling sheet.
        $Start=[DateTime]::UtcNow
        $EndShot=@($Options | Where-Object {$_ -notlike '-WaterCamera=*'})
        & "$Bin\UnrealEditor-Cmd.exe" @EndShot -WaterCapture -WaterShotEnd '-WaterCamera=2' '-WaterFrame=299' > build/Falls/Shelf.log 2>&1
        if ($LASTEXITCODE -or (Get-Item Saved/Falls.png).LastWriteTimeUtc -lt $Start) { throw 'See build/Falls/Shelf.log' }
        Assert-WaterLabRender @Settings -Log build/Falls/Shelf.log
        Copy-Item Saved/Falls.png build/Falls/Shelf.png
        python Tools/check_falls.py
        if ($LASTEXITCODE) { throw 'Delivery regression failed' }
        return
    }
    if ($Action -eq 'Swash') {
        New-Item -ItemType Directory -Force Saved/ShoreSeries | Out-Null
        $Start=[DateTime]::UtcNow
        & "$Bin\UnrealEditor-Cmd.exe" @Options -WaterSwash > build/Shore/Swash.log 2>&1
        if ($LASTEXITCODE) { throw 'See build/Shore/Swash.log' }
        Assert-WaterLabRender @Settings -Log build/Shore/Swash.log
        foreach ($Index in 4..13) {
            $Path='Saved/ShoreSeries/Frame{0:D4}.png' -f ($Index*45)
            if ((Get-Item -LiteralPath $Path).LastWriteTimeUtc -lt $Start) { throw "Stale $Path" }
        }
        python Tools/check_shore.py
        if ($LASTEXITCODE) { throw 'Shore regression failed' }
        return
    }
    if ($Action -eq 'Reel') {
        New-Item -ItemType Directory -Force Saved/${Scene}Film | Out-Null
        $Start=[DateTime]::UtcNow
        if ($Scene -eq 'Creek') { $Options+='-WaterRipple' }
        & "$Bin\UnrealEditor-Cmd.exe" @Options -WaterReel > $OutputDir/reel.log 2>&1
        if ($LASTEXITCODE -or @(Get-ChildItem Saved/${Scene}Film -Filter 'Frame????.png' | Where-Object LastWriteTimeUtc -ge $Start).Count -ne 480) {
            throw "Expected 480 frames. Check $OutputDir/reel.log"
        }
        Assert-WaterLabRender @Settings -Log "$OutputDir/reel.log" -Reel
        ffmpeg -v error -y -framerate 30 -i Saved/${Scene}Film/Frame%04d.png -frames:v 480 -c:v libx264 -threads 8 -crf 16 -preset medium -pix_fmt yuv420p -movflags +faststart $OutputDir/$Movie
        if ($LASTEXITCODE) { throw 'ffmpeg failed' }
        Get-Item $OutputDir/$Movie
        return
    }
    if ($Action -eq 'Profile') {
        $Options+='-ExecCmds=r.ScreenPercentage 100,r.DynamicRes.OperationMode 0'
        foreach ($Width in $Widths) {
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
                    !$Trace.Contains("WaterLab: Grid $Width x") -or
                    $Trace -notmatch 'Writing CSV to file\s*:\s*([^\r\n]+\.csv)') { throw "Invalid capture in $Log" }
                $File=$Matches[1].Trim()
                if (![System.IO.Path]::IsPathRooted($File)) { $File=Join-Path $Bin $File }
                python Tools/profile.py $File $Width "$Prefix.json" $Log
                if ($LASTEXITCODE) { throw "Missing GPU stats for grid width $Width" }
                $Records+="$Prefix.json"
            }
            if ($Runs -gt 1) {
                python Tools/profile.py --combine "$Base.json" @Records
                if ($LASTEXITCODE) { throw "Inconsistent runs for width $Width" }
            }
        }
        return
    }
    $Cases=[ordered]@{Lumen=@()}
    if ($Action -eq 'Effects') {
        $Options=@($Options | Where-Object {$_ -notlike '-WaterOptics=*'})
        $Cases=[ordered]@{Clear=@();Ripple=@('-WaterRipple');Tannins=@('-WaterOptics=1');Coffee=@('-WaterOptics=2')}
    }
    if ($Action -eq 'Compare') {
        $Cases['SSR']=@('-ExecCmds=r.Water.SingleLayer.Reflection 3')
        $Cases['NoReflections']=@('-ExecCmds=r.Water.SingleLayer.Reflection 0')
        $Cases['NoGI']=@('-ExecCmds=r.Lumen.DiffuseIndirect.Allow 0')
        $Cases['Fallback']=@('-WaterFallback')
        if ($Scene -eq 'Shore') { $Cases['NoWind']=@('-WaterNoWind') }
    }
    foreach ($Name in $Cases.Keys) {
        $Extra=$Cases[$Name]
        $Log="$OutputDir/$Name.log"
        $Start=[DateTime]::UtcNow
        & "$Bin\UnrealEditor-Cmd.exe" @Options @Extra -WaterCapture > $Log 2>&1
        if ($LASTEXITCODE -or (Get-Item Saved/$Scene.png).LastWriteTimeUtc -lt $Start) { throw "Check $Log" }
        Assert-WaterLabRender @Settings -Log $Log -Variant $Name
        Copy-Item Saved/$Scene.png "$OutputDir/$Name.png"
        Write-Output "Verified $Name"
    }
    if ($Action -eq 'Compare') {
        $Page=Get-Content Tools/compare.html -Raw -Encoding UTF8
        if ($Scene -eq 'Shore') {
            $Page=$Page.Replace('Forest Creek','Tidepool Cove').Replace('pines, rocks and fallen timber','pines and rocks')
            $Page=$Page.Replace('</select>','<option value="NoWind">Wind waves off</option></select>')
        }
        if ($Scene -eq 'Falls') { $Page=$Page.Replace('Forest Creek','Fern Falls') }
        Set-Content -Path "$OutputDir/compare.html" -Encoding UTF8 -Value $Page
        Get-Item $OutputDir/compare.html
    }
} finally { Pop-Location }
