#!/bin/sh
# -*-Tcl-*-
# FILE: perfsupp.tcl               -*-Mode: tcl-*-
#
# Script to read output from a earlier perftest.tcl run
# and produce supplemental tables.
#
# NOTE 1: The derived tables may differ slightly from values provided
#         directly by perftest.tcl due to differences in the precision
#         of the TpFE (or TpFEpc) values used in the computation.
#
# NOTE 2: Missing table values should be marked with a "-" character.
#
# NOTE 3: Output will be generated for each TpFE (time per field evaluation)
#         and TpFEpc (time per field evaluation per cell) table encountered.
#         If the input has both for a given run, then you'll get duplicate
#         output. In this case use the -inputonly switch to select one or
#         the other.
#
#    v--Edit here if necessary \
exec tclsh "$0" ${1+"$@"}

proc Usage {} {
   puts "Script perfsupp.tcl augments perftest.tcl output with derived tables."
   puts "Usage: tclsh perfsupp.tcl \[-noheader\] \[-inputonly itype\]\
           \[otypes\] <perftest.dat"
   puts "where itype is one of"
   puts "    timeeval timecell"
   puts "and otypes is one or more of the following:"
   puts " timeeval timecell efficiency speedup"
   puts "Default otypes is all of the above."
   exit 0
}

if {[lsearch -regexp $argv {^-+(h|help)$}]>=0} {
   Usage
}

set noheader 0
set headflag [lsearch -regexp $argv {^-+nohead}]
if {$headflag>=0} {
   set argv [lreplace $argv $headflag $headflag]
   set noheader 1
}

set inputtypes [list timeeval timecell]
set iflag [lsearch -regexp $argv {^-+inputonly}]
if {$iflag>=0} {
   set type [lindex $argv $iflag+1]
   if {[lsearch -exact $inputtypes $type]<0} {
      puts stderr "Invalid -inputonly request: $type"
      exit 99
   }
   set inputtypes $type
   set argv [lreplace $argv $iflag $iflag+1]
}

set table_types [list timeeval timecell efficiency speedup]
set table_select [dict create]

if {[llength $argv] == 0} {
   foreach elt $table_types { dict set table_select $elt 1 }
} else {
   foreach elt $table_types { dict set table_select $elt 0 }
   foreach elt $argv {
      set match_index [lsearch -regexp $table_types "^${elt}.*"]
      if {$match_index<0} {
         puts stderr "Unrecognized table type selection: $elt"
         exit 99
      }
      dict set table_select [lindex $table_types $match_index] 1
   }
}

# Column headers
set cshead "Cell size (nm)"
set cchead "Cell count"
set pdhead "Pad ratio"
set colheads [list $cshead $cchead $pdhead]
set rphead "--- Threads ---" ;# Right panel upper header

proc CenterString { width string } {
   set len [string length $string]
   if {$len<$width} {
      set rw [expr {($width-$len)/2}]
      set lw [expr {$width-$len-$rw}]
      set string [format "%*s%s%*s" $lw {} $string $rw {}]
   }
   return $string
}

proc AddCommas { ival } {
   if {[regsub {(.)(...)$} $ival {\1,\2} ival]} {
      while {[regsub {([^,])(...,)} $ival {\1,\2} ival]} {}
   }
   return $ival
}

proc ValueWidths { thddata precision } {
   namespace import ::tcl::mathfunc::max
   set cellsizes  0
   set cellcounts 0
   set pads       0
   set times      0
   foreach elt $thddata {
      lassign $elt cs cc pd thdtimes
      lappend cellsizes $cs
      lappend cellcounts $cc
      lappend pads $pd
      lappend times {*}[lsearch -regexp -inline -all $thdtimes {^[0-9.]+$}]
   }

   set bigcellsize [max {*}$cellsizes]
   set cswidth     [string length $bigcellsize]

   set bigcellcount [max {*}$cellcounts]
   set ccwidth      [string length [AddCommas $bigcellcount]]

   set bigpad  [max {*}$pads]
   set pdwidth [string length [format %.2f $bigpad]]

   set bigtime    [max {*}$times]
   set timewidth  [string length [format "%.*f" $precision $bigtime]]

   return [list $cswidth $ccwidth $pdwidth $timewidth]
}

