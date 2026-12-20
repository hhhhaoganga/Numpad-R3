param([string]$Hex,[string]$FromHex,[switch]$Write,[string]$Serial,[string]$Sha256)
. "$PSScriptRoot/common.ps1"
$argv=@('-X','utf8','-B',"$PSScriptRoot/flash.py")
if($Hex){$argv+=@('--hex',$Hex)}
if($FromHex){$argv+=@('--from-hex',$FromHex)}
if($Write){$argv+='--write'}
if($Serial){$argv+=@('--serial',$Serial)}
if($Sha256){$argv+=@('--authorize-sha256',$Sha256)}
$python=if(Test-Path "$Root/.local/venv/Scripts/python.exe"){"$Root/.local/venv/Scripts/python.exe"}else{'python'}
Invoke-Tool $python $argv
