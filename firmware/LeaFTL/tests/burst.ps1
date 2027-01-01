param([Parameter(Mandatory)][string]$Zig,[Parameter(Mandatory)][string]$Python)
$ErrorActionPreference='Stop'
Push-Location (Join-Path $PSScriptRoot '..')
try {
$tmp=Join-Path ([IO.Path]::GetTempPath()) ('nocrc-'+[guid]::NewGuid())
New-Item -ItemType Directory -Path $tmp | Out-Null
$opts=@('-O2','-UNDEBUG','-ffp-contract=off','-fsanitize=undefined','-fsanitize-trap=undefined')
foreach($name in 'fast_crc','dispatch','queue','repo'){
$src=@("tests/$name.c");if($name -eq 'fast_crc'){$src+=@('media.c')};if($name -eq 'repo'){$src+=@('adapter.c','packed/memory.c','media.c')}
& $zig cc @opts @src -o "$tmp/nocrc-$name.exe"; if($LASTEXITCODE){throw "compile $name"}
$exe=(Resolve-Path "$tmp/nocrc-$name.exe").Path
if($name -eq 'repo'){& $Python -B tests/repo.py $exe | Tee-Object tests/nocrc-repo.txt}else{& $exe | Tee-Object "tests/nocrc-$name.txt"}
if($LASTEXITCODE){throw "failed $name"}}
./p0.ps1 -Zig $zig -SkipScale | Tee-Object tests/nocrc-p0.txt; if(!$?){throw 'p0'}
} finally {Pop-Location}