proc ColumnWidths { thdcnts valuewidths } {
   namespace import ::tcl::mathfunc::max
   lassign $valuewidths \
      cswidth ccwidth pdwidth timewidth

   set cswidth  [max $cswidth [string length $::cshead]]

   set ccwidth  [max $ccwidth [string length $::cchead]]

   set pdwidth [max $pdwidth [string length $::pdhead]]

   set bigthdcnts [max {*}$thdcnts]
   set timewidth  [max $timewidth [string length $bigthdcnts]]

   return [list $cswidth $ccwidth $pdwidth $timewidth]
}

proc DecimalPadCellsizes { thddata } {
   # For clarity of presentations, align values in the cell size
   # column at their (possibly implied) decimal point.
   namespace import ::tcl::mathfunc::max
   set maxdec 0
   foreach elt $thddata {
      set cs [string trim [lindex $elt 0]]
      if {[regexp {\.[0-9]*} $cs bits]} {
         set maxdec [max $maxdec [string length $bits]]
      }
   }
   # if any of the cellsizes have a decimal point, then
   # pad all cellsizes so string right alignment will
   # align decimal points
   if {$maxdec == 0} { return $thddata }
   foreach elt $thddata {
      set tail [lassign $elt cs]
      set cs [string trim $cs]
      if {![regexp {(|\.[0-9]*)$} $cs bits]} {
         error "Cell size format error: $cs"
      }
      append cs [string repeat " " [expr {$maxdec-[string length $bits]}]]
      lappend newthddata [linsert $tail 0 $cs]
   }
   return $newthddata
}

proc BaseTable {titlefmt tsttype thdcnts thddata precision} {
   # Generic formatting of thddata as a table
   set numthds [llength $thdcnts]
   if {$numthds<1} { error "No thread timing data" }

   # Special formatting for cell sizes.
   set thddata [DecimalPadCellsizes $thddata]

   # Calculate table width dimensions
   set valuewidths  [ValueWidths $thddata $precision]
   set lvwidths [lrange $valuewidths 0 2]
   set tvwidth [lindex $valuewidths 3]

   set columnwidths [ColumnWidths $thdcnts $valuewidths]
   set lwidths [lrange $columnwidths 0 2]
   set twidth [lindex $columnwidths 3]

   set rpheadstr " $::rphead "
   set rpwidth [expr {($twidth+2)*$numthds}] ;# Right panel width
   set overhang [expr {[string length $rpheadstr]-$rpwidth}]
   if {$overhang>0} {
      # Right panel header wider than natural data block
      set rpwidth [string length $rpheadstr]
      set colfiller [expr {$overhang/$numthds}]
      incr twidth $colfiller
      set extra [expr {$overhang - $numthds*$colfiller}]
      set rtmargin [expr {$extra/2}]
      set ltmargin [expr {$extra - $rtmargin}]
      set rtmargin [string repeat " " $rtmargin]
      set ltmargin [string repeat " " $ltmargin]
   } else {
      set rtmargin [set ltmargin {}]
   }

   set lpwidth 0  ;# Left panel width
   foreach w $lwidths t $::colheads {
      append colrow [format " %*s " $w [CenterString $w $t]]
      set lpwidth [expr {$lpwidth + $w + 2}]
   }
   # Pause creating colrow to compute edge and center margins

   # Determing margins and typeset title
   set tablewidth [expr {$lpwidth+$rpwidth+1}]
   set title [format $titlefmt $tsttype]
   set overhang [expr {[string length $title]-$tablewidth}]
   if {$overhang>0} {
      # Title is wider than natural table width. Split excess
      # across left, center bar, and right margins.
      set ctrmgn [expr {$overhang/4}]
      set lfullmgn [expr {($overhang-2*$ctrmgn)/2}]
      set rfullmgn [expr {$overhang-$lfullmgn-2*$ctrmgn}]

      set ldashmgn [string repeat "-" $lfullmgn]
      set lfullmgn [string repeat " " $lfullmgn]

      set rdashmgn [string repeat "-" $rfullmgn]
      set rfullmgn [string repeat " " $rfullmgn]

      set ctrbar [string repeat " " $ctrmgn]
      append ctrbar "|"
      append ctrbar [string repeat " " $ctrmgn]

      set ctrplus [string repeat "-" $ctrmgn]
      append ctrplus "+"
      append ctrplus [string repeat "-" $ctrmgn]

      incr tablewidth $overhang
   } else {
      set rfullmgn [set lfullmgn {}]
      set rdashmgn [set ldashmgn {}]
      set ctrbar "|"
      set ctrplus "+"
   }
   set titlerow "|[CenterString $tablewidth $title]|"

   # Finish creating colrow
   append colrow "$ctrbar$ltmargin"
   foreach t $::thdcnts {
      append colrow [format " %*s " $twidth [CenterString $twidth $t]]
   }
   append colrow "$rtmargin"
   set colrow "|$lfullmgn$colrow$rfullmgn|"


   set topseprow "+[string repeat - $tablewidth]+"
   set seprow "+$ldashmgn"
   append seprow \
      "[string repeat - $lpwidth]$ctrplus[string repeat - $rpwidth]"
   append seprow "$rdashmgn+"

   set uppercolrow "|$lfullmgn[string repeat " " $lpwidth]"
   append uppercolrow $ctrbar
   append uppercolrow "[CenterString $rpwidth $rpheadstr]"
   append uppercolrow "$rfullmgn|"

   set table "$topseprow\n$titlerow\n$seprow\n"
   append table "$uppercolrow\n$colrow\n$seprow\n"

   foreach rowdata $thddata {
      append table "|$lfullmgn"
      set thddata [lassign $rowdata cs cc pd]
      set cc [AddCommas $cc]
      # Left pane
      foreach cw $lwidths vw $lvwidths v [list $cs $cc $pd] {
         set v [format "%*s" $vw $v] ;# Right justify value
         append table [format " %*s " $cw [CenterString $cw $v]]
      }
      append table "$ctrbar$ltmargin"
      # Right (timings) pane
      foreach t {*}$thddata {
         if {[string is double $t]} {
            set t [format "%*.*f" $tvwidth $precision $t] ;# Right justify value
         }
         append table [format " %*s " $twidth [CenterString $twidth $t]]
      }
      append table "$rtmargin$rfullmgn|\n"
   }
   append table "$seprow"

   return $table
}

