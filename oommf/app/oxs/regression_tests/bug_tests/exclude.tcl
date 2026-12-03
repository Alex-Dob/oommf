lappend excludelist [list alphacheck {2} "Bad numerics?"]
lappend excludelist [list chkpt_thread {} "In development"]
lappend excludelist [list demagonecell {} "In development"]
lappend excludelist [list demagtwocell {} "In development"]
#lappend excludelist [list demagtest-a {6 10 41 67 82} "Bad numerics in demag kernel (ia64)"]
lappend excludelist [list demagtest-c {1 3 4} "Bad numerics in demag kernel"]
#lappend excludelist [list exch6ngbr {26 48 52} "Bad numerics? (ia64)"]
lappend excludelist [list fixedspins {} "Bad numerics?"]
lappend excludelist [list highaspect {} "In development"]
lappend excludelist [list onespin {} "In development"]
lappend excludelist [list stuck {} "In development"]
lappend excludelist [list pbcpat {} "In development"]
#lappend excludelist [list ovfout {3 4 5} "Bad numerics?"]
lappend excludelist [list stuck {0 1} "Bad numerics?"]
lappend excludelist [list transformzeeman {} "Bad numerics?"]
lappend excludelist [list twosurface {} "Bad numerics?"]
#lappend excludelist [list xcgtest {} "In development (race condition?)"]
global tcl_platform
if {![info exists tcl_platform(wordSize)] || $tcl_platform(wordSize)<8} {
   lappend excludelist [list bigindex {} "Requires 64-bit OS and over 128 GB of memory"]
} else {
   lappend excludelist [list bigindex {} "Requires over 128 GB of memory (and many minutes)"]
}
# If unix, is X11 server accessible?
global no_display
if {$no_display} {
   lappend excludelist {stagezeeman {} "No display"}
}
