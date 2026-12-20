param([ValidateSet('Release','Debug')][string]$Config='Release')
& "$PSScriptRoot/../tools/build.ps1" -Target Firmware -Config $Config