proc TpFE_Table { tsttype thdcnts thddata } {
   # Time per Field Evaluation table
   # No processing of thddata required
   set titlefmt " *** Test %s, time per field evaluation, in ms *** "
   set precision 2
   return [BaseTable $titlefmt $tsttype $thdcnts $thddata $precision]
}

proc TpFEpC_Table { tsttype thdcnts thddata } {
   # Time per Field Evaluation per Cell table
   # Efficiency table
   set newdata {}
   foreach rowdata $thddata {
      lassign $rowdata cs cc pd thdtimes
      set newvals {}
      foreach time $thdtimes {
         # Note: TpFE times are in milliseconds.
         if {[string is double $time]} {
            set tpc [expr {1e6*$time/double($cc)}]
         } else {
            set tpc $time
         }
         lappend newvals $tpc
      }
      lappend newdata [list $cs $cc $pd $newvals]
   }
   set titlefmt " *** Test %s, time per field evaluation per cell, in ns *** "
   set precision 1
   return [BaseTable $titlefmt $tsttype $thdcnts $newdata $precision]
}

proc Efficiency_Table { tsttype thdcnts thddata } {
   # Efficiency table
   set newdata {}
   foreach rowdata $thddata {
      lassign $rowdata cs cc pd thdtimes
      # Efficiency in each row is scaled relative to the time 
      # and thread count for the first entry in the row
      unset -nocomplain scaling
      foreach basethds $thdcnts basetime $thdtimes {
         if {[string is double $basetime]} {
            set scaling [expr {double($basethds*$basetime)}]
            break
         }
      }
      if {![info exists scaling]} {
         lappend newdata [list $cs $cc $pd $thdtimes]
      } else {
         set newvals {}
         foreach thds $thdcnts time $thdtimes {
            if {[string is double $time]} {
               set efc [expr {$scaling/($time*$thds)}]
            } else {
               set efc $time
            }
            lappend newvals $efc
         }
         lappend newdata [list $cs $cc $pd $newvals]
      }
   }
   set titlefmt " *** Test %s, threading efficiency *** "
   set precision 2
   return [BaseTable $titlefmt $tsttype $thdcnts $newdata $precision]
}

proc SpeedUp_Table { tsttype thdcnts thddata } {
   # Speed-up table
   set newdata {}
   foreach rowdata $thddata {
      lassign $rowdata cs cc pd thdtimes
      # Speed up in each row is scaled by the time and number of threads
      # relative to the first entry in the row
      unset -nocomplain scaling
      foreach basethds $thdcnts basetime $thdtimes {
         if {[string is double $basetime]} {
            set scaling [expr {double($basethds*$basetime)}]
            break
         }
      }
      if {![info exists scaling]} {
         lappend newdata [list $cs $cc $pd $thdtimes]
      } else {
         set newvals {}
         foreach time $thdtimes {
            if {[string is double $time]} {
               set speedup [expr {$scaling/$time}]
            } else {
               set speedup $time
            }
            lappend newvals $speedup
         }
         lappend newdata [list $cs $cc $pd $newvals]
      }
   }
   set titlefmt " *** Test %s, speed-ups *** "
   set precision 1
   return [BaseTable $titlefmt $tsttype $thdcnts $newdata $precision]
}

