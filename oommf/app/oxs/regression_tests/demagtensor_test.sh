#!/bin/bash
# FILE: demagtensor_test.sh
#
# PURPOSE: Bash script that produces 'oommf demagtensor' output which
#   can be compared against previous results for regression testing.
#
# Compare the output of this script to the file
#
#    oommf/oxs/regression_tests/demagtensor_test.dat
#
# Alternatively, the '-file Nfile' option can be checked
#
#   $TCLSH $OOMMF demagtensor $hx $hy $hz \
#     $((imax*hx+hx)) $((jmax*hy+hy)) $((kmax*hz+hz)) \
#     -file - | grep -v '^#' > check.dat
#
# Or you can use the for loops to generate points to feed into
# demagtensor using its -infile option:
#   for k in $(seq 0 $kmax) ; do
#       z=$((hz*k))
#       for j in $(seq 0 $jmax) ; do
#           y=$((hy*j))
#           for i in $(seq 0 $imax) ; do
#               x=$((hx*i))
#               echo $x $y $z
#           done
#       done
#   done | $TCLSH $OOMMF demagtensor $hx $hy $hz -infile - > checkb.dat
#

TCLSH=tclsh
OOMMF=../../../oommf.tcl
hx=1
hy=2
hz=3
imax=5
jmax=3
kmax=4

for k in $(seq 0 $kmax) ; do
    z=$((hz*k))
    for j in $(seq 0 $jmax) ; do
        y=$((hy*j))
        for i in $(seq 0 $imax) ; do
            x=$((hx*i))
            printf "%25s  %25s  %25s  %25s  %25s  %25s\n" \
                   $($TCLSH $OOMMF demagtensor $hx $hy $hz $x $y $z \
                         | grep -v '^---')
            # Note: Use printf %s ... to remove newlines and properly
            # space demagtensor output. Don't use printf %e format
            # because that will convert the text values to doubles
            # which may introduce rounding errors.
        done
    done
done
