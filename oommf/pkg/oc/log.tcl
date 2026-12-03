# FILE: log.tcl
#
#       General logging facility.
#
# This file defines the Tcl command Oc_Log for directing messages from
# multiple sources and in multiple categories to multiple handlers for
# recording or display.
#
# This facility was inspired by a similar facility in Pool, a library
# of Tcl routines by Andreas Kupries <a.kupries@westend.com> which is
# available at <URL:http://www.westend.com/%7Ekupries/doc/pool/index.htm>.
#
# DOME: Consider procs for deleting Types and Sources.

# Standard log message handler options:
#
#    Oc_StderrLogMessage
#    Oc_WindowsMessageBoxLogMessage
#    Oc_TkLogMessage
#
# The first writes errors to stderr. This should be used by all
# command line applications or other applications lacking display
# access. Note that if an application has a Tk console, then stderr
# output is redirected to the console and printed in red.
#
# The Oc_WindowsMessageBoxLogMessage displays errors using the Windows
# API MessageBox widget. It can be used by applications on Windows
# running without Tk.
#
# Most applications running with Tk will us Oc_TkLogMessage, which
# displays messages via either Ow_Dialog (if available) or otherwise
# tk_dialog.
#
# The default log handler is set up during Oc_Log initialization to
# point to the last supported option on this list. The application
# can override this selection using the Oc_Log SetDefaultHandler
# proc. The proc Oc_ForceStderrDefaultMessage is equivalent to
#
#    Oc_Log SetDefaultHandler Oc_StderrLogMessage
#
#
# NOTE: Oc_Log is used in the Oc_Class declaration, so it seems that the
# class Oc_Log definition has to come before any other Oc_Class class
# definitions?! This leads to build-time dependency issues, notably
# in pimake parallel mode. For this reason Oc_LockFile and Oc_FileLogger
# have been relegated to a separate file, filelog.tcl.

proc Oc_StderrLogMessage {msg type src args} {
   # Log handler that writes to stderr (no Tk).
   global errorInfo errorCode
   set ei $errorInfo
   set ec $errorCode
   if {[string compare "No stack available" $ei]==0} {
      # No error stack, so insert call stack
      if {![catch {Oc_StackTrace} _]} {
         set ei $_
      }
   }
   if {[catch {Oc_Main GetInstanceName} instancename]} {
      # Protect against initialization errors
      set instancename INIT
   }
   if {[catch {clock format [clock seconds] -format "%Y-%b-%d %T"} \
           timestamp]} {
      set timestamp "Unknown time"
   }
   set maxLines 42
   set mintext "<[pid]> $instancename $src $type:\n$msg"
   set text $mintext
   if {[string compare $type error] == 0} {
      append text "\n----------- "
      append text $timestamp
      append text "\nStack:\n$ei\n-----------\n"
      append text "Additional info: $ec"
   }
   set newtext [join [lrange [split $text \n] 0 $maxLines] \n]
   if {[string compare $mintext $newtext] > 0} {
      # $newtext is truncation of $mintext
      # Force display of all of $mintext
      set newtext $mintext
   } elseif {[string compare $text $newtext] != 0} {
      append newtext "\n(message truncated)"
   }
   # We used to check for use of a Tk console and call
   # [tcl_puts] instead of [puts] here in that case, so
   # all messages went to the real stderr.  For some time
   # now, though, use of the Tk console has implied that
   # all the real standard channels are redirected to
   # null channels, so that no longer works.
   #
   # Instead, we use a plain [puts stderr], which when the
   # Tk console is active will print the messages into that
   # console in red. (Note: Wrap this in a catch in case
   # stderr has been closed.)
   catch {puts stderr $newtext}
}

proc Oc_WindowsMessageBoxLogMessage {msg type src args} {
   # Base log handler option on Windows (no Tk).
   global errorInfo errorCode
   set ei $errorInfo
   set ec $errorCode
   if {[string compare "No stack available" $ei]==0} {
      # No error stack, so insert call stack
      if {![catch {Oc_StackTrace} _]} {
         set ei $_
      }
   }
   if {[catch {Oc_Main GetInstanceName} instancename]} {
      # Protect against initialization errors
      set instancename INIT
   }
   if {[catch {clock format [clock seconds] -format "%Y-%b-%d %T"} \
           timestamp]} {
      set timestamp "Unknown time"
   }
   set maxLines 42
   set text "<[pid]> $instancename $src $type:\n$msg"
   if {[string compare $type error] == 0} {
      append text "\n----------- "
      append text $timestamp
      append text "\nStack:\n$ei\n-----------\n"
      append text "Additional info: $ec"
   }
   set newtext [join [lrange [split $text \n] 0 $maxLines] \n]
   if {[string compare $text $newtext] != 0} {
      append newtext "\n(message truncated)"
   }
   Oc_WindowsMessageBox $newtext
}

