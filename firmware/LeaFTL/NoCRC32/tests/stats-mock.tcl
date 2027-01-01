set ::env(LEA_JTAG_SERIAL) MOCK123
# Run with XSDB in an isolated namespace. No target access.
namespace eval teststats {
    proc jtag args {return "JTAG-SMT2 MOCK123 xc7z045 idcode 23731093"}
    proc state args {return Running}
    proc connect args {}
    proc disconnect args {}
    proc targets args {}
    proc after args {}
    proc mrd {flag address args} {
        variable mode
        variable words
        if {$flag eq "-force"} {return 0}
        switch $address {
            0xf00200 {if {[llength $args]} {return [lrepeat 10 0]};return 0x4e433332}
            0xf00300 {return [lrepeat 20 0]}
            0xe00000 {return [expr {$mode eq "odd" ? 3 : 2}]}
            0xe00004 {return $words}
            0xe000b0 {return [expr {[zlib crc32 [binary format i* $words]] ^ ($mode eq "crc")}]}
            default {error "bad address"}
        }
    }
    foreach mode {good odd crc gate mismatch} {
        set words [lrepeat 43 0]
        lset words 0 0x4c535432
        lset words 1 8
        lset words 23 16
        lset words 25 4294967295
        if {$mode eq "gate"} {lset words 22 238}
        if {$mode eq "mismatch"} {lset words 3 66;lset words 5 67}
        set failed [catch {source [file join [file dirname [info script]] .. stats.tcl]} msg]
        if {$failed!=($mode ne "good")} {error "$mode $msg"}
        puts "PASS $mode"
    }
}
