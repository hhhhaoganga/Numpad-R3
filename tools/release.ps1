param([string]$Verify,[string]$WixBin)
. "$PSScriptRoot/common.ps1"
$params=@("$PSScriptRoot/package_release.py")
if($Verify){$params+=@('--verify',$Verify)}
if($WixBin){
    if($Verify){throw 'Choose either -Verify or -WixBin'}
    $params+=@('--wix-bin',(Resolve-Path -LiteralPath $WixBin -ErrorAction Stop).Path)
}
Invoke-Python $params
