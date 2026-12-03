# FILE: suspend.tcl
#
# PURPOSE: Issues "suspend" messages to OOMMF Oxs application
#    "GeneralInterface" server sockets to a specified list of OOMMF Oxs
#    applications. The suspend request triggers the Oxs application to
#    perform a checkpoint and then die. (The oxsii/boxsi log files
#    should record the full name of each checkpoint file.) This script
#    is based on pidinfo.tcl and killoommf.tcl, but an important
#    difference is that for thise scripts is suffices to access only the
#    account server. OTOH, the suspend command is only in the Oxs
#    application socket protocol, so suspend.tcl must connect to each
#    Oxs application directly.
#
# Note: This script accesses the account server to obtain application
#    names, nicknames, and server port numbers. It does not monitor
#    account server "tell newservice/deleteservice" messages. In
#    particular, one could check deleteservice messages for additional
#    confirmation that a suspended application shuts down, but even then
#    one wouldn't know for sure if the application saved a checkpoint or
#    just unceremoniously crashed.
#
# TODO? It might be useful to include an option to print the checkpoint
#    file pathnames.

# Ensure pkg directory is on auto_path in case sourcing executable is
# unadorned tclsh
set chkpath [file join [file dirname [file dirname [file dirname \
             [info script]]]] pkg]
if {[lsearch -exact $auto_path $chkpath]<0} {
   lappend auto_path $chkpath
}
unset chkpath

########################################################################
# Support procs

# Default initializer of the accountname.  Tries to determine account
# name under which current thread is running.
proc DefaultAccountName {} {
   return [Oc_AccountName]
}

set querycount -1
proc AskServer {chan args} {
   global querycount timeout
   set timeout_incr 100
   set timeout_count [expr {int(ceil(double($timeout)/$timeout_incr))}]
   incr querycount
   set querystring [concat query $querycount $args]
   puts $chan $querystring
   while {$timeout_count>0} {
      if {[catch {gets $chan response} count]} {
         # Error reading socket
         return -code error $count
      }
      if {$count<0} {
         # Nothing read
         if {[eof $chan]} {
	    return -code error "EOF waiting for reply on server socket"
	 }
	 after $timeout_incr
	 incr timeout_count -1
      } else {
         # Record read
	 if {[string compare reply [lindex $response 0]]==0 \
		&& [lindex $response 1]==$querycount} {
            # This is response to the puts query
	    if {[lindex $response 2]} {
               # Response indicates error
	       return -code error [lindex $response 3]
	    }
            # Otherwise, we have a successful response
	    return [lrange $response 3 end]
	 }
      }
   }
   return -code error "Timeout waiting for reply from server socket"
}

# Client-side clean socket close for Net package servers
proc CloseNicely { channels } {
   foreach chan $channels {
      if {![string match {} $chan]} {
         catch { AskServer $chan bye }
         catch { close $chan }
      }
   }
}

# Fileevent readable handler for Oxs_Suspend request
proc MonitorSuspend { oid chan mode } {

   if {[catch {gets $chan response} count]} {
      if {[string match "*socket is not connected*" $count]} {
         set errmsg "Socket connection failure"
      } else {
         set errmsg "Unknown error: $count"
      }
   } elseif {$count<0} {
      if {[eof $chan]} {
         set errmsg "EOF on socket"
      } else {
         set errmsg "Unknown socket read error"
      }
   } elseif {[string match {tell OOMMF GeneralInterface protocol*} \
                 $response]} {
      # Socket open message. If mode is not "suspend", then testing is
      # successful and we're done. Otherwise send suspend request.
      if {![string equal "suspend" $mode]} {
         set response "Responding"
      } else {
         puts $chan "query 1 Oxs_Suspend"
         return ;# return leaving fileevent handler active to
                ## check suspend response
      }
   } elseif {[string equal {reply 1 0 suspended} $response]} {
      # Suspend request acknowledge. Assume success.
      set response "Suspended"
   } elseif {[regexp {^reply\s+[0-9]+\s+([0-9]+)\s*(.*)$} $response \
                 _ ecode emsg]} {
      if {$ecode != 0} {
         set errmsg "Socket server error: [lindex $emsg 0]"
      } else {
         set errmsg "Unrecognized socket response: $emsg"
      }
   } elseif {[regexp {^tell\s+(.*)$} $response _ tellmsg]} {
      if {[string match {*serverclose*} $tellmsg]} {
         set errmsg "Socket closed prior to suspend"
      } else {
         set errmsg "Unrecognized server message: $response"
      }
   } else {
      set errmsg "Malformed socket response: \"$response\""
   }
   if {[info exists errmsg]} {
      dict lappend ::suspend_status failure $oid $errmsg
   } else {
      dict lappend ::suspend_status success $oid $response
   }
   catch {close $chan}
   # Note: Closing $chan unsets fileevent handler
}


