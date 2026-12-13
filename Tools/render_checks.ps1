# Validate the actual Unreal renderer state in editor and cooked captures.
function Assert-WaterLabRender {
    param(
        [string]$Log,
        [ValidateSet('Creek','Shore','Falls')][string]$Scene,
        [string]$Variant='Lumen',
        [int]$Height=1080,
        [switch]$Sunset,
        [switch]$Reel,
        [int]$DiveHeight,
        [switch]$NoView,
        [string]$Waves='Rolling'
    )
    $Trace=Get-Content -LiteralPath $Log -Raw
    $Width=[int]($Height*16/9)
    $Proxies=if ($Scene -eq 'Shore') {379} elseif ($Scene -eq 'Falls') {454} else {369}
    $Pines=if ($Scene -eq 'Shore') {30} else {92}
    $ExpectedPines=if ($Variant -eq 'Fallback') {0} else {$Pines}
    $Expected=if ($Variant -eq 'Fallback') {0} else {$Proxies}
    $Mode=if ($Variant -eq 'SSR') {3} elseif ($Variant -eq 'NoReflections') {0} else {1}
    $GI=if ($Variant -eq 'NoGI') {0} else {1}
    $Checks=@(
        "View $Scene $Width x $Height,", "Nanite proxies $Expected/$Proxies, resident=1",
        "Nanite pines $ExpectedPines/$Pines",
        "r.DynamicGlobalIlluminationMethod=1","r.Nanite=1","r.Lumen.DiffuseIndirect.Allow=$GI",
        "r.Water.SingleLayer.Reflection=$Mode","r.Lumen.Reflections.Allow=1","r.ReflectionMethod=1"
    )
    if ($PSBoundParameters.ContainsKey('DiveHeight')) {
        $Checks+="Dive z=$DiveHeight.000 view=$([int](!$NoView))"
    }
    if ($Scene -eq 'Falls') { $Checks+='Falls flow=' }
    if ($Scene -eq 'Shore') {
        $Checks+="Waves $Waves, sunset=$([int]$Sunset.IsPresent)"
        if (!$Sunset) { $Checks+='Sky /Game/WaterLab/Scans/secluded_beach' }
        if ($Sunset -or $Reel) { $Checks+='Sky /Game/WaterLab/Scans/qwantani_sunset_puresky' }
    }
    foreach ($Check in $Checks) {
        if ($Trace -notlike "*WaterLab: $Check*") { throw "Missing $Check in $Log" }
    }
    if ($Trace -match 'Failed to compile Material|missing usage flag Nanite|Assertion failed|Ensure condition failed|LogLoad: Error:|LogTemp: Error:') {
        throw "See $Log"
    }
}
