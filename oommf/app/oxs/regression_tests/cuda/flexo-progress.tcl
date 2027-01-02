# In a private Boxsi copy, read cached scalar outputs on accepted steps.
# This observer does not change the DataTable schedule.
proc FlexoProgressRecord {step done} {
    global env
    if {!$done && $step!=1 && $step%$env(FLEXO_PROGRESS_EVERY)!=0} {return}
    set backend [expr {[string match cuda-* [file tail [pwd]]] ? "CUDA" : "CPU"}]
    if {[info exists env(FLEXO_PROGRESS_LABEL)]} {
        set backend $env(FLEXO_PROGRESS_LABEL)
    }
    set event [expr {$done ? "done" : "running"}]
    set time [Oxs_OutputGet [[Oxs_Output Lookup "Oxs_TimeDriver:td:Simulation time"] Cget -handle]]
    set rate [Oxs_OutputGet [[Oxs_Output Lookup "Oxs_RungeKuttaEvolve:evolve:Max dm/dt"] Cget -handle]]
    set dt [Oxs_OutputGet [[Oxs_Output Lookup "Oxs_TimeDriver:td:Last time step"] Cget -handle]]
    set line [format {%s | %s | %s | step %d | t %.10g ns | Max dm/dt %.10g deg/ns | dt %.6g ps} \
        [clock format [clock seconds] -format %T] $backend $event $step \
        [expr {1e9*$time}] $rate [expr {1e12*$dt}]]
    foreach path [list $env(FLEXO_PROGRESS_FILE) [file join [file dirname $env(FLEXO_PROGRESS_FILE)] job.log]] {
        set channel [open $path a]
        try {puts $channel $line} finally {close $channel}
    }
}
Oc_EventHandler New _ Oxs Step [list FlexoProgressRecord %step 0]
Oc_EventHandler New _ Oxs Done {FlexoProgressRecord $::step 1}
