param(
    [Parameter(Mandatory)][string]$Sdk,
    [string]$PortableMsvc,
    [switch]$Test
)

$ErrorActionPreference = 'Stop'
$sdkRoot = (Resolve-Path -LiteralPath $Sdk).Path
$build = [IO.Directory]::CreateDirectory((Join-Path $PSScriptRoot '.build/obj')).FullName
$kit = [IO.Directory]::CreateDirectory((Join-Path $build 'fixer-sdk-395')).FullName
foreach ($dir in 'plugin_sdk','imgui') {
    $target = [IO.Directory]::CreateDirectory((Join-Path $kit $dir)).FullName
    Get-ChildItem -LiteralPath (Join-Path $sdkRoot $dir) -File | Where-Object Extension -In '.h','.cpp' |
        Copy-Item -Destination $target -Force
}
Get-ChildItem -LiteralPath (Join-Path $PSScriptRoot 'sdk/395') -Filter '*.h' |
    Copy-Item -Destination (Join-Path $kit 'plugin_sdk') -Force
$sdkRoot = $kit
$compiler = 'cl.exe'
$oldInclude = $env:INCLUDE
$oldLib = $env:LIB
$oldPath = $env:PATH
if ($PortableMsvc) { $portable = (Resolve-Path -LiteralPath $PortableMsvc).Path }

Push-Location -LiteralPath $build
try {
    if ($PortableMsvc) {
        $vc = Get-ChildItem -LiteralPath "$portable/VC/Tools/MSVC" -Directory | Sort-Object Name -Descending | Select-Object -First 1
        $kit = Join-Path $portable 'Windows Kits/10'
        $sdkVersion = (Get-ChildItem -LiteralPath "$kit/Include" -Directory | Sort-Object Name -Descending | Select-Object -First 1).Name
        $bin = Join-Path $vc.FullName 'bin/Hostx64/x64'
        $compiler = Join-Path $bin 'cl.exe'
        $env:PATH = "$bin;$kit/bin/$sdkVersion/x64;$oldPath"
        $include = "$kit/Include/$sdkVersion"
        $env:INCLUDE = "$($vc.FullName)/include;$include/ucrt;$include/shared;$include/um;$include/winrt;$include/cppwinrt"
        $env:LIB = "$($vc.FullName)/lib/x64;$kit/Lib/$sdkVersion/ucrt/x64;$kit/Lib/$sdkVersion/um/x64"
    }

    $flags = @('/nologo', '/EHsc', '/std:c++20', '/utf-8', '/O2', '/MD', '/DNOMINMAX',
               '/D_CRT_SECURE_NO_WARNINGS', '/W4', "/I$sdkRoot", "/I$sdkRoot/imgui")
    $imgui = 'imgui', 'imgui_widgets', 'imgui_tables', 'imgui_draw'
    $imguiSources = $imgui | ForEach-Object { Join-Path "$sdkRoot/imgui" "$_.cpp" }
    $libraries = 'user32.lib', 'imm32.lib', 'gdi32.lib', 'windowsapp.lib', 'winsqlite3.lib'
    $binary = Join-Path $PSScriptRoot 'Plugins/MerchantRestock/MerchantRestock.dll'

    & rc.exe /nologo "/i$PSScriptRoot/src/Art" /foItemArt.res "$PSScriptRoot/src/Art/ItemArt.rc"
    if ($LASTEXITCODE) { throw "Item art resource compilation failed." }
    $testDir = (Get-Item -LiteralPath "$PSScriptRoot/src/tests").FullName + [IO.Path]::DirectorySeparatorChar
    $sources = Get-ChildItem -LiteralPath "$PSScriptRoot/src" -Recurse -Filter *.cpp |
        Where-Object { -not $_.FullName.StartsWith($testDir, [StringComparison]::OrdinalIgnoreCase) } |
        ForEach-Object FullName
    & $compiler @flags /MP4 /DNDEBUG /DPLUGIN_EXPORTS /LD @sources @imguiSources ItemArt.res /link `
        "/OUT:$build/MerchantRestock.dll" /MACHINE:X64 /OPT:REF /OPT:ICF /INCREMENTAL:NO @libraries
    if ($LASTEXITCODE) { throw "Plugin build failed ($LASTEXITCODE)." }

    if ($Test) {
        $imguiObjects = $imgui | ForEach-Object { "$_.obj" }
        & $compiler @flags "$PSScriptRoot/src/tests/manager.cpp" "$PSScriptRoot/src/tests/shop.cpp" MarketPrices.obj ShopSettings.obj ListingHistory.obj ItemArt.obj ItemArt.res MerchantScanner.obj ItemCard.obj ShopLayout.obj PriceScreen.obj @imguiObjects "/Fe:$build/verify.exe" /link /MACHINE:X64 @libraries
        if ($LASTEXITCODE) { throw "Test host build failed ($LASTEXITCODE)." }
        & "$build/verify.exe" "$build/MerchantRestock.dll"
        if ($LASTEXITCODE) { throw "Plugin verification failed ($LASTEXITCODE)." }
    }

    [void][IO.Directory]::CreateDirectory((Split-Path -Parent $binary))
    Copy-Item -LiteralPath "$build/MerchantRestock.dll" -Destination $binary -Force
    Write-Output $binary
} finally {
    $env:INCLUDE = $oldInclude
    $env:LIB = $oldLib
    $env:PATH = $oldPath
    Pop-Location
}


