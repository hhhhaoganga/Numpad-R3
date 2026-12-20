param([switch]$Development,[switch]$FlashTools)
. "$PSScriptRoot/common.ps1"
$old=$env:Path
Push-Location $Root
try {
    Use-Node
    Get-Command python,gcc,cmake,ninja,git,node,npm.cmd -ErrorAction Stop | Select-Object Name,Source
    Invoke-Python @('tools/generate.py','--check')
    Invoke-Tool npm.cmd @('ci','--prefix','desktop/frontend','--no-audit','--no-fund','--prefer-offline')
    if($Development -or $FlashTools){
        if(!(Test-Path .local/venv/Scripts/python.exe)){Invoke-Python @('-m','venv','.local/venv')}
        if($Development){Invoke-Tool ./.local/venv/Scripts/python.exe @('-m','pip','install','-r','tools/requirements-dev.txt')}
        if($FlashTools){Invoke-Tool ./.local/venv/Scripts/python.exe @('-m','pip','install','hidapi==0.16.0')}
    }
    Use-Arm
    Invoke-Tool arm-none-eabi-gcc @('--version')
}finally{Pop-Location;$env:Path=$old}