########################################################################

package require Oc

Oc_ForceStderrDefaultMessage
catch {wm withdraw .}

Oc_Main SetAppName suspend
Oc_Main SetVersion

# Remove a bunch of inapplicable default options from -help message
Oc_CommandLine Option console {} {}
Oc_CommandLine Option tk {} {}
Oc_CommandLine Option name {} {}
Oc_CommandLine Option sync {} {}
Oc_CommandLine Option id {} {}
Oc_CommandLine Option visual {} {}
Oc_CommandLine Option geometry {} {}
Oc_CommandLine Option colormap {} {}
Oc_CommandLine Option display {} {}
Oc_CommandLine Option use {} {}
Oc_CommandLine Option cwd {} {}

# Remove '-tk 0' from command line to handle case where filtersh is not
# available so the altmachine Tcl is used (q.v. appindex.tcl)
set tkcheck [lsearch -exact $argv -tk]
if {$tkcheck>=0} {
   set argv [lreplace $argv $tkcheck $tkcheck+1]
}

set acctname [DefaultAccountName]
Oc_CommandLine Option account {
    {name {}}
} {
    global acctname;  set acctname $name
} [subst {Account (default is $acctname)}]

Oc_Option Get Net_Host port hostport  ;# Default setting
Oc_CommandLine Option hostport {
    {port {regexp {^[0-9]+$} $port}}
} {
    global hostport;  set hostport $port
} [subst {Host server port (default is $hostport)}]

Oc_CommandLine Option noaccesschecks {
} {
   # Override account access check settings in options.tcl
   Oc_Option Add * Net_Server checkUserIdentities 0
   Oc_Option Add * Net_Link checkUserIdentities 0
} {Disable access checks}

Oc_CommandLine Option timeout {
   {secs {regexp {^[0-9]+$} $secs} {is timeout in seconds (default is 5)}}
} {
   global timeout;  set timeout [expr {$secs*1000}]
} {Maximum time to wait for response from servers}
set timeout 5000

