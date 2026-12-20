# 可在 Windows CI 节点执行。无烧录权限，不需要连接键盘。
$ErrorActionPreference='Stop'
& "$PSScriptRoot/setup.ps1" -Development
& "$PSScriptRoot/test.ps1" -Development
