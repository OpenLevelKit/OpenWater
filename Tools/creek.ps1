[CmdletBinding()]
param(
    [ValidateSet('Play','Compare','Reel','Capture','Profile','Effects','Swash')][string]$Action='Play',
    [ValidateSet('Creek','Shore')][string]$Scene='Creek',
    [ValidateRange(90,3600)][int]$Frame,
    [string]$EngineRoot=$env:UE_59_ROOT,
    [ValidateRange(0,3)][int]$Camera=0,
    [ValidateRange(0,2)][int]$Optics=0,
    [ValidateRange(32,512)][int[]]$Widths=@(64,128,192,256,512),
    [switch]$SkipBuild
)
$ErrorActionPreference='Stop'
Push-Location "$PSScriptRoot/.."
try {
    if (!$EngineRoot) {
        $EngineRoot=(Get-ItemProperty 'HKCU:\Software\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue).'5.9'
    }
    if (!$EngineRoot) { $EngineRoot="$env:ProgramFiles\Epic Games\UE_5.9" }
    if (!$SkipBuild) { & ./Tools/lab.ps1 Build -EngineRoot $EngineRoot }
    if ($Action -eq 'Swash') {
        $Scene='Shore'
        if ($Camera -or $Optics -or $Frame) { throw 'Swash uses the default view and an automatic capture schedule.' }
    }
    $Bin="$EngineRoot\Engine\Binaries\Win64"
    $Options=@("$PWD\WaterLab.uproject","-game","-NoLiveCoding","-Windowed","-ResX=1920","-ResY=1080","-WaterShowcase","-WaterCamera=$Camera","-WaterOptics=$Optics")
    $Movie="OpenWater.mp4"
    $Proxies=369
    if ($Scene -eq 'Shore') {
        $Options+='-WaterShore'
        $Movie="OpenWaterShore.mp4"
        $Proxies=379
        if (!$PSBoundParameters.ContainsKey('Widths')) { $Widths=@(128,192,256,384,512) }
    }
    if ($Frame) { $Options+="-WaterFrame=$Frame" }
    if ($Action -eq 'Play') {
        & "$Bin\UnrealEditor.exe" @Options
        return
    }
    New-Item -ItemType Directory -Force build/$Scene | Out-Null
    $Options+=@("-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False","-RenderOffscreen","-unattended","-NoCrashDialog","-nosound","-UseFixedTimeStep","-FPS=30","-stdout","-FullStdOutLogOutput")
    if ($Action -eq 'Swash') {
        New-Item -ItemType Directory -Force Saved/ShoreSeries | Out-Null
        $Start=[DateTime]::UtcNow
        & "$Bin\UnrealEditor-Cmd.exe" @Options -WaterSwash > build/Shore/Swash.log 2>&1
        if ($LASTEXITCODE) { throw 'See build/Shore/Swash.log' }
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
        & "$Bin\UnrealEditor-Cmd.exe" @Options -WaterReel > build/$Scene/reel.log 2>&1
        if ($LASTEXITCODE -or @(Get-ChildItem Saved/${Scene}Film -Filter 'Frame????.png' | Where-Object LastWriteTimeUtc -ge $Start).Count -ne 480) {
            throw "Expected 480 frames. Check build/$Scene/reel.log"
        }
        ffmpeg -v error -y -framerate 30 -i Saved/${Scene}Film/Frame%04d.png -frames:v 480 -c:v libx264 -threads 8 -crf 16 -preset medium -pix_fmt yuv420p -movflags +faststart build/$Scene/$Movie
        if ($LASTEXITCODE) { throw 'ffmpeg failed' }
        Get-Item build/$Scene/$Movie
        return
    }
    if ($Action -eq 'Profile') {
        foreach ($Width in $Widths) {
            $Log="build/$Scene/profile-$Width.log"
            & "$Bin\UnrealEditor-Cmd.exe" @Options -WaterProfile "-WaterWidth=$Width" -csvGpuStats -csvCaptureFrames=360 -csvCategories=GPU > $Log 2>&1
            if ($LASTEXITCODE) { throw "Check $Log" }
            $Trace=Get-Content $Log -Raw
            if ($Trace -notmatch 'WaterLab: Profile scheduled=([0-9.]+) seconds=([0-9.]+)' -or
                [Math]::Abs([double]$Matches[1]-[double]$Matches[2]) -gt .001) { throw "Solver behind schedule in $Log" }
            if (!$Trace.Contains("WaterLab: Nanite proxies $Proxies/$Proxies, resident=1") -or
                !$Trace.Contains("WaterLab: Grid $Width x") -or
                $Trace -notmatch 'Writing CSV to file\s*:\s*([^\r\n]+\.csv)') { throw "Invalid capture in $Log" }
            $File=$Matches[1].Trim()
            if (![System.IO.Path]::IsPathRooted($File)) { $File=Join-Path $Bin $File }
            python Tools/profile.py $File $Width "build/$Scene/profile-$Width.json"
            if ($LASTEXITCODE) { throw "Missing GPU stats for grid width $Width" }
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
        $Log="build/$Scene/$Name.log"
        $Start=[DateTime]::UtcNow
        & "$Bin\UnrealEditor-Cmd.exe" @Options @Extra -WaterCapture > $Log 2>&1
        if ($LASTEXITCODE -or (Get-Item Saved/$Scene.png).LastWriteTimeUtc -lt $Start) { throw "Check $Log" }
        $Trace=Get-Content $Log -Raw
        $Expected=if ($Name -eq 'Fallback') {0} else {$Proxies}
        $Mode=if ($Name -eq 'SSR') {3} elseif ($Name -eq 'NoReflections') {0} else {1}
        $GI=if ($Name -eq 'NoGI') {0} else {1}
        $Checks=@("r.DynamicGlobalIlluminationMethod=1","r.Nanite=1","Nanite proxies $Expected/$Proxies, resident=1","r.Lumen.DiffuseIndirect.Allow=$GI","r.Water.SingleLayer.Reflection=$Mode","r.Lumen.Reflections.Allow=1","r.ReflectionMethod=1")
        foreach ($Check in $Checks) {
            if (!$Trace.Contains("WaterLab: $Check")) { throw "Missing $Check in $Log" }
        }
        if ($Trace -match 'Failed to compile Material|missing usage flag Nanite|Assertion failed|Ensure condition failed|LogTemp: Error:') { throw "See $Log" }
        Copy-Item Saved/$Scene.png "build/$Scene/$Name.png"
        Write-Output "Verified $Name"
    }
    if ($Action -eq 'Compare') {
        $Page=Get-Content Tools/compare.html -Raw -Encoding UTF8
        if ($Scene -eq 'Shore') {
            $Page=$Page.Replace('Forest Creek','Tidepool Cove').Replace('rocks and fallen timber','the rocks')
            $Page=$Page.Replace('</select>','<option value="NoWind">Wind waves off</option></select>')
        }
        Set-Content -Path "build/$Scene/compare.html" -Encoding UTF8 -Value $Page
        Get-Item build/$Scene/compare.html
    }
} finally { Pop-Location }
