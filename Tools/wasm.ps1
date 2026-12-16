# Produce a browser candidate from tracked inputs. This script never publishes.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$OutputFolder,
    [string]$SdkRoot=$env:WASM_EMSDK_ROOT,
    [string]$EngineRoot=$env:UE_59_ROOT,
    [string]$Python='python'
)
$ErrorActionPreference='Stop'
. "$PSScriptRoot/windows_paths.ps1"
. "$PSScriptRoot/verification.ps1"

$EngineRoot=& "$PSScriptRoot/engine.ps1" -Root $EngineRoot
if (!$SdkRoot) { throw 'Set WASM_EMSDK_ROOT to the SDK selected for Unreal Engine 5.9.' }
$SdkRoot=(Get-Item -LiteralPath $SdkRoot).FullName
$OutputFolder=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputFolder)
if (Test-Path -LiteralPath $OutputFolder) { throw 'Choose a new release folder.' }
$Package=Join-Path $PSScriptRoot 'package_wasm.py'
$Reports=Join-Path "$PSScriptRoot/../build" ("browser-"+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $Reports | Out-Null
$OldEnvironment=@{}
foreach ($Key in 'WASM_EMSDK_ROOT','USERNAME','USER','UE-LocalDataCachePath') {
    $OldEnvironment[$Key]=[Environment]::GetEnvironmentVariable($Key,'Process')
}
function Restore-BuildEnvironment {
    foreach ($Key in $OldEnvironment.Keys) {
        [Environment]::SetEnvironmentVariable($Key,$OldEnvironment[$Key],'Process')
    }
}
& $Python -c 'import brotli, playwright.sync_api'
if ($LASTEXITCODE) { throw 'Install the browser check dependencies in the selected Python environment.' }
Write-Output ("Private logs and symbols in build/"+(Split-Path -Leaf $Reports))
Invoke-WaterLabVerification -Purpose Wasm -Command {
    param($Work)
    $Lab=Join-Path $Work 'WaterLab'
    & $Python $Package inputs $Lab
    if ($LASTEXITCODE) { throw 'Could not prepare the isolated project.' }
    $Cache=Join-Path $Work 'Cache'
    New-Item -ItemType Directory -Path $Cache | Out-Null
    try {
        $env:WASM_EMSDK_ROOT=$SdkRoot
        $env:USERNAME='builder'
        $env:USER='builder'
        Set-Item -LiteralPath 'Env:UE-LocalDataCachePath' -Value $Cache
        & "$EngineRoot/Engine/Binaries/DotNET/UnrealBuildTool/UnrealBuildTool.exe" -Mode=ValidatePlatforms -Platforms=Wasm *> "$Reports/sdk.log"
        if ($LASTEXITCODE -or !(Select-String -LiteralPath "$Reports/sdk.log" -SimpleMatch 'Wasm VALID' -Quiet)) {
            throw 'Check the Wasm SDK version and installation.'
        }
        Invoke-WaterLabBuildPaths -EngineRoot $EngineRoot -ProjectRoot $Lab -Command {
            param($Root,$Project)
            $Build="$Root\Engine\Build\BatchFiles"
            $UProject="-Project=$Project\WaterLab.uproject"
            Write-Output 'Building Wasm Shipping and the Windows cook host'
            & "$Build\Build.bat" WaterLab Wasm Shipping $UProject -WaitMutex -MaxParallelActions=6 -NoUBA *> "$Reports/game.log"
            if ($LASTEXITCODE) { throw 'Wasm Shipping build failed.' }
            & "$Build\Build.bat" WaterLabEditor Win64 Development $UProject -WaitMutex -MaxParallelActions=6 -NoUBA *> "$Reports/editor.log"
            if ($LASTEXITCODE) { throw 'Windows cook host build failed.' }

            # Disable exclusions and fast-track transfer compression only on the control copy.
            $Config="$Lab\Platforms\Wasm\Config"
            $Rules="$Config\WasmPakFileRules.ini"
            $Settings="$Config\WasmEngine.ini"
            $Original=[IO.File]::ReadAllBytes($Rules)
            $OriginalSettings=[IO.File]::ReadAllBytes($Settings)
            foreach ($Pass in 'Control','Shipping') {
                if ($Pass -eq 'Control') {
                    [IO.File]::WriteAllText($Rules,'; No project exclusions')
                    $Quick=[IO.File]::ReadAllText($Settings).Replace('BrotliQualityRelease=11','BrotliQualityRelease=6')
                    [IO.File]::WriteAllText($Settings,$Quick)
                } else {
                    [IO.File]::WriteAllBytes($Rules,$Original)
                    [IO.File]::WriteAllBytes($Settings,$OriginalSettings)
                }
                Write-Output "Cooking Wasm $Pass"
                $Cook='-unattended -nopause -nosplash -nullrhi -SkipZenStore -DDC=(InstalledEnginePak,Local)'
                & "$Build\RunUAT.bat" BuildCookRun $UProject -platform=Wasm -clientconfig=Shipping -NoP4 -NoCompileEditor `
                    -skipbuild -cook '-map=/Engine/Maps/Entry' -stage -pak -iostore -package -archive `
                    "-archivedirectory=$Work\$Pass" -unattended -nopause -nosplash -utf8output `
                    "-AdditionalCookerOptions=$Cook" *> "$Reports/$Pass.log"
                if ($LASTEXITCODE) { throw "Wasm $Pass cook failed." }
            }
        }
    } finally {
        Restore-BuildEnvironment
    }
    Copy-Item -LiteralPath "$Work/Shipping/Wasm-Debug/WaterLab/Binaries/Wasm/WaterLab-Wasm-Shipping.js.symbols" -Destination $Reports
    & $Python $Package record --stage "$Work/Shipping/Wasm" --reference "$Work/Control/Wasm" `
        --folder $OutputFolder --engine $EngineRoot --sdk $SdkRoot
    if ($LASTEXITCODE) { throw 'Wasm verification failed.' }
}
