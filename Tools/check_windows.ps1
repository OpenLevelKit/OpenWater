# Read version resources and the signing status without running the candidate.
[CmdletBinding()]
param([Parameter(Mandatory,Position=0,ValueFromRemainingArguments)][string[]]$Files)
$ErrorActionPreference='Stop'

foreach ($File in $Files) {
    $Item=Get-Item -LiteralPath $File
    $Version=$Item.VersionInfo
    $Original=@($Item.Name)
    if ($Item.Name -eq 'WaterLab.exe') { $Original+='BootstrapPackagedGame-Win64-Shipping.exe' }
    if ($Version.OriginalFilename -notin $Original -or
        $Version.ProductName -notin 'UnrealGame','UnrealEditor','BootstrapPackagedGame' -or
        $Version.FileDescription -ne $Version.ProductName -or
        $Version.InternalName -notin 'UnrealEngine','WaterLab','HostProject' -or
        $Version.CompanyName -ne 'Epic Games, Inc.' -or
        $Version.LegalCopyright -ne 'Fill out your copyright notice in the Description page of Project Settings.' -or
        $Version.LegalTrademarks -or $Version.Comments -or $Version.PrivateBuild -or $Version.SpecialBuild -or
        $Version.FileVersion -cnotmatch '\A(?:5\.9\.\d+(?:\.\d+)?|\+\+UE5\+Release-5\.9-CL-\d+)\z' -or
        $Version.ProductVersion -ne $Version.FileVersion) {
        throw 'Unexpected Win64 version resource. Review the project and toolchain metadata.'
    }
    # Signing can add a personal name after linking. Require an explicit policy
    # review before accepting signed project binaries. Vendor DLLs are separate.
    $Signature=Get-AuthenticodeSignature -LiteralPath $Item.FullName
    if ($Signature.Status -ne 'NotSigned' -or $Signature.SignerCertificate) {
        throw 'Unexpected Win64 code signing identity or unreadable signature.'
    }
}