proc PrintTables {tsttype thdcnts thddata} {
   global table_select
   if {[dict get $table_select timeeval]} {
      puts {}
      puts [TpFE_Table $tsttype $thdcnts $thddata]
   }
   if {[dict get $table_select timecell]} {
      puts {}
      puts [TpFEpC_Table $tsttype $thdcnts $thddata]
   }
   if {[dict get $table_select efficiency]} {
      puts {}
      puts [Efficiency_Table $tsttype $thdcnts $thddata]
   }
   if {[dict get $table_select speedup]} {
      puts {}
      puts [SpeedUp_Table $tsttype $thdcnts $thddata]
   }
   puts {}
}

set mode headseek
set tabletype {}
set tsttype [set thdcnts [set thddata [list]]]
set header [list]
while {[gets stdin line]>=0} {
   switch -exact $mode {
      headseek {
         if {![regexp {^\s*\+---*\+\s*$} $line]} {
            if {[llength $header]>0 \
                   || [string length [string trim $line]]>0} {
               # Exclude leading blank lines
               lappend header $line
            }
         } else {
            if {!$noheader} {
               set header [string trimright [join $header "\n"]]
               if {[string length $header]>0} {
                  puts $header
               }
            }
            set header [list]
            set mode tableseek
            # Note: Drop leading "+---...---+" line
         }
      }
      tableseek {
         if {[regexp \
              {[*]+ +Test *([^,]+), time per field evaluation, in ms +[*]+} \
                 $line _ tsttype] \
                && [lsearch -exact $inputtypes timeeval]>=0 } {
            # Table found, and it's a "time per field evaluation" table.
            set tabletype TpFE_Table
            set mode countseek
         } elseif {[regexp \
              {[*]+ +Test *([^,]+), time per field evaluation per cell, in ns +[*]+} \
                 $line _ tsttype] \
                && [lsearch -exact $inputtypes timecell]>=0 } {
            # Table found, and it's a "time per field evaluation per cell"
            # table.
            set tabletype TpFEpC_Table
            set mode countseek
         } elseif {[regexp {\| +\*+ +Test +} $line]} {
            # Start of some other table type. Search for table end
            set mode endseek
         }
      }
      countseek {
         # Search for thread count lines
         if {[regexp {\| *Cell size.*Pad ratio *\|([^|]*)\|} $line _ cnts]} {
            set thdcnts [list {*}$cnts]
            set mode dividerseek
         }
      }
      dividerseek {
         # Search for divider between header and result data
         if {[regexp {\+---*\+---*\+} $line]} {
            set  mode threaddata
         }
      }
      threaddata {
        if {[regexp {\| *([0-9.]+) +([0-9,]+) +([0-9.]+) *\| *([^|]*)\|} \
                 $line _ cellsize cellcount padratio threadtimes]} {
           # Record table data
           set cellcount [string map [list , {}] $cellcount]
           set threadtimes [list {*}$threadtimes]
           if {[string equal TpFEpC_Table $tabletype]} {
              # Table type is "time per field evaluation per cell",
              # so threadtimes are ns per cell. Convert to ms.
              set mstimes [list]
              foreach thdtime $threadtimes {
                 if {[string is double $thdtime]} {
                    lappend mstimes [expr {$cellcount*$thdtime*1e-6}]
                 } else {
                    lappend mstimes "-"
                 }
              }
              set threadtimes $mstimes
           }
           lappend thddata [list $cellsize $cellcount $padratio $threadtimes]
         } else {
            # Search for end of table data block
            if {[regexp {\+---[-+]*---\+} $line]} {
               # Table end found. Print results and search
               # for next header or table.
               PrintTables $tsttype $thdcnts $thddata
               set thdcnts [set thddata [list]]
               set mode headseek
            }
         }
         # Otherwise, ignore line?
      }
      endseek {
         # Search for table end, skipping all lines along the way.
         if {![regexp {^\s*(\+---|\|)} $line]} {
            set mode headseek
         }
      }
   }
}
