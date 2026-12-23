param([switch]$Development)
. "$PSScriptRoot/common.ps1"
$old=$env:Path
$oldPython=$env:PYTHONPATH
Push-Location $Root
try {
    # 离线回归：不启动 Studio，不枚举设备，不操作 DFU 和系统设置。
    if ($env:PYTHONOPTIMIZE) {throw 'Unset PYTHONOPTIMIZE: tests require assertions'}
    & ./tools/build.ps1
    & ./tools/build.ps1 -Target Tests
    Invoke-Tool ctest @('--test-dir','build/host','--output-on-failure','--no-tests=error')
    Invoke-Tool ./build/tests/ProtocolTest.exe @()
    $env:PYTHONPATH="$Root/tools"
    Invoke-Python @('-m','unittest','discover','-s','tools/tests')
    Invoke-Python @('tools/tests/test_netlist.py','hardware/pcb/R3-PCB.tel')
    & ./tools/flash.ps1
    Use-Node
    Invoke-Tool npm.cmd @('--prefix','desktop/frontend','test')
    $full='firmware/build/Release/Numpad_R3.hex'
    $digest=(Get-FileHash $full).Hash
    & ./tools/build.ps1 -Target Firmware -EffectMask 128 -AppMask 0
    Use-Arm
    $mini='firmware/build/Release-fx128-app0/Numpad_R3'
    $symbols=Invoke-Tool arm-none-eabi-nm @("$mini.elf")
    $effects=@($symbols -match '\sFx_')
    if ($effects.Count -ne 1 -or $effects[0] -notmatch '\sFx_Solid$' -or
        ($symbols -match '\s(pet_tex|crest|calculatorApp|monitorApp|badgeApp|petApp)$') -or
        ((Get-Item "$mini.hex").Length -ge (Get-Item $full).Length / 2) -or
        (Get-FileHash $full).Hash -ne $digest) {throw 'Firmware pruning or output isolation failed'}
    Write-Host 'PASS: one effect, zero apps, assets removed, full image unchanged'
    if ($Development) {
        & ./tools/build.ps1 -Target Display
        Invoke-Display 'Release' $true
        Invoke-Tool ./build/tests/CastTests.exe @()
        & ./tools/build.ps1 -Target Firmware -DisplayLab
        & ./tools/flash.ps1 -Hex firmware/build/Release-display/Numpad_R3.hex -FromHex $full
        if ((Get-FileHash $full).Hash -ne $digest) {throw 'Display Lab replaced the default output'}
        & ./tools/format.ps1 -Check
        $py='./.local/venv/Scripts/python.exe'
        Invoke-Tool $py @('-X','utf8','-B','tools/check_assets.py')
        Invoke-Tool $py @('-X','utf8','-B','hardware/model/sync_geometry.py') | Select-Object -Last 1
        if ((Get-FileHash build/cad/r3.json).Hash -ne (Get-FileHash hardware/model/r3.json).Hash) {
            throw 'CAD positions do not match PCB'
        }
        Invoke-Tool $py @('-X','utf8','-B','hardware/model/publish_viewer.py','--check')
    }
    Write-Host "PASS: offline R3 tests. Release HEX: $digest"
} finally {
    Pop-Location
    $env:Path=$old
    $env:PYTHONPATH=$oldPython
}