proc Oc_TkLogMessage {msg type src args} {
   # Log handler option for when Tk is available.  If Ow_Dialog is
   # loaded, then uses that for message display, otherwise falls back
   # to tk_dialog.  The former supports scrolling, window resizing,
   # and text copying, so is preferable when available.  Ow_Dialog can
   # be activated with
   #
   #    catch {
   #       package require Ow
   #       auto_load Ow_Dialog ;# Enables 'info procs Ow_Dialog'
   #    }
   #
   # If the application root window has been destroyed (typically
   # as part of the exit process), the output is written to stderr
   # instead.
   #
   # NB: This handler launches a modal dialog box displaying the error
   #     message, and waits for user response. The event loop will be
   #     serviced during this wait, so in an asynchronous environment
   #     additional log events may be generated which bring up
   #     additional Oc_TkLogMessage dialog boxes. Asynchronous
   #     handlers that call Oc_Log Log should therefore be coded with
   #     the possibility of reentrant calls.
   global errorInfo errorCode
   foreach {ei ec} [list $errorInfo $errorCode] {break}
   if {[catch {winfo exists .} result] || !$result} {
      # Main application window '.' has been destroyed.
      set code [catch {
         uplevel 1 [list Oc_StderrLogMessage $msg $type $src {*}$args]
      } result]
      return -code $code $result
   }
   option add *Dialog.msg.wrapLength 6i startupFile
   switch $type {
      info -
      status -
      debug {
         set default Continue
         set options [list Continue]
         set bitmap info
      }
      warning {
         set default Continue
         set options [list Die Stack Continue]
         set bitmap warning
         set stackoptions [list Die Continue]
         set stackdefault Continue
      }
      panic {
         set default Die
         set options [list Die Stack]
         set bitmap error
         set stackoptions [list Die]
         set stackdefault Die
      }
      error -
      default {
         set default Die
         set options [list Die Stack Continue]
         set bitmap error
         set stackoptions [list Die Continue]
         set stackdefault Die
      }
   }
   set i 0
   set switchbody {}
   if {[catch {Oc_Main GetInstanceName} instancename]} {
      # Protect against initialization errors
      set instancename INIT
   }
   if {[string compare "No stack available" $ei]==0} {
      # No error stack, so insert call stack
      if {![catch {Oc_StackTrace} _]} {
         set ei $_
      }
   } else {
      # Add supplemental trace info
      if {![catch {Oc_StackTrace} _]} {
         append ei "\nAdditional stack info:\n$_"
      }
   }
   foreach opt $options {
      if {[string match $opt $default]} {
         set defnum $i
         lappend switchbody -1 -
      }
      lappend switchbody $i
      switch $opt {
         Continue {
            lappend switchbody {}
         }
         Die {
            if {[string match panic $type]} {
               lappend switchbody {}
            } else {
               lappend switchbody {exit 1}
            }
         }
         Stack {
            lappend switchbody {
               set si 0
               set sswitchbody {}
               foreach opt $stackoptions {
                  if {[string match $opt $stackdefault]} {
                     set sdefnum $si
                     lappend sswitchbody -1 -
                  }
                  lappend sswitchbody $si
                  switch $opt {
                     Continue {
                        lappend sswitchbody {}
                     }
                     Die {
                        # NB: If type is NOT "panic", then this code
                        # calls "exit 1" itself if the user selects
                        # Die. OTOH, if type IS "panic", then return w/o
                        # calling exit. In that setting the calling code
                        # knows it will be aborting regardless of the
                        # user selection, so this carve-out allows the
                        # caller the option of handling the error in
                        # some manner other than "exit 1".
                        if {[string match panic $type]} {
                           lappend sswitchbody {}
                        } else {
                           lappend sswitchbody {exit 1}
                        }
                     }
                  }
                  incr si
               }

               if {[llength [info procs Ow_Dialog]]==1} {
                  # As compared to tk_dialog, Ow_Dialog provides
                  # scrolling, resizing, and copying, so use
                  # Ow_Dialog if available.
                  switch [eval [list Ow_Dialog 1 \
                                   "$instancename Stack Trace" info \
                                   "$instancename Stack:\
                                  \n$ei\n----------\nAdditional\
                                  info: $ec" {} $sdefnum] \
                             $stackoptions] $sswitchbody
               } else {
                  # Fallback to tk_dialog
                  switch [eval [list tk_dialog .ocdefaultmessage \
                                   "$instancename Stack Trace" \
                                   "$instancename Stack:\
                                  \n$ei\n----------\nAdditional\
                                  info: $ec" info $sdefnum] \
                             $stackoptions] $sswitchbody
               }
            }
         }
      }
      incr i
   }
   if {[llength [info procs Ow_Dialog]]==1} {
      # As compared to tk_dialog, Ow_Dialog provides scrolling,
      # resizing, and copying, so use Ow_Dialog if available.
      switch [eval [list Ow_Dialog 1 \
                       "<[pid]> $instancename $src $type:" $bitmap \
                       "<[pid]> $instancename $src $type:\n$msg" \
                       {} $defnum] $options] $switchbody
   } else {
      switch [eval [list tk_dialog .ocdefaultmessage \
                       "<[pid]> $instancename $src $type:" \
                       "<[pid]> $instancename $src $type:\n$msg" \
                       $bitmap $defnum] $options] $switchbody
   }
}

