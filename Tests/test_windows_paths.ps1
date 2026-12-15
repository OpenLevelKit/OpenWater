# Exercise the same Win64 path mapping that build, cook and BuildPlugin use.
$ErrorActionPreference='Stop'
. "$PSScriptRoot/../Tools/windows_paths.ps1"

$Folder=Join-Path ([IO.Path]::GetTempPath()) ('ow-test-'+[guid]::NewGuid().ToString('N'))
$Engine=Join-Path $Folder 'Engine install'
$Project=Join-Path $Folder 'Project checkout'
$Trial=@{Drive=''}
try {
    New-Item -ItemType Directory -Path $Engine,$Project | Out-Null
    [IO.File]::WriteAllText("$Engine\engine.txt","engine")
    [IO.File]::WriteAllText("$Project\project.txt","project")
    foreach ($Fail in $false,$true) {
        $Trial.Drive=''
        try {
            Invoke-WaterLabBuildPaths -EngineRoot $Engine -ProjectRoot $Project -Command {
                param($UE,$Lab)
                $Trial.Drive=[IO.Path]::GetPathRoot($UE)
                if ($UE -notmatch '^[P-Y]:\\UE$' -or $Lab -ne "$($Trial.Drive)WaterLab" -or
                    [IO.File]::ReadAllText("$UE\engine.txt") -ne 'engine' -or
                    [IO.File]::ReadAllText("$Lab\project.txt") -ne 'project') {
                    throw 'The temporary paths did not map the project and engine.'
                }
                if ($Fail) { throw 'Simulated failure' }
            }
            if ($Fail) { throw 'Lost the build failure.' }
        } catch {
            if (!$Fail -or $_.Exception.Message -ne 'Simulated failure') { throw }
        }
        if (!$Trial.Drive -or [IO.Directory]::Exists($Trial.Drive)) {
            throw 'The temporary drive survived the build.'
        }
        if ([IO.File]::ReadAllText("$Project\project.txt") -ne 'project' -or
            [IO.File]::ReadAllText("$Engine\engine.txt") -ne 'engine') {
            throw 'The build changed the original directories.'
        }
    }
    Write-Output 'Verified neutral build paths and cleanup after success and failure.'
} finally {
    [IO.File]::Delete("$Engine\engine.txt")
    [IO.File]::Delete("$Project\project.txt")
    foreach ($Dir in $Engine,$Project,$Folder) {
        if ([IO.Directory]::Exists($Dir)) { [IO.Directory]::Delete($Dir,$false) }
    }
}
