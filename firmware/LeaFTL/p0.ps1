param([string]$Zig='zig',[switch]$SkipScale)
$ErrorActionPreference='Stop'
Push-Location $PSScriptRoot
try {
    $out=Join-Path ([IO.Path]::GetTempPath()) ('lea-p0-'+[guid]::NewGuid())
    New-Item -ItemType Directory -Path $out | Out-Null
    $cases=@('barrier','preflight','store','recovery')
    if(!$SkipScale){$cases+='scale'}
    foreach($case in $cases){
        $src=@("tests/$case.c")
        $opts=@('-O2','-UNDEBUG','-ffp-contract=off','-fsanitize=undefined','-fsanitize-trap=undefined','-include','tests/guard.h','tests/guard.c')
        if($case -eq 'barrier'){
            $opts+='-DP0_HOST'
            $src+='nvme/nvme_io_cmd.c'
        }else{
            $src+='packed/memory.c'
            if($case -eq 'scale'){
                $opts=@('-O3','-UNDEBUG','-ffp-contract=off')
                $src+=@('adapter.c','persist.c','media.c')
            }else{$src+='media.c'}
            if($case -eq 'recovery'){$src+=@('adapter.c','persist.c')}
        }
        $exe=Join-Path $out "$case.exe"
        & $Zig cc @opts @src -o $exe
        if($LASTEXITCODE){throw "compile $case"}
        & $exe
        if($LASTEXITCODE){throw "failed $case"}
    }
} finally {Pop-Location}
