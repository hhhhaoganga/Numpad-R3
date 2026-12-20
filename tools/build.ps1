param(
    [ValidateSet('All','Firmware','Resources','Studio','Tests','UI')][string]$Target='All',
    [ValidateSet('Debug','Release')][string]$Config='Release',
    [ValidateRange(1,255)][int]$EffectMask=255,
    [ValidateRange(0,15)][int]$AppMask=15
)
. "$PSScriptRoot/common.ps1"
$old=$env:Path
Push-Location $Root
try {
    Invoke-Python @('tools/generate.py','--check')
    Invoke-Python @('tools/audit.py')
    if($Target -ne 'Firmware'){
        Use-Node
        if($Target -ne 'UI'){
            Invoke-Tool cmake @('-S','.','-B','build/host','-G','Ninja','-DCMAKE_C_COMPILER=gcc','-DBUILD_TESTING=ON')
            $argsHost=@('--build','build/host','--parallel','8')
            if($Target -ne 'Tests'){$argsHost+=@('--target','R3Screen')}
            Invoke-Tool cmake $argsHost
        }
        if($Target -ne 'Tests'){Invoke-Tool npm.cmd @('--prefix','desktop/frontend','run','build')}
        if($Target -in 'All','Studio','Tests'){Invoke-Studio $Config ($Target -eq 'Tests')}
    }
    if($Target -in 'All','Firmware'){
        Use-Arm
        $out="firmware/build/$Config"
        if($EffectMask -ne 255 -or $AppMask -ne 15){$out+="-fx$EffectMask-app$AppMask"}
        $cfg=@('-S','firmware','-B',$out,'-G','Ninja',"-DCMAKE_BUILD_TYPE=$Config", "-DR3_APP_MASK=$AppMask", "-DR3_EFFECT_MASK=$EffectMask")
        if(!(Test-Path "$out/CMakeCache.txt")){$cfg+="-DCMAKE_TOOLCHAIN_FILE=$Root/firmware/cmake/gcc-arm-none-eabi.cmake"}
        Invoke-Tool cmake $cfg
        Invoke-Tool cmake @('--build',$out,'--parallel','8')
        Invoke-Tool arm-none-eabi-size @("$out/Numpad_R3.elf")
        Invoke-Python @('tools/check_image.py',"$out/Numpad_R3.hex")
    }
}finally{Pop-Location;$env:Path=$old}
