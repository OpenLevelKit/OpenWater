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
    Test-BackendLog 'LogRHI: Checking if RHI D3D12 with Feature Level SM6 is supported by your system.' $false
    Test-BackendLog ($D3D.Replace('D3D12','D3D11').Replace('SM6','SM5')) $true @{SM5=$true}
    Test-BackendLog "$D3D`nLogRHI: Error: Missing copy source flag on a buffer" $false
    Test-BackendLog "$D3D`nLogD3D12RHI: Error: GPU crash detected" $false
    $Vk=$D3D.Replace('D3D12','Vulkan')
    Test-BackendLog $Vk $true @{Vulkan=$true}
    Test-BackendLog $Vk $false
    Test-BackendLog "$Vk`nLogVulkanRHI: Warning: ** LEAK 001" $false @{Vulkan=$true}
    Test-BackendLog "$Vk`nLogVulkanRHI: Fatal: Device lost" $false @{Vulkan=$true}
    Write-Output 'Graphics log checks passed'
} finally {
    Remove-Item -LiteralPath $LogFile.FullName
}
