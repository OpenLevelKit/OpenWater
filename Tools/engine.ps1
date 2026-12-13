# Resolve a specific 5.9 install consistently for every WaterLab command.
param([string]$Root=$env:UE_59_ROOT)
$ErrorActionPreference='Stop'
if (!$Root) {
    $Root=(Get-ItemProperty 'HKCU:\Software\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue).'5.9'
}
if (!$Root) { $Root="$env:ProgramFiles\Epic Games\UE_5.9" }
if (!(Test-Path -LiteralPath "$Root\Engine\Binaries\Win64\UnrealEditor-Cmd.exe")) {
    throw "No Unreal Editor in '$Root'. Set UE_59_ROOT to the folder that contains Engine."
}
(Resolve-Path -LiteralPath $Root).Path
