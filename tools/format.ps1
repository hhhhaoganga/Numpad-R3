param([switch]$Check)
. "$PSScriptRoot/common.ps1"
$old=$env:Path
Push-Location $Root
try {
    Use-Node
    $bin=if(Test-Path .local/venv/Scripts/clang-format.exe){'.local/venv/Scripts'}else{'.local/tools/bin'}
    $clang=if($bin -like '*venv*'){"$bin/clang-format.exe"}else{'.local/tools/clang_format/data/bin/clang-format.exe'}
    $src=Get-ChildItem firmware/App,firmware/Platform,firmware/BSP,firmware/tests,desktop/native,desktop/tests,desktop/display -File -Recurse -Include *.c,*.h,*.cs -Exclude crest.h,pet_art.h,pad_font.h | ForEach-Object {Resolve-Path -Relative $_.FullName}
    $flags=if($Check){'--dry-run','--Werror'}else{'-i'}
    Invoke-Tool $clang (@($flags)+$src)
    $py=@('tools','firmware/tools','hardware/model')
    if($Check){Invoke-Tool "$bin/ruff.exe" (@('format','--check')+$py)}else{Invoke-Tool "$bin/ruff.exe" (@('format')+$py)}
    Invoke-Tool "$bin/ruff.exe" (@('check')+$py)
    $flag=if($Check){'--check'}else{'--write'}
    Invoke-Tool desktop/frontend/node_modules/.bin/prettier.cmd @($flag,'desktop/frontend/src','desktop/frontend/tests','desktop/frontend/build.cjs')
}finally{Pop-Location;$env:Path=$old}
