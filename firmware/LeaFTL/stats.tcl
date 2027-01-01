connect
after 2400
puts [targets]
puts [jtag targets]
if {![info exists ::env(LEA_JTAG_SERIAL)] || ![regexp {^[A-Za-z0-9]+$} $::env(LEA_JTAG_SERIAL)] || [string first "JTAG-SMT2 $::env(LEA_JTAG_SERIAL)" [jtag targets]] < 0 || ![regexp {xc7z045 .*23731093} [jtag targets]]} {error "wrong board"}
targets -set -filter {name == "xc7z045"}
targets -set -filter {name =~ "*Cortex-A9*#0"}
puts [state]
puts [mrd -force 0x83c00100 2]
puts [mrd -force 0x83c00200]
if {[mrd -value 0xf00200]!=0x4e433332} {error "not NoCRC32"}
set names {magic stage fail reads pending matched wrong miss updates gc verified_tags corrected map_reads repo_reads scan recovered faults kind lsa vsa expected observed gate ids timer_on now verify_lo verify_hi seal_lo seal_hi lookup_lo lookup_hi nand_lo nand_hi dma_lo dma_hi reserved1 reserved2 reserved3 data_gc_runs map_gc_runs map_moves map_writes}
set valid 0
for {set i 0} {$i<6} {incr i} {
    set a [mrd -value 0xe00000]
    set v [mrd -value 0xe00004 43]
    set crc [mrd -value 0xe000b0]
    set b [mrd -value 0xe00000]
    if {$a && !($a&1) && $a==$b && [llength $v]==43 && [lindex $v 0]==0x4c535432 && [zlib crc32 [binary format i* $v]]==($crc&0xffffffff)} {
        set valid 1
        break
    }
    after 20
}
disconnect
if {!$valid} {error "No consistent Pipeline snapshot"}
foreach name $names value $v {set stat($name) $value;puts "$name=$value"}
if {$stat(stage)==8 && ($stat(gate)!=0 || $stat(ids)!=16 || $stat(fail)!=0 || $stat(reads)!=($stat(pending)+$stat(matched)+$stat(miss)+$stat(wrong))%4294967296)} {error "inconsistent counters"}
