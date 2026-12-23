# 所有入口只为当前脚本修改工具搜索路径，退出时还原。
$ErrorActionPreference='Stop'
$Root=Split-Path $PSScriptRoot -Parent
$Bundles=Join-Path $env:LOCALAPPDATA 'stm32cube/bundles'
function Invoke-Tool([string]$File, [string[]]$Arguments) {
    & $File @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$File failed (exit $LASTEXITCODE)" }
}
function Use-Node {
    $location=Join-Path $Bundles 'node/24.19.0+st.1/node/bin'
    if(Test-Path "$location/npm.cmd"){ $env:Path="$location;$env:Path" }
    Get-Command node,npm.cmd -ErrorAction Stop | Out-Null
}
function Use-Arm {
    foreach ($version in @('gnu-tools-for-stm32/14.3.1+st.2','cmake/4.4.0+st.1','ninja/1.13.2+st.1')) {
        $location=Join-Path $Bundles "$version/bin"
        if(Test-Path $location){$env:Path="$location;$env:Path"}
    }
    Get-Command arm-none-eabi-gcc,arm-none-eabi-size,cmake,ninja -ErrorAction Stop | Out-Null
    if ((arm-none-eabi-gcc -dumpfullversion) -ne '14.3.1'){throw 'Use ARM GCC 14.3.1 (STM32Cube bundle 14.3.1+st.2)'}
}
function Invoke-Studio([string]$Config,[bool]$TestMode) {
    $params=@('desktop/Studio.csproj','/nologo','/verbosity:minimal','/t:Rebuild',"/p:Configuration=$Config",'/p:SkipResources=true',"/p:ProtocolTest=$TestMode")
    Invoke-DotNet $params
}
function Invoke-Display([string]$Config,[bool]$TestMode) {
    Invoke-DotNet @('desktop/display/Display.csproj','/nologo','/verbosity:minimal','/t:Rebuild',"/p:Configuration=$Config","/p:CastTests=$TestMode")
}
function Invoke-DotNet([string[]]$params) {
    $ms=Get-Command MSBuild.exe -ErrorAction SilentlyContinue
    if($ms){Invoke-Tool $ms.Source $params;return}
    # 只有 .NET Framework 运行库的同学也可以运行传统 C# 编译器。
    $net="$env:windir/Microsoft.NET/Framework64/v4.0.30319"
    Invoke-Tool "$net/MSBuild.exe" ($params+@('/tv:4.0',"/p:FrameworkPathOverride=$net","/p:ReferencePath=$net/WPF"))
}
function Invoke-Python([string[]]$Arguments){
    Invoke-Tool python (@('-X','utf8','-B')+$Arguments)
}
