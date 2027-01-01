param([string]$Zig='zig',[string]$Python='python',[string]$Bin='C:\Xilinx\2025.1\gnu\aarch32\nt\gcc-arm-none-eabi\bin')
$ErrorActionPreference='Stop'
Push-Location $PSScriptRoot
try {
    $tmp=Join-Path ([IO.Path]::GetTempPath()) ('lea-p1-'+[guid]::NewGuid())
    New-Item -ItemType Directory -Path $tmp | Out-Null
    foreach($name in 'predict','optimized','steady','data_gc'){
        $exe=Join-Path $tmp "$name.exe"
        $opts=@('-ffp-contract=off','-UNDEBUG','-O3','packed/memory.c')
        if($name -eq 'predict'){$opts+=@('-O2','p1/predict.c')}
        elseif($name -eq 'data_gc'){$opts+=@('p1/data_gc.c','adapter.c','persist.c','media.c')}
        else{
            $opts+=@('p1/cache.c','media.c')
            if($name -eq 'steady'){$opts+='-DSTEADY'}
        }
        & $Zig cc @opts -o $exe
        if($LASTEXITCODE){throw "compile $name"}
        if($name -eq 'predict'){& $Python -B p1/gamma.py $exe}
        else{& $exe | Tee-Object "p1/$name.csv"}
        if($LASTEXITCODE){throw "test $name"}
    }
    & "$Bin/arm-none-eabi-gcc.exe" -DBOARD -std=gnu11 -isystem include -DSDT -mcpu=cortex-a9 -mfpu=vfpv3 -mfloat-abi=hard '-specs=Xilinx.spec' -O2 -c p1/layout.c -o "$tmp/layout.o"
    if($LASTEXITCODE){throw 'ARM layout'}
    & "$Bin/arm-none-eabi-nm.exe" -S -t d "$tmp/layout.o" | Where-Object {$_ -match ' B abi_'} | Tee-Object p1/arm-layout.txt
    if($LASTEXITCODE){throw 'ARM nm'}
} finally {Pop-Location}
