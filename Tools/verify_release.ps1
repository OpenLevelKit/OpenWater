# Recheck the four candidates and their SHA-256 receipt without uploading anything.
[CmdletBinding()]
param([string]$EngineRoot=$env:UE_59_ROOT, [string]$Folder, [switch]$Record)
$ErrorActionPreference='Stop'
$EngineRoot=& "$PSScriptRoot/engine.ps1" -Root $EngineRoot
$Mode=if ($Record) { 'record' } else { 'verify' }
$Options=@($Mode)
if ($Folder) { $Options+=$Folder }
python "$PSScriptRoot/package_windows.py" @Options --unreal-pak "$EngineRoot\Engine\Binaries\Win64\UnrealPak.exe"
if ($LASTEXITCODE) { throw 'Release checks failed. Do not publish these files.' }