Oc_Class Oc_Log {
   array common db {, ""}

   proc AddType {type} {db} {
      if {[regexp , $type]} {
         return -code error \
            "The character ',' is not allowed in a message type."
      }
      if {![info exists db(,$type)]} {
         foreach _ [array names db *,] {
            regexp ^(.*),$ $_ _ src
            array set db [list $src,$type $db($src,)]
         }
      }
   }

   proc Types {} {
      set result [list]
      foreach _ [array names db ,*] {
         lappend result [string trimleft $_ ,]
      }
      return $result
   }

   proc AddSource {src} {db} {
      if {[regexp , $src]} {
         return -code error \
            "The character ',' is not allowed in a message source."
      }
      if {![info exists db($src,)]} {
         foreach _ [array names db ,*] {
            regexp ^,(.*)$ $_ _ type
            array set db [list $src,$type $db(,$type)]
         }
      }
   }

   proc Sources {} {
      set result [list]
      foreach _ [array names db *,] {
         lappend result [string trimright $_ ,]
      }
      return $result
   }

   proc SetLogHandler {hdlr type {src ""}} {db} {
      if {![info exists db($src,$type)]} {
         return -code error "Unknown (source,type) pair: ($src,$type)"
      }
      set db($src,$type) $hdlr
   }

   proc GetLogHandler {type {src ""}} {db} {
      if {![info exists db($src,$type)]} {
         return -code error "Unknown (source,type) pair: ($src,$type)"
      }
      return $db($src,$type)
   }

   proc SetDefaultHandler { handler } {
      # Oc_DefaultLogMessage is a pseudonym used by Oc_Log for handling
      # log messages. This routine selects what handler to use as the
      # "default". Use Oc_Log SetLogHandler to override the default
      # for particular message types and sources.
      interp alias {} Oc_DefaultLogMessage {} $handler
   }

   proc GetDefaultHandler {} {
      set handler_alias [interp alias {} Oc_DefaultLogMessage]
      if {[llength $handler_alias]==0} {
         return -code error "Oc_DefaultLogMessage not set"
      }
      return $handler_alias
   }

   proc Log {msg {type ""} {src ""} {msgid ""}} {db} {
      # prevent infinite loops when Oc_EventHandlers log messages
      if {[string compare Oc_EventHandler $src]} {
         # Event generation is more extensible logging mechanism.
         # Interested loggers can come and go by creating/destroying
         # handlers.
         Oc_EventHandler Generate $class Log -src $src -type $type \
            -msg $msg -msgid $msgid
      }
      if {[info exists db($src,$type)]} {
         set handler $db($src,$type)
      } elseif {[info exists db(,$type)]} {
         # No handler registered for $src,$type pair; if $type is known,
         # then fallback to default handler for $type
         set handler $db(,$type)
      } else {
         return -code error "Unknown (source,type) pair: ($src,$type)"
      }
      if {[string match {} $handler]} {
         # No handler, do nothing
         return
      }

      global errorInfo errorCode
      set stack "$errorInfo\n($errorCode)"
      if {[catch {
         uplevel #0 [linsert $handler end $msg $type $src $msgid]
      } ret]} {
         if {[string match $class $src] && [string match error $type]} {
            # Registered handler for errors from this class failed.
            # Raising an error from this class would lead to another
            # failure -- infinite loop.  To avoid this, fall back on
            # the default message handler.
            if {[catch {
               uplevel #0 [list Oc_DefaultLogMessage $msg error $class $msgid]
            }]} {
               # If even *that* fails, try writing to stderr
               set msg [join [split $msg \n] \n\t]
               set emsg "<[pid]> $class error:\nNo usable handler\
                  to report message"
               if {![string match {} $msgid]} {
                  append emsg " (msgid: $msgid)"
               }
               append emsg ".   Message was:\n\t$msg"
               catch { puts stderr $emsg ; flush stderr}
            }
            return
         }
         set msg [join [split $msg \n] \n\t]
         set ret [join [split $ret \n] \n\t]
         set stack [join [split $stack \n] \n\t]
         set lstack [join [split "$errorInfo\n($errorCode)" \n] \n\t]
         set fmsg "LogHandler '$handler' failed\n\treporting message\
                   of type '$type'\n\tfrom source '$src'"
         if {![string match {} $msgid]} {
            append fmsg " (msgid: $msgid)"
         }
         append fmsg ".\n    Original\
                  message:\n\t$msg\n    LogHandler '$handler'\
                  error:\n\t$ret\n    Original stack:\n\t$stack\n   \
                  LogHandler stack:\n\t$lstack"
         $class Log $fmsg error $class $msgid
      }
   }

   ClassConstructor {
      Oc_Log AddSource Oc_Class
      Oc_Log AddSource Oc_Log

      Oc_Log AddType panic    ;# Fatal errors
      Oc_Log AddType error    ;# Non-fatal errors reported via Tcl's error
                              ;# unwinding
      Oc_Log AddType warning  ;# Non-fatal errors reported some other way
                              ;# (like from deep within the C++ code)
      Oc_Log AddType info     ;# A noteworthy, unusual event occurred,
                              ;# but not an error.
      Oc_Log AddType status   ;# The passing of a routine event
                              ;# (like an iteration count)
      Oc_Log AddType debug    ;# Detailed messages useful only for
                              ;# development.

      foreach s {"" Oc_Class Oc_Log} {
         Oc_Log SetLogHandler Oc_DefaultLogMessage panic $s
         Oc_Log SetLogHandler Oc_DefaultLogMessage error $s
         Oc_Log SetLogHandler Oc_DefaultLogMessage warning $s
         Oc_Log SetLogHandler Oc_StderrLogMessage info $s
      }

      global tcl_platform
      if {[Oc_Main HasTk]} {
         catch {
            package require Ow
            auto_load Ow_Dialog ;# Enables 'info procs Ow_Dialog'
            foreach s {"" Oc_Class Oc_Log} {
               # If available, use Ow_Message for info messages too.
               # However, set this as Oc_DefaultLogMessage rather than
               # Ow_Message directly to allow Oc_ForceStderrDefaultMessage
               # to override.
               Oc_Log SetLogHandler Oc_DefaultLogMessage info $s
            }
         }
         Oc_Log SetDefaultHandler Oc_TkLogMessage
      } elseif {[string match windows $tcl_platform(platform)] \
                   && [llength [info commands Oc_WindowsMessageBox]]} {
         Oc_Log SetDefaultHandler Oc_WindowsMessageBoxLogMessage
      } else {
         Oc_Log SetDefaultHandler Oc_StderrLogMessage
      }
   }

}

proc Oc_ForceStderrDefaultMessage {} {
   # For backwards compatibility and convenience
   Oc_Log SetDefaultHandler Oc_StderrLogMessage
}

# Redefine bgerror to use Oc_Log
proc bgerror {msg} {
   global errorCode errorInfo
   if {[string match OC [lindex $errorCode 0]]} {
      Oc_Log Log $msg error [lindex $errorCode 1]
   } else {
      Oc_Log Log $msg error
   }
}

# Redefine tclLog (Tcl 8.0+) to use Oc_Log
proc tclLog {string} {
   Oc_Log Log $string warning
}

