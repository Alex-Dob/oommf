# FILE: filelog.tcl
#
#       Facilities for logging to disk files.
#
# NOTE: Oc_Log is used in the Oc_Class declaration, which leads to
#  build-time dependency issues.  For this reason Oc_LockFile and
#  Oc_FileLogger have been relegated to this separate file.

########################################################################
# Tcl-level file locking. This code should be kept compatible with
# the C-level file locking code Oc_FileLock in oc/messages.{h,cc}.
Oc_Class Oc_LockFile {
   public common wait_time   60  ;# Max secs to wait for lock.
                                 ;# Setting wait_time<0 disables locking.
   public common stale_time 300  ;# Age in seconds when lock goes stale
   private common min_retry_ms  15  ;# Min and max retry wait times in ms
   private common max_retry_ms 125  ;# between lock acquistion attempts.
   # Note 1: The default wait_time and stale_time settings can be
   #         overridden by oommf/config/local/options.tcl.
   # Note 2: The retry times should probably match those for Oc_FileLock
   #         in messages.h.
   ClassConstructor {
      # The Oc_LockFile control variables wait_time and stale_time
      # default values set above can be overridden by Oc_Option settings
      # in oommf/config/options.tcl. Copy these values into the C++
      # Oc_Report::Log instance:
      Oc_SetLogLockControls $wait_time $stale_time
   }

   proc QueryControlValues {} {
      # Returns the Tcl-level and C-level log lock control variables
      # as a Tcl dict.
      lassign [Oc_GetLogLockControls] c_wait c_stale
      return [dict create tcl_wait $wait_time tcl_stale $stale_time \
                 c_wait $c_wait c_stale $c_stale]
   }

   proc SetControlValues { tcl_wait tcl_stale {c_wait {}} {c_stale {}} } {
      if {[string match {} $c_wait]}  { set c_wait $tcl_wait }
      if {[string match {} $c_stale]} { set c_stale $tcl_stale }
      foreach chk [list tcl_wait tcl_stale c_wait c_stale] {
         set val [set $chk]
         if {[string is integer $val] != 1} {
            error "Oc_LockFile SetControlValues import $chk (=$val)\
                   is not an integer"
         }
      }
      set wait_time  $tcl_wait
      set stale_time $tcl_stale
      Oc_SetLogLockControls $c_wait $c_stale
   }

   proc ConstructLockName { logfile } {
      if {[catch {file normalize $logfile} normfile]} {
         # NB: All directory components of path must exist.
         error "Lock file error: $normfile"
      }
      set lockfile "${normfile}.lock"
   }

   proc IsLockable { logfile } {
      # Checks write access to the lockfile directory. Returns
      # 1 if writable, which implies that we can create the
      # lockfile for logfile. Otherwise returns 0, in which
      # case the client should report an error or warning and
      # disable lock attempts
      return [file writable \
                 [file dirname [Oc_LockFile ConstructLockName $logfile]]]
      # NB: This should match corresponding code in proc AcquireLock
   }

   proc AcquireLock { logfile } {
      # Attempts to acquire a cooperative lock on $logfile via
      # the file ${logfile}.lock. This call will block until
      # either the attempt succeeds or else time outs after
      # $wait_time seconds. The return is a three element list
      # where the first element is:
      #
      #    0 => Success, no warnings
      #    1 => Success, but with warnings
      #    2 => Failure
      #    3 => Locking disabled (wait_time<0 or unlockable)
      #
      # The second element is the name of the lockfile if
      # locking was successful, or else and empty string.
      #
      # The the third element of the return list will be a list of
      # info/warning/error message(s) (if any).
      #
      # If wait_time<0 or if we don't have write access to the lockfile,
      # then AcquireLock will return [list 3 {} {}] w/o attempting to
      # lock. This should not be treated as failure.
      #
      # VERY IMPORTANT NOTE: If a lock is obtained, then it is incumbent on
      # the client to release the lock by calling Oc_LockFile ReleaseLock
      # as soon as the lock is no longer needed. Client code should be
      # configured so that locks are only held for a short interval. If a
      # lock is held for $wait_time or longer then subsequent calls from
      # either this or other processes may time-out; the usual behavior on
      # time-outs when writing to log files is to write to the file
      # regardless, which risks corrupting the log file.
      # YOU HAVE BEEN WARNED.

      if {$wait_time<0} {
         return [list 3 {} {}]  ;# Locking disabled
      }

      set lockfile [Oc_LockFile ConstructLockName $logfile]
      if {![file writable [file dirname $lockfile]]} {
         return [list 3 {} {}]  ;# Locking disabled
         # NB: This code should match proc IsLockable
      }

      set infomsg [list]
      set errmsg [list]

      # Try to acquire lock
      set lockbail [expr {[clock seconds]+$wait_time}]
      while {[catch {open $lockfile {WRONLY APPEND CREAT EXCL}} lockchan]} {
         # Lock attempt failed.

         # Check lockfile age. If stale, delete and retry lock.
         if {![catch {file mtime $lockfile} lock_age] &&
             [clock seconds] > $lock_age + $stale_time} {
            # There is a race condition if multiple processes try
            # to concurrently delete a stale lockfile. Make a single
            # lock attempt to gain deletion control.
            set locklockfile [Oc_LockFile ConstructLockName $lockfile]
            if {![catch {open $locklockfile \
                            {WRONLY APPEND CREAT EXCL}} delchan]} {
               # Delete lock-lock acquired
               close $delchan
               file delete $lockfile
               file delete $locklockfile
               lappend infomsg "Deleted stale lockfile: $lockfile"
            } else {
               # Can't open lock-lock. Is it stale? If not, then assume
               # some other process is currently deleting lock.
               # Otherwise delete this turtle, err locklockfile, and
               # loop around for another pass at deleting the stale
               # lockfile.
               if {![catch {file mtime $locklockfile} locklock_age] &&
                   [clock seconds] > $locklock_age + $stale_time} {
                  # 'file mtime $locklockfile' failure probably(?) means
                  # another process deleted locklock between our acquire
                  # attempt and mtime read --- so don't mess with it!
                  file delete $locklockfile
                  lappend infomsg "Deleted stale locklockfile: $locklockfile"
               }
            }
         } elseif {[clock seconds]>$lockbail} {
            # Time out and non-stale lock file. Bail.
            lappend errmsg "Lock timeout: $lockchan"
            return [list 2 {} $errmsg]   ;# Fatal error
         }

         # Locking failed. Wait and retry
         set retrytime [expr {$min_retry_ms \
                         + round(rand()*($max_retry_ms-$min_retry_ms))}]
         after $retrytime
      }

      # Lock succeeded. Write owner info and timestamp into lockfile.
      # Wrap in a catch just to protect against any file system
      # shenanigans.
      if {[catch {
              puts $lockchan "[info hostname] [pid] [clock seconds]"
              close $lockchan
           } _]} {
         lappend errmsg $_
      }

      if {[llength $errmsg]>0} {
         set result [list 1 $lockfile [concat $infomsg $errmsg]]
      } else {
         set result [list 0 $lockfile $infomsg]
      }
      return $result
   }
   proc ReleaseLock { logfile } {
      # Note: Deleting a non-existent file is not an error.
      # However, deleting a lock file that one doesn't hold
      # a lock on can result in corruption of the log file.
      # So BE SURE to track the result from AcquireLock
      # and call ReleaseLock IFF AcquireLock was successful.
      file delete [Oc_LockFile ConstructLockName $logfile]
   }
}

