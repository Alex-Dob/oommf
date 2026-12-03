#!/bin/sh
# FILE: lastjob.tcl
#
# Small Tcl script that reads oxsii.log or boxsi.log to find last
# job, and restarts it with the -restart 1 option.
#
#    v--Edit here if necessary \
exec tclsh "$0" ${1+"$@"}
########################################################################

proc Usage {} {
   puts stderr \
       {Usage: lastjob [-logfile logname] [-unfinished] [-v] <show|restart>\
           <oxsii|boxsi> [hostname] [username]}
   exit 99
}

###################################################################
###      Several helper functions for parsing log lines         ###
proc Extract_MIF_filename { logfile start_logline } {
   # Extract MIF file from log line
   if {![regexp {^Start: (.+)$} $start_logline dummy miffile]} {
      puts stderr "Invalid Start line in logfile \"$logfile\":"
      puts stderr " $start_logline"
      exit 60
   }
   set miffile [string trim $miffile \"]
   return $miffile
}
proc Extract_Options { logfile option_logline } {
   # Extract options from log line
   if {![regexp {^Options: (.*)$} $option_logline dummy runopts]} {
      puts stderr "Invalid Options line in logfile \"$logfile\":"
      puts stderr " $option_logline"
      exit 65
   }
   set runopts [string trim $runopts]
   return $runopts
}
proc Extract_Parameters { logfile option_logline } {
   # Extract parameters from log line
   set params {}
   set index [lsearch -regexp $option_logline {^-+parameters$}]
   if {$index >= 0} {
      set params [lindex $option_logline [expr {$index+1}]]
   }
   return $params
}
###################################################################

set logfile {}
if {[set index [lsearch -regexp $argv {^-+logfile$}]]>=0 && \
	$index+1<[llength $argv]} {
   set nindex [expr {$index + 1}]
   set logfile [lindex $argv $nindex]
   set argv [lreplace $argv $index $nindex]
}

set verbose 0
if {[set index [lsearch -regexp $argv {^-+v(|erbose)$}]]>=0} {
   set verbose 1
   set argv [lreplace $argv $index $index]
}

set find_unfinished 0
if {[set index [lsearch -regexp $argv {^-+u(|nfinished)$}]]>=0} {
   set find_unfinished 1
   set argv [lreplace $argv $index $index]
}

if {[llength $argv]<2 || [llength $argv]>4 \
	|| [lsearch -regexp $argv {^-+h(|elp)$}]>=0} {
   Usage
}

foreach {action progname hostname username} $argv break
set action [string tolower $action]
if {[string compare show $action]!=0 && \
        [string compare restart $action]!=0} {
   puts stderr "Invalid action: $action"
   exit 10
}
if {[string match {} $hostname]} {
   regsub {[.].*$} [info hostname] {} hostname
}
if {[string match {} $username] && \
       [catch {set tcl_platform(user)} username]} {
   set username {}
}
if {![string match {} $username]} {
   set username "-[string trim $username]"
}
set progname [string tolower $progname]
if {[string compare oxsii $progname]==0} {
   set progname Oxsii
} elseif {[string compare boxsi $progname]==0} {
   set progname Boxsi
} else {
   puts stderr "Invalid program name: $progname"
   exit 20
}

# Use above info to construct regexps used to scan log file
set scanexp [format {^\[%s<[0-9]+-%s%s>} $progname $hostname $username]
set pidexp  [format {^\[%s<([0-9]+)-%s%s>} $progname $hostname $username]
set timeexp [format {^\[%s<[0-9]+-%s%s> *([^\]]+)\]} $progname $hostname $username]

# Subsequently, use lowercase form of program name
set progname [string tolower $progname]

# Figure out OOMMF root directory
if {[catch {file normalize [info script]} _]} {
   # 'file normalize' new in Tcl 8.4.  The following
   # approximation can break in some cases.
   set oxsdir [file dirname [file join [pwd] [info script]]]
} else {
   set oxsdir [file dirname $_]
}
set oommfdir [file dirname [file dirname $oxsdir]]

# Open and read logfile
if {$logfile eq "-"} {
   set chan stdin
} else {
   if {$logfile eq ""} {
      # logfile not set by user; use default based on progname
      set logfile [file join $oommfdir ${progname}.log]
   }
   if {![file exists $logfile]} {
      puts stderr "Logfile \"$logfile\" not found."
      exit 30
   }
   if {![file isfile $logfile] || ![file readable $logfile] \
          || [catch {open $logfile r} chan]} {
      puts stderr "Logfile \"$logfile\" not readable."
      exit 40
   }
}
fconfigure $chan -eofchar {}   ;# Ignore EOF characters
set data [read $chan]
close $chan

# Search through logfile data for entries from this host/username
set lines [split $data "\n"]
if {[catch {lsearch -all -nocase -regexp $lines $scanexp} checklines]} {
   # Apparently an old version of lsearch that doesn't support either
   # -all (<Tcl8.4) or -nocase (<Tcl8.5). Do it by hand.
   set checklines {}
   set workscanexp [string tolower $scanexp]
   set worklines [string tolower $lines]
   set offset 0
   while {[set match [lsearch -regexp $worklines $workscanexp]]>=0} {
      lappend checklines [incr offset $match]
      set worklines [lrange $worklines [incr match] end]
      incr offset
   }
}


# ---------------------------------------------------------------------

# Search from the back of the host/user-filtered log entries for
# "Start:" records. If the find_unfinished flag is not set then we stop
# at the first-from-back Start: record. If the find_unfinished flag is
# set then we want to find the first-from-back Start: record
# corresponding to an uncompleted run.
#
# We need to know the run completion status either way, because even in
# the unset find_unfinished flag case we want to report the job's
# completion status.
#
# The difficulty is that we can't tell the completion status from the
# Start: record alone. It is also not enough to simply check the pids
# associated with the Start: record because a run may be terminated and
# restarted with a new pid several times before completing --- or not.
#
# So, we scan from the back of the host/user-filtered list looking for
# both Start: records and "new" pids. Here "new" pids are ones which are
# as yet unmatched with a Start: record. Each "new" pid is placed on the
# unassigned_pids dict with its final status --- which is known from the
# "new" pid record.
#
# When a Start: record is found with a pid on the unassigned list, that
# pid is removed from the unassigned list and the job_list is adjusted
# appropriated. Here a "job" is distinguished by the run parameters from
# the Start: record. A single job may correspond to multiple pids is the
# job was halted and restarted one or more times.
#
# This way, whenever a Start: record is found we can identify its
# completion status, and then exit the search or not depending on the
# state of the find_unfinished flag and the completion status.

# Both of the following dictionaries hold the job end status.  The first
# is indexed by pid, the second by the job parameters.  A "job" here is
# defined by the job parameters, and may extend across multiple pids.
# The end_status is a two element list, consisting of the
# completion_status and the info line from the job end record.  The
# completion status is one of unfinished, suspended, or complete.
set unassigned_pids [dict create]
set job_list [dict create]

set startline {}
catch {unset optsline}
catch {unset end_status}
for {set i [llength $checklines]} {[incr i -1] >= 0} {} {
   set index [lindex $checklines $i]
   set infoline [lindex $lines $index]
   if {![regexp -nocase -- $pidexp $infoline dummy pid]} {
      puts stderr "Invalid log record: $infoline"
      exit 45
   }
   set teststart [lindex $lines [incr index]]
   set testargs  [lindex $lines [incr index]]

   # Note: It possible for Start: record to be the only record for a
   #       run, in which case the record will satisfy both the "new"
   #       pid and "Start:" criteria.
   if {![dict exist $unassigned_pids $pid]} {
      # "New" pid
      set completion_status unfinished
      if {[regexp {^End:? } $teststart]} {
         # Note: Older oxsii and boxsi .errors log files recorded run
         #       end with an "End ..." line. Current {oxsii,boxsi}.log
         #       files record run end with an "End: " record.
         set completion_status complete
      } elseif {[regexp {^Suspended: } $teststart]} {
         # Note: The "Suspended:" attribute is a more recent addition to
         #       the log file lexicon, and has always included the ":"
         #       marker.
         set completion_status suspended
      }
      set end_status [list $completion_status $infoline]
      dict set unassigned_pids $pid $end_status
   }

   if {[string match {Start: *} $teststart] \
          && [string match {Options: *} $testargs]} {
      # One way or another at this point $pid is in the unassigned_pids
      # dictionary. Remove $pid from the unassigned_pids after grabbing
      # its completion status to allow for the case where the pid had
      # been reused.
      set end_status [dict get $unassigned_pids $pid]
      dict unset unassigned_pids $pid

      set runspec [list [Extract_MIF_filename $logfile $teststart] \
                      [Extract_Parameters $logfile $testargs]]

      if {[dict exists $job_list $runspec]} {
         # Job already encountered. The first-from-the-back entry
         # supersedes the current completion state
         set end_status [dict get $job_list $runspec]
      } else {
         # New job entry
         dict set job_list $runspec $end_status
      }

      # Check break conditions
      if {!$find_unfinished || [lindex $end_status 0] ne "complete"} {
         set startline $teststart
         set optsline $testargs
         break
      }
   }
}

# Report search results
if {[string match {} $startline]} {
   if {$find_unfinished} {
      puts stderr "No unfinished problem Start lines found\
                   in logfile \"$logfile\""
   } else {
      puts stderr "No problem Start lines found in logfile \"$logfile\""
      puts stderr "Line count: [llength $lines]"
      puts stderr "Check count: [llength $checklines]"
      puts stderr "Scan exp: $scanexp"
   }
   exit 50
}

lassign $end_status completion_status doneline

if {$verbose} {
   puts "------------ Log entry ------------"
   puts "$infoline"
   puts "$startline"
   puts "$optsline"
   regexp -- $timeexp $doneline dummy timespec
   if {$completion_status eq "complete"} {
      puts "Job completed at ${timespec}."
   } elseif {$completion_status eq "suspended"} {
      puts "Job suspended at ${timespec}."
   } else {
      puts "Job not completed; last log entry at ${timespec}."
   }
   puts "-----------------------------------"
}

set miffile [Extract_MIF_filename $logfile $startline]
set runopts [Extract_Options $logfile $optsline]

if {[string compare restart $action]==0} {
   # Append restart flag to options
   lappend runopts -restart 1
}

if {[string match "-*" $miffile]} {
   # Name of MIF file starts with a hyphen.
   lappend runopts "--"   ;# Mark end of options.
}

set TCLSH [info nameofexecutable]
set OOMMF [file join $oommfdir oommf.tcl]
set cmd [list $TCLSH $OOMMF $progname]
set cmd [concat $cmd $runopts]
lappend cmd $miffile

switch -exact $action {
   show {
      puts "COMMAND: $cmd"
   }
   restart {
      puts "RESTART: $cmd"
      if {$completion_status eq "complete"} {
         regexp -- $timeexp $doneline dummy timespec
         puts "Job previously completed at ${timespec}; no restart."
      } else {
         # If Tcl is version 8.5 or later, then run cmd inside
         # current shell, with stdio and stderr redirected.  Otherwise
         # the -ignorestderr option isn't present, so rather than mess
         # around for Tcl 8.4 and older just launch cmd into background
         if {[regexp {^([0-9]+)\.([0-9]+)\.} [info patchlevel] \
                 dummy vmaj vmin] \
                && ($vmaj>8 || ($vmaj==8 && $vmin>=5))} {
            eval exec $cmd >@ stdout 2>@ stderr
         } else {
            eval exec $cmd &
         }
      }
   }
   default {
      puts stderr "ERROR: Invalid action: $action"
      exit 90
   }
}
