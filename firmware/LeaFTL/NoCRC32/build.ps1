param([string]$Bin='C:\Xilinx\2025.1\gnu\aarch32\nt\gcc-arm-none-eabi\bin',[switch]$Fresh)
$ErrorActionPreference='Stop'
Push-Location $PSScriptRoot
try {
if((Get-FileHash sys_top_wrapper.bit).Hash -ne 'C71257D6A33ADC5DF45AFD2E15EB58B5694610ADCD81E9ACE64D276154028C29'){throw 'BIT mismatch'}
$common=@('-DBOARD','-DEXP_LOGICAL_GB=32','-ffp-contract=off','-std=gnu11','-isystem','include','-DSDT','-mcpu=cortex-a9','-mfpu=vfpv3','-mfloat-abi=hard','-specs=Xilinx.spec','-g')
$target='oob'
if($Fresh){$target='fresh';$common+='-DPIPELINE_FRESH'}

& "$Bin\arm-none-eabi-gcc.exe" @common -O2 -c persist.c -o persist.o
if($LASTEXITCODE){throw 'persist'}
& "$Bin\arm-none-eabi-gcc.exe" @common -O2 -c adapter.c -o adapter.o
if($LASTEXITCODE){throw 'adapter'}
& "$Bin\arm-none-eabi-gcc.exe" @common -O2 -c packed/memory.c -o model.o
if($LASTEXITCODE){throw 'model'}
& "$Bin\arm-none-eabi-gcc.exe" @common -O2 -c media.c -o media.o
if($LASTEXITCODE){throw 'media'}
# Optimise software queues, not the register-level driver.
$queueObjects=@()
foreach($unit in 'data_buffer','request_allocation','request_transform'){
    & "$Bin\arm-none-eabi-gcc.exe" @common -O2 -fno-strict-aliasing -c "$unit.c" -o "$unit.o"
    if($LASTEXITCODE){throw $unit}
    $queueObjects+="$unit.o"
}
$src=(Get-ChildItem *.c,nvme/*.c | Where-Object Name -notin 'adapter.c','memory.c','media.c','persist.c','data_buffer.c','request_allocation.c','request_transform.c').FullName
& "$Bin\arm-none-eabi-gcc.exe" @common -O0 -T src/lscript.ld $src @queueObjects adapter.o model.o media.o persist.o -Llib '-Wl,--start-group' -lxil -lxiltimer -lxilstandalone -lc -lm -lgcc '-Wl,--end-group' "-Wl,-Map=$target.map" -o "$target.elf"
if($LASTEXITCODE){throw 'link'}
& "$Bin\arm-none-eabi-size.exe" "$target.elf"
& "$Bin\arm-none-eabi-nm.exe" "$target.elf" | Select-String ' (lm_update|lm_lookup|_sbrk|_stack|end|lookup_page|map_reads|map_writes|map_moves|verified_pages|corrected_pages|scan_vsa|recovered_pages|lea_init|g_nvmeTask)$'
} finally {Pop-Location}