# Tcl-level file locking end.
########################################################################

########################################################################
# Alternative file logger.  Sample usage:
#  Oc_FileLogger SetLogFile $logfile
#  Oc_Log SetLogHandler [list Oc_FileLogger Log] panic
#  Oc_Log SetLogHandler [list Oc_FileLogger Log] error
#  Oc_Log SetLogHandler [list Oc_FileLogger Log] warning
#  Oc_Log SetLogHandler [list Oc_FileLogger Log] info
#  Oc_Log SetLogHandler [list Oc_FileLogger Log] status
#
# NB: The log prefix marker is duplicated in Oc_Main SetAppName for use
#     by C++ logging code. Changes here should be replicated there.
Oc_Class Oc_FileLogger {
   common logfiles {}

   # If stderr_echo is 1, then all file log messages are echoed to
   # stderr too.  This behavior can be modified and queried through the
   # StderrEcho proc.
   common stderr_echo 1

   proc TimeStamp {} {
      if {![catch {clock milliseconds} ms]} {
         set secs [expr {$ms/1000}]
         set ms [format {%03d} [expr {$ms - 1000*$secs}]]
         if {[catch {clock format $secs \
                        -format "%H:%M:%S.$ms %Y-%m-%d"} timestamp]} {
            set timestamp "Unknown time"
         }
      } else {
         if {[catch {clock format [clock seconds] \
                        -format %H:%M:%S.???\ %Y-%m-%d} timestamp]} {
            set timestamp "Unknown time"
         }
      }
      return $timestamp
   }

   proc TagMsg {msg type src args} {
      global errorInfo errorCode tcl_platform

      # Note: In Tcl 8.5.7 (others?), the clock format command
      # below may reset errorInfo.  So make a copy.
      set ei $errorInfo
      set ec $errorCode
      if {[string compare "No stack available" $ei]==0} {
         # No error stack, so insert call stack
         if {![catch {Oc_StackTrace} _]} {
            set ei $_
         }
      }

      regsub {[.].*$} [info hostname] {} hostname
      if {[catch {set tcl_platform(user)} username]} {
         set username {}
      } else {
         set username "-[string trim $username]"
      }
      if {[catch {Oc_Main GetInstanceName} instancename]} {
         # Protect against initialization errors
         set instancename INIT
      }

      set runmark "\[[lindex $instancename 0]<[pid]-$hostname$username>\
                  [Oc_FileLogger TimeStamp]\]"
      set tagged_msg "\n$runmark [lrange $instancename 1 end] "
      append tagged_msg [string trim "$src $type"]
      append tagged_msg ":\n[string trimright $msg]"

      # Extra error info written to log file(s) only.
      # If we're not logging from an error, errorInfo and
      # errorCode will be detritus from some previous command,
      # likely a catch.  We might want to find a better way to
      # filter the following error output.
      set stack_text {}
      if {[regexp {panic|error|warning} $type]} {
         append stack_text "\n-----------\n"
         append stack_text "Stack:\n${ei}-----------\n"
         append stack_text "Additional info: $ec"
         set stack_text [string trimright $stack_text]
      }
      return [list $tagged_msg $stack_text $runmark]
   }

   proc Log {msg type src args} {
      lassign [Oc_FileLogger TagMsg $msg $type $src $args] \
         tagged_msg stack_text runmark

      if {$stderr_echo} {
         catch {puts stderr $tagged_msg}
      }

      if {[llength $logfiles] == 0} {return}
      append tagged_msg $stack_text

      # Note: The message time stamp is recorded prior to log file
      #       locking. If there is an access collision then there can be
      #       a noticeable diference between the timestamp and the
      #       actual time writing. In particular, this can result in
      #       out-of-order file log entry timestamps.

      foreach filename $logfiles {
         # Note: If there are multiple log files then they are locked
         #       and written sequentially. If we come across an actual
         #       use case for multiple log files then we might want to
         #       think about finding a way to wait for locks in
         #       parallel. (See also proc GetFile below.)

         set outmsg $tagged_msg
         # LOCK ##########################
         lassign [Oc_LockFile AcquireLock $filename] lockcode lockfile lockmsg
         if {$lockcode == 2} {
            puts stderr "ERROR: Timeout trying to lock file $filename\
                        from $runmark"
         }
         if {[llength $lockmsg]>0} {
            append outmsg "[join $lockmsg \n]\n"
         }

         # Open file in "BINARY" mode so newlines are plain newlines,
         # not carriage return + newlines. Otherwise you get a mix if
         # the log file is written to by both unix and Windows
         # processes.
         if {[catch {open $filename {WRONLY APPEND BINARY CREAT}} chanid]} {
            catch { puts stderr "Error in Oc_FileLogger: unable to\
                                 open error log file $filename: $chanid" }
         } else {
            catch { puts $chanid "$outmsg" }
            catch { close $chanid }
         }
         if {$lockcode < 2} {
            Oc_LockFile ReleaseLock $filename
            # UNLOCK ##########################3
         }

      }
   }

   # Note: The Oc_FileLogger AddLogFile and ClearLogFileList also
   #       add/clear C-level logging through Oc_Report (in
   #       pkg/oc/messages.{h,cc})
   proc AddLogFile {name} {
      # Use name == "" to disable file logging.  This proc will
      # create the file if it does not already exist.
      # NOTE: Might want to change this in the future to use a
      #  filename stack with PushFile and PopFile member functions,
      #  to allow code to temporarily change (and unchange) logging
      #  file.
      set name [file normalize $name]
      if {[catch {open $name a+} chanid]} {
         catch {puts stderr \
              "ERROR: Unable to open log file \"$name\": $chanid"}
      } else {
         close $chanid
         lappend logfiles $name
         Oc_ReportAddLogFile $name
         if {![Oc_LockFile IsLockable $name]} {
            catch {puts stderr "WARNING: Unable to lock log file \"$name\""}
         }
      }
   }

   proc ClearLogFileList {} {
      set logfile [list]
      Oc_ReportClearLogFileList
   }

   proc SetLogFile {name} {
      Oc_FileLogger ClearLogFileList
      Oc_FileLogger AddLogFile $name
   }

   proc StderrEcho { {echo {}}} {
      # If import "echo" is an empty string then report current setting
      # without making any changes.
      switch -exact $echo {
         0 { set stderr_echo 0 }
         1 { set stderr_echo 1 }
         {} {}
         default {
            return -error "Invalid StderrEcho request \"$echo\" (should be 0 or 1)"
         }
      }
      return $stderr_echo
   }

   proc GetFile {} {
      # Returns first file on logfiles list. Revisit if we find use for
      # multiple log files. (See also the LOCK code in proc Log above.)
      return [lindex $logfiles 0]
   }

   Constructor {args} {
      return -error "$class does not create instances"
   }
}

#  Oc_FileLogger
########################################################################

########################################################################
# Version of Oc_StderrLogMessage that mimics Oc_FileLogger output
# format, but writes to stderr only.
proc Oc_StderrFileLogger {msg type src args} {
   lassign [Oc_FileLogger TagMsg $msg $type $src $args] \
      tagged_msg stack_text runmark
   append tagged_msg $stack_text

   # Write tagged message to stderr.
   # Note 1: When the Tk console is active the puts stderr will print
   #         the message into that console in red.
   # Note 2: Catch in case stderr has been closed.
   catch {puts stderr $tagged_msg}
}