Oc_CommandLine Option show {} {
	global showonly; set showonly 1
} {Don't suspend anything, just print matching targets}
set showonly 0

Oc_CommandLine Option shownames {} {
	global shownamesonly; set shownamesonly 1
} {Don't suspend anything, just print matching target nicknames}
set shownamesonly 0

Oc_CommandLine Option test {} {
	global testflag; set testflag 1
} {Don't suspend anything, just test that targets are responding}
set testflag 0

Oc_CommandLine Option pid {
} {
    global pidselect; set pidselect 1
} {Select by pid rather than oid}
set pidselect 0

Oc_CommandLine Option q {} {
	global quietflag; set quietflag 1
} {Quiet; do not print informational messages}
set quietflag 0

Oc_CommandLine Option [Oc_CommandLine Switch] {
   {{oid list} {} {is one or more oids,\
     oxsii, boxsi, or "all".  REQUIRED  (No default targets)}}
   } {
      global suspendrequests; if {[llength $oid]} {set suspendrequests $oid}
} {End of options; next argument is oid/app}
set suspendrequests {}

Oc_CommandLine Parse $argv

if {[catch {package require Net} netloadmsg]} {
   Oc_RobustPuts stderr "ERROR: $netloadmsg"
   exit 1
}

if {$shownamesonly} {
   # The shownamesonly flag overrides showonly
   set showonly 0
}

if {[llength $suspendrequests]==0} {
    Oc_Log Log [Oc_CommandLine Usage] info
    exit
}

# Only accounts on localhost currently supported
set host localhost

if {[catch {socket $host $hostport} hostchan]} {
   Oc_RobustPuts "No OOMMF applications detected."
   Oc_RobustPuts "(No host server responding on host $host, port $hostport.)"
   exit 3
}
fconfigure $hostchan -blocking 0 -buffering line -translation {auto crlf}

if {[catch {AskServer $hostchan lookup $acctname} acctport]} {
    Oc_RobustPuts stderr "Account lookup failure: $acctport"
    CloseNicely $hostchan
    exit 5
}
CloseNicely $hostchan

# Should we perform user id checks on connections?
set do_id_check 0
if {[info exists tcl_platform(user)] &&
    [string compare $tcl_platform(user) $acctname]==0} {
   set server_check 1
   if {[Oc_Option Get Net_Server checkUserIdentities sc] == 0} {
      set server_check $sc
   }
   set link_check 1
   if {[Oc_Option Get Net_Link checkUserIdentities lc] == 0} {
      set link_check $lc
   }
   if {$server_check!=0 || $link_check!=0} {
      set do_id_check 1
   }
}

if {[catch {socket $host $acctport} acctchan]} {
    Oc_RobustPuts stderr "ERROR: Unable to connect to account server\
                 on host $host, port $acctport"
    exit 7
}
fconfigure $acctchan -blocking 0 -buffering line -translation {auto crlf}

if {$do_id_check && [Net_CheckSocketAccess $acctchan]==0} {
   Oc_RobustPuts stderr "WARNING: Account server owner is not \"$acctname\""
}

# Get list of Oxs application names and service ports using the "OOMMF
# GeneralInterface protocol". For now, include only "oxsii" or "boxsi",
# but we could instead query each app and include it iff the "suspend"
# command is in its individualized protocol. NB: The argument to the
# account server "services" request must be a list of lists, with
# each list entry an exact match to the protocol name with optional
# version number. See oommf/pkg/net/threads/account.tcl for details.
if {[catch {AskServer $acctchan services \
               [list {OOMMF GeneralInterface protocol}]} servicesreply]} {
   Oc_RobustPuts stderr "Service lookup failure: $servicesreply"
   CloseNicely $acctchan
   exit 9
}

# Note: servicereply should look like:
#   {Oxsii 24:0 35955 {OOMMF GeneralInterface protocol 0.1}} \
#   {Boxsi 26:0 41123 {OOMMF GeneralInterface protocol 0.1}}
# where the second element in each entry is the sid (oid:service_index)
# and the third is the port number.

# Create oid -> port mapping
set ports [dict create]
foreach elt $servicesreply {
   lassign $elt appname sid port interface_protocol
   if {![regexp {^([0-9]+):[0-9]+$} $sid _ oid]} {
      Oc_RobustPuts stderr "Invalid service response: $elt"
      CloseNicely $acctchan
      exit 11
   }
   set appname [string tolower $appname]
   if {![regexp {^(oxsii|boxsi)$} $appname]} {
      continue  ;# Name check failure
   }
   dict append ports $oid $port
}

# Get oid -> names mapping, including nicknames. Here each name is a
# list of the form {appname:oid appname:nickname appname:nickname ...}
if {[catch {AskServer $acctchan names {*}[dict keys $ports]} namesreply]} {
   Oc_RobustPuts stderr "Names lookup failure: $namesreply"
   CloseNicely $acctchan
   exit 13
}

set names [dict create]
dict for {key value} [dict create {*}$namesreply] {
   if {![regexp -- {^([^:]+):([0-9]+)$} [lindex $value 0] _ appname oid] \
       || $key != $oid} {
      Oc_RobustPuts stderr "Invalid name response for oid $key: $value"
      CloseNicely $acctchan
      exit 1
   }
   # Insert unadorned appname at front of names list for each oid
   dict append names $key [linsert $value 0 $appname]
}

# Get oid+pid pairs
if {[catch {AskServer $acctchan getpids *} pidlist]} {
   Oc_RobustPuts stderr "Pid lookup failure: $pidlist"
   CloseNicely $acctchan
   exit 15
}
CloseNicely $acctchan

# Construct oid suspend list
set oidlist {}
if {[lsearch -exact $suspendrequests all]>=0} {
   # Suspend all OOMMF Oxs apps
   set oidlist [dict keys $ports]
} else {
   foreach elt $suspendrequests {
      if {[regexp {^[0-9]+$} $elt]} {
         # Numeric selection
         if {$pidselect} {
            set index [lsearch -exact -integer -index 1 $pidlist $elt]
            if {$index<0} {
               Oc_RobustPuts stderr "WARNING: No Oxs match for pid $elt; skipping"
               continue
            }
            lappend oidlist [lindex $pidlist $index 0]
         } else {
            if {[dict exists $ports $elt]} {
               lappend oidlist $elt
            } else {
               Oc_RobustPuts stderr "WARNING: No Oxs match for oid $elt; skipping"
               continue
            }
         }
      } else {
         # Selection by name
         set oidsize [llength $oidlist]
         dict for {key value} $names {
            # For each oid, check if the suspendrequest pattern
            # matches any of the names associated with that
            # oid. If so, append oid.
            if {[lsearch -glob -nocase $value $elt]>=0} {
               lappend oidlist $key
            }
         }
         if {[llength $oidlist]==$oidsize} {
            Oc_RobustPuts stderr "WARNING: No matches for pattern $elt"
         }
      }
   }
}
if {[llength $oidlist]==0} {
   Oc_RobustPuts "No Oxs applications match oid list"
   exit
}

# Remove duplicates
set suspend_list [lindex $oidlist 0]
foreach oid [lrange $oidlist 1 end] {
   if {[lsearch -exact -integer $suspend_list $oid]<0} {
      lappend suspend_list $oid
   }
}

# Determine report table column widths
set oidwidth 1   ;# OID field add angle bracket padding (2 characters)
set pidwidth 3
set appwidth 0
foreach oid $suspend_list {
   if {[string length $oid]>$oidwidth} {
      set oidwidth [string length $oid]
   }
   set pid [lindex [lsearch -exact -integer -index 0 -inline $pidlist $oid] 1]
   if {[string length $pid]>$pidwidth} {
      set pidwidth [string length $pid]
   }
   set appname [lindex [dict get $names $oid] 0]
   if {[string length $appname]>$appwidth} {
      set appwidth [string length $appname]
   }
}
set oidpad [expr {($oidwidth+2-3)/2}]
set oidlead [expr {$oidwidth+2-$oidpad}]
set pidpad [expr {($pidwidth-3)/2}]
set pidlead [expr {$pidwidth-$pidpad}]

if {$showonly || $shownamesonly} {
   Oc_RobustPuts "Application selection (no suspend requests sent):"
   Oc_RobustPuts [format \
          " %${oidlead}s%${oidpad}s  %${pidlead}s%${pidpad}s  Application" \
          OID "" PID ""]
   foreach oid [lsort -integer $suspend_list] {
      set pid [lindex \
                  [lsearch -exact -integer -index 0 -inline $pidlist $oid] 1]
      if {$shownamesonly} {
         set appname [lrange [dict get $names $oid] 1 end]
      } else {
         set appname [lindex [dict get $names $oid] 0]
      }
      Oc_RobustPuts [format " <%${oidwidth}d>  %${pidwidth}d  %s" \
                        $oid $pid $appname]
   }
   exit
}

# Chat with each application on the suspend list
if {$testflag} {
   set mode test
} else {
   set mode suspend
}
set suspend_status [dict create timeout 0 \
                       success [dict create] failure [dict create]]
foreach oid $suspend_list {
   set port [dict get $ports $oid]
   set chan [socket -async $host $port]
   fconfigure $chan -blocking 0 -buffering line -translation {auto crlf}
   fileevent $chan readable [list MonitorSuspend $oid $chan $mode]
}

set timeout_id [after $timeout {dict set suspend_status timeout $timeout}]
while {![dict get $suspend_status timeout] &&
       [dict size [dict get $suspend_status success]]
       + [dict size [dict get $suspend_status failure]]
       < [llength $suspend_list]} {
   # Not done
   vwait ::suspend_status
}
after cancel $timeout_id
set exitcode [dict size [dict get $suspend_status failure]]
if { $exitcode != 0 } {
   incr exitcode 31 ;# Leave codes 1-31 for other types of errors
}

# Report results (if not hushed)
flush stdout
flush stderr
if {!$quietflag} {
   Oc_RobustPuts [format " %${oidlead}s%${oidpad}s Application" \
       OID ""]
   set successes [dict get $suspend_status success]
   set failures [dict get $suspend_status failure]
   foreach oid [lsort -integer $suspend_list] {
      set appname [lindex [dict get $names $oid] 0]
      Oc_RobustPuts -nonewline [format " <%*d> %*s " \
                                   $oidwidth $oid $appwidth $appname]
      if {[dict exists $successes $oid]} {
         set chk [dict get $successes $oid]
      } elseif {[dict exists $failures $oid]} {
         set chk [dict get $failures $oid]
      } else {
         set chk "Processing error"
      }
      Oc_RobustPuts $chk
   }
}

exit $exitcode
