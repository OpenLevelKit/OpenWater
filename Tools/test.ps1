$ErrorActionPreference = 'Stop'
Push-Location "$PSScriptRoot/.."
try {
    $vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (!$vs) { throw 'Install MSVC x64 build tools.' }
    New-Item -ItemType Directory -Force build | Out-Null
    & cmd.exe /d /c "call `"$vs\Common7\Tools\VsDevCmd.bat`" -arch=x64 -no_logo && cl /nologo /O2 /W4 /WX /EHsc /std:c++20 /IPlugins\OpenWater\Source\OpenWater\Public Tests\water.cpp /Fo:build\water.obj /Fe:build\water.exe"
    if ($LASTEXITCODE) { throw 'Compilation failed' }
    & .\build\water.exe
    if ($LASTEXITCODE) { throw 'Regression failed' }
    $Channel = & .\build\water.exe river 96x24 60 | ConvertFrom-Json
    if ($LASTEXITCODE -or $Channel.width -ne 96 -or $Channel.height -ne 24 -or
        $Channel.steps -lt 60 -or $Channel.max_relative_error -gt 2e-5) {
        throw 'Explicit channel dimensions or water balance failed'
    }
} finally { Pop-Location }
