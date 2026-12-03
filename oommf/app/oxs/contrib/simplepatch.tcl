#!/bin/sh
# FILE: simplepatch.tcl
#
# Simple implementation of unix 'patch' utility in Tcl.
# Only recognizes unified diffs, missing lots of options.
#
#    v--Edit here if necessary \
exec tclsh "$0" ${1+"$@"}
########################################################################

set slip_lines 100 ;# Number of slippage lines to allow when finding match
set slip_offset_adjust 1 ;# Adjust target line by last offset
## Slip allowance is a bit tricky for large files with a lot of patch
## hunks. Instead of or in addition to slip_offset_adjust, one might
## want to automatically enlarge slip_lines for file size and/or offset
## from start of file.

proc Usage { {chan stdout} {exitcode 999} } {
   puts $chan \
      {Usage: tclsh simplepatch.tcl [-p #] [-s #] [-R] [-d dir] [--dry-run] < patchfile}
   puts $chan { -p # is the number of leading path components to strip}
   puts $chan " -s # is allowed slippage lines (default $::slip_lines)"
   puts $chan { -R reverses the patch}
   puts $chan { -d dir specifies the starting directory}
   puts $chan { --dry-run tests patches without making changes}
   puts $chan {The following options are ignored:}
   puts $chan { -f --binary --no-backup-if-mismatch}
   puts $chan "Note 1: For use with unified diffs only."
   puts $chan "Note 2: Output encoding is utf-8, regardless of input."
   puts $chan "Note 3: Does not check hunk application order."
   exit $exitcode
}

proc CheckMatch { data search_line match_text } {
   # Returns true if data starting at search_line exactly matches
   # match_text.
   if {$search_line<0 ||
       $search_line + [llength $match_text] > [llength $data]} {
      return 0
   }
   set i $search_line
   foreach line $match_text {
      if {[string compare $line [lindex $data $i]]!=0} {
         return 0 ;# Match fail
      }
      incr i
   }
   return 1 ;# Hunks match
}

proc FindMatch { data search_line match_text } {
   # Returns the index number of the hunk that exactly matches
   # match_text which is closest to search_line but no more that +/-
   # slip+lines away. Returns -1 if no match found.
   # NOTE: search_line should be the original offset specified in the
   # patch @@ line, plus any adjustment arising from preceding
   # replacements.

   # First see if data starting at search_line matches.
   if {[CheckMatch $data $search_line $match_text]} {
      return $search_line
   }
   # Otherwise, check offsets from +/-1 to +/-slip_lines
   for {set i 1} {$i <= $::slip_lines} {incr i} {
      set tst_line [expr {$search_line + $i}]
      if {[CheckMatch $data $tst_line $match_text]} {
         return $tst_line
      }
      set tst_line [expr {$search_line - $i}]
      if {[CheckMatch $data $tst_line $match_text]} {
         return $tst_line
      }
   }
   return -1
}

proc ApplyPatches { filename patches reverse_patch } {
   # Return is a two-element list:
   #  { Total number of hunks, List of bad hunks}
   if {$reverse_patch} { ;# Reverse patch
      set add_marker -
      set del_marker +
   } else {        ;# Forward (usual) patch
      set add_marker +
      set del_marker -
   }

   # Read file into memory
   if {[file exists $filename]} {
      set chan [open $filename r]
      catch {fconfigure $chan -profile tcl8} ;# Support both CP1252 and
                                              # utf-8 encodings (Tcl 9+)
      set data [split [read -nonewline $chan] "\n"]
      close $chan
   } else {
      # Assume this is to be a new file.
      set data {}
   }

   # Apply patches to memory image
   set hunk_count 0
   set hunk_good_count 0
   set bad_hunks [list]
   set offset -1  ;# Patch line numbers start with 1
   ## This is the offset between the patch set match index and the input
   ## file "data" list. The match text in the data list is updated in
   ## place with the replacement text throughout processing, so the
   ## after each replacement the offset needs to be adjusted by the
   ## difference between the match text size and the replacement match
   ## size.

   set last_slip_offset 0 ;# If ::slip_offset_adjust is true, then
   ## adjust each patch match index by the slip offset from the last
   ## successful match. If a text has had a significant amount of text
   ## added or deleted in a manner distributed thoughout the file, then
   ## patches applied at the end of the file will experience greater
   ## shift than those at the beginning; slip_offset_adjust is an
   ## attempt to account for this effect.

   set start_lines [lsearch -all -regexp $patches {^@@[\s0-9,+-]+@@}]
   # Note: In normal diffs the "start lines" start and end with "@@". In
   #       git diffs the second "@@" pair is followed by the enclosing
   #       function or proc name.
   if {[llength $start_lines]==0} {
      puts stderr "ERROR: No hunks in patch set for file $filename"
      exit 102
   }
   lappend start_lines [llength $patches]
   set start [lindex $start_lines 0]
   foreach stop [lrange $start_lines 1 end] {
      # Note: There may be trailing garbage (e.g., "Only in ..." lines)
      #       at the tail of the patch, so use the hunk line ranges
      #       to determine where the hunk ends.
      incr hunk_count
      set match_text {}
      set replacement_text {}

      # Extract hunk size info from hunk header
      if {![regexp \
       {^@@\s+[-]([0-9,]+)\s+[+]([0-9,]+)\s+@@} \
               [lindex $patches $start] dummy arange brange]} {
         puts stderr "ERROR: Can't parse hunk start line -->"
         puts stderr [lindex $patches $start]
         puts stderr "<-------------------------------------"
         exit 104
      }
      if {$reverse_patch} {
         set tmp $arange ; set arange $brange ; set brange $tmp
      }
      if {![regexp {^([0-9]+)} $arange dummy search_line]} {
         puts stderr "ERROR: Can't parse hunk start line -->"
         puts stderr [lindex $patches $start]
         puts stderr "<-------------------------------------"
         exit 106
      }
      if {![regexp {,([0-9]+)$} $arange dummy alength]} {
         # Default text length is 1
         set alength 1
      }

      if {![regexp {^([0-9]+)} $brange dummy apply_line]} {
         puts stderr "ERROR: Can't parse hunk apply line -->"
         puts stderr [lindex $patches $start]
         puts stderr "<-------------------------------------"
         exit 106
      }
      if {![regexp {,([0-9]+)$} $brange dummy blength]} {
         # Default text length is 1
         set alength 1
      }

      # Split hunk into before and after versions
      foreach line [lrange $patches [expr {$start+1}] [expr {$stop-1}]] {
         switch -exact -- [string index $line 0] [subst -nocommands {
            $del_marker {
               lappend match_text [string range \$line 1 end]
            }
            $add_marker {
               lappend replacement_text [string range \$line 1 end]
            }
            default {
               lappend match_text [string range \$line 1 end]
               lappend replacement_text [string range \$line 1 end]
            }
         }]
         if {[llength $match_text] == $alength \
                && [llength $replacement_text] == $blength} {
            break  ;# Hunk complete
         }
      }
      if {[llength $match_text] != $alength \
             || [llength $replacement_text] != $blength} {
         puts stderr "ERROR: Can't process hunk #$hunk_count\
                      starting with -->"
         puts stderr [join [lindex $patches $start] "\n"]
         puts stderr "<-------------------------------------"
         exit 108
      }
      if {$search_line == 0 && [llength $match_text]==0} {
         # Empty original file
         set match_line 0
      } else {
         incr search_line $offset
         if {$::slip_offset_adjust>0} { ;# Constant adjustment
            incr search_line $last_slip_offset
         }
         set match_line [FindMatch $data $search_line $match_text]
      }
      if {$match_line<0} {
         puts stderr "ERROR: Can't find match for hunk #$hunk_count -->"
         puts stderr [lindex $patches $start]
         puts stderr [join $match_text "\n"]
         puts stderr "<-------------------------------------"
         lappend bad_hunks $hunk_count
      } else {
         set match_end [expr {$match_line + [llength $match_text] -1}]
         set data [lreplace $data $match_line $match_end \
                      {*}$replacement_text]
         set last_slip_offset [expr {$match_line - $apply_line + 1}]
         puts " Hunk #$hunk_count succeeded at [expr {1+$match_line}]\
               (offset $last_slip_offset lines)."
         set offset [expr {$offset + [llength $replacement_text] \
                              - [llength $match_text]}]
         incr hunk_good_count
      }
      set start $stop
   }
   # Write out modifications
   if {!$::dry_run && $hunk_good_count>0} {
      set chan [open $filename w]
      puts $chan [join $data "\n"]
      close $chan
   }
   if {$hunk_good_count + [llength $bad_hunks] != $hunk_count} {
      puts stderr "Hunk tracking error: good hunks=$hunk_good_count\
            + bad hunks=[llength $bad_hunks] != total hunks=$hunk_count"
      exit 109
   }
   return [list $hunk_count $bad_hunks]
}


# Command line option processing
set path_strip 0
set reverse_patch 0
set dry_run 0
set change_directory {}
set i 0
while {$i<[llength $argv]} {
   set option [lindex $argv $i]
   if {[string compare {-p} $option]==0 && \
          $i+1<[llength $argv] } {
      set ni [expr {$i+1}]
      set path_strip [lindex $argv $ni]
      if {![string is integer $path_strip] || $path_strip<0} {
         puts stderr "Invalid path strip request: $path_strip"
         exit 10
      }
      set argv [lreplace $argv $i $ni]
   } elseif {[regexp {^-p([0-9]+)$} $option dummy cnt]} {
      set path_strip $cnt
      set argv [lreplace $argv $i $i]
   } elseif {[regexp {^-R$} $option]} {
      set reverse_patch 1
      set argv [lreplace $argv $i $i]
   } elseif {[string compare {-d} $option]==0 && \
                $i+1<[llength $argv] } {
      set ni [expr {$i+1}]
      set change_directory [lindex $argv $ni]
      if {![file isdirectory $change_directory]} {
         puts stderr "Invalid directory request: $change_directory"
         exit 15
      }
      set argv [lreplace $argv $i $ni]
   } elseif {[string compare {-s} $option]==0 && \
                $i+1<[llength $argv] } {
      set ni [expr {$i+1}]
      set slip_lines [lindex $argv $ni]
      set argv [lreplace $argv $i $ni]
   } elseif {[string compare {--dry-run} $option]==0} {
      set dry_run 1
      set argv [lreplace $argv $i $i]
   } elseif {[string compare {-h} $option]==0 \
             || [string compare {--help} $option]==0 } {
      Usage
   } elseif {[string compare -f $option] == 0 \
                || [string compare --binary $option] == 0 \
                || [string compare --no-backup-if-mismatch $option] == 0} {
      # Ignored option
      set argv [lreplace $argv $i $i]
   } else {
      puts stderr "Unrecognized option: $option"
      Usage stderr 19
   }
}

if {![string match {} $change_directory]} {
   if {[catch {cd $change_directory} errmsg]} {
      puts stderr "ERROR: Unable to cd to \"$change_directory\""
      puts stderr " ERRMSG: $errmsg"
      exit 20
   }
}

set patch [split [read -nonewline stdin] "\n"]

# Remove comment and "Only in" lines at top of patch
set start_index 0
while {[string match \#* [lindex $patch $start_index]] \
          || [string match {Only in *} [lindex $patch $start_index]]} {
   incr start_index
}
set patch [lreplace $patch 0 $start_index-1]

# Multi-file diffs include a "^diff ..." line between each file set,
# but this may be omitted for single file diffs. Simplify handling
# for the latter case.
if {![string match {diff *} [lindex $patch 0]] \
       && [regexp {^--- } [lindex $patch 0]] \
       && [regexp {^\+\+\+ } [lindex $patch 1]]} {
   if {[catch {
      set filea [lindex $patch 0 1]
      set fileb [lindex $patch 1 1]
   } errmsg]} {
      puts stderr "Patch file parsing error: $errmsg"
      exit 30
   }
   set patch [linsert $patch 0 [list diff -u $filea $fileb]]
}


# Check that input looks like a patch file
if {[regexp {^commit [0-9a-f]+$} [lindex $patch 0]]} {
   # Probable 'git show' output
   set index [lsearch -regexp $patch {^(diff --git |---)}]
   if {$index>=0} {
      set patch [lrange $patch $index end]
   }
}
if {[string match {diff *} [lindex $patch 0]]} { ;# Usual diff case
   set patchstart 1
} elseif {[string match {--- *} [lindex $patch 0]]} { ;# Single file diff
   set patchstart 0
} else {
   puts stderr "First line of patch file does not look like diff output:"
   puts stderr [lindex $patch 0]
   exit 30
}

# git diffs slip an "index..." line between each "diff <file1> <file2>"
# and "--- <file1>" line, e.g.,
#
#   diff --git a/fiz/foo.tcl b/fiz/foo.tcl
#   index cf2fc6f71..51e065448 100644
#   --- a/fiz/foo.tcl
#   +++ b/fiz/foo.tcl
#   @@ -276,6 +275,7 @@ proc ReadFile { filename } {
#        # Mesh loads in with +z forward, so transform
#
# Check and remove the "index" lines
foreach i [lreverse [lsearch -regexp -all $patch {^diff --git}]] {
   if {[regexp {^index } [lindex $patch $i+1]]} {
      set patch [lreplace $patch $i+1 $i+1]
   }
}

# Collect patchsets
set check_patchsets [lsearch -all -regexp $patch {^---}]
set patchsets {}
foreach line $check_patchsets {
   if {[string match {diff *} [lindex $patch $line-1]] && \
          [string match {+++ *} [lindex $patch $line+1]] && \
          [string match {@@ *} [lindex $patch $line+2]]} {
      lappend patchsets [expr {$line-1}]
   }
}
if {[llength $patchsets]==0} {
   puts stderr "No patch sets found in patch file"
   exit 40
}

# To simplify processing, add a dummy marker at patchsets end
lappend patchsets [llength $patch]

# Group patch sets by file
set file_patches [dict create]
set patch_start 0
set errcount 0
foreach patch_end [lrange $patchsets 1 end] {
   set onepatch [lrange $patch $patch_start $patch_end-1]
   # The source "---" line in normal (non-git) diffs have the format
   #    --- <filename> 2022-01-22 02:39:23.919149032 -0500
   # OTOH, git diffs have just
   #    --- <filename>
   # w/o the timestamp. git diffs can be identified by the preceding
   # "diff" line, that looks like
   #    diff --git <file1> <file2>
   # Handle the two casses
   set origline [lindex $onepatch 1]
   if {[regexp {^diff --git } [lindex $onepatch 0]]} {
      # git diff
      # Note: git diffs have an "index ..." line following the
      # "diff --git ..." line, but in this script we've removed
      # the index line before this point to make the diff and
      # git-diff processing more similar.
      if {![regexp {^---\s+(.+)$} $origline _ filename]} {
         puts stderr "ERROR: Bad git patch? (skipping) ---"
         puts stderr [join $onepatch "\n"]
         puts stderr "--------------------------------"
         incr errcount
         set patch_start $patch_end
         continue
      }
   } else {
      # non-git diff
      if {![regexp {^---\s+(.*\S)\s+[0-9-]+\s+[0-9:.]+(\s+[0-9+-]+|)$} \
               $origline _ filename]} {
         puts stderr "ERROR: Bad patch? (skipping) ---"
         puts stderr [join $onepatch "\n"]
         puts stderr "--------------------------------"
         incr errcount
         set patch_start $patch_end
         continue
      }
   }
   set filename [string trim $filename]

   # Remove leading path components as requested
   set workname [file join {*}[lrange [file split $filename] $path_strip end]]

   # Check that the file is either readable, or else that the patch
   # is creating a new file.
   if {[file readable $workname] || \
          (![file exists $workname] && \
              [regexp {^@@[[:space:]]+-0,0[[:space:]]+1,[0-9]+[[:space:]]+@@$} \
                  [lindex $onepatch 0]] && \
              [lsearch -glob -not {+*} [lrange $onepatch 1 end]] < 0)} {
      dict lappend file_patches $workname [lrange $onepatch 3 end]
   } else {
      puts stderr "ERROR: File \"$workname\" is not readable. (skipping)"
      incr errcount
   }
   set patch_start $patch_end
}

if {$errcount} {
   puts stderr "ERROR: $errcount patch processing errors"
   exit 42
}

# Apply patches
set namelength 0
set total_hunks 0
set total_reject_count 0
set total_bad_hunks [list]
foreach fn [dict keys $file_patches] {
   if {[string length $fn]>$namelength} {
      set namelength [string length $fn]
   }
}
dict for {filename patches} $file_patches {
   if {$::dry_run} {
      puts [format "Testing  file %${namelength}s" $filename]
   } else {
      puts [format "Patching file %${namelength}s" $filename]
   }
   lassign [ApplyPatches $filename [join $patches] $reverse_patch] \
      hunks bad_hunks
   puts [format " applied %2d hunks out of %2d" \
            [expr {$hunks-[llength $bad_hunks]}] $hunks]
   incr total_hunks $hunks
   if {[llength $bad_hunks]>0} {
      lappend total_bad_hunks [list $filename {*}$bad_hunks]
      incr total_reject_count [llength $bad_hunks]
   }
}

puts [format "\nTotal applied %d hunks out of %d" \
         [expr {$total_hunks - $total_reject_count}] $total_hunks]

if {$total_reject_count>0} {
   puts "Failed hunks:"
   foreach bh $total_bad_hunks {
      puts " [lindex $bh 0], hunks: [lrange $bh 1 end]"
   }
   exit 1
}

exit 0   ;# Success
