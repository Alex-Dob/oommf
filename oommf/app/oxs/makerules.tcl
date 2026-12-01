# FILE: makerules.tcl
#
# This file controls the application 'pimake' by defining rules which
# describe how to build the applications and/or extensions produced by
# the source code in this directory.
#
# Verify that this script is being sourced by pimake
if {[llength [info commands MakeRule]] == 0} {
    error "'[info script]' must be evaluated by pimake"
}
#
########################################################################
# Allow these Makerules to be ignored
global env
if {[info exists env(OOMMF_NO_BUILD_OXS)]} {
    return -code continue
}

set executables [list oxs demagtensor]
# We do not yet distribute any Preisach models
#if {![info exists env(OOMMF_NO_BUILD_PREISACH)]} {
#    lappend executables opmsh
#}

# Base source modules
set objects {
    arrayscalarfield
    atlas
    chunkenergy
    director
    driver
    energy
    evolver
    ext
    exterror
    labelvalue
    lock
    mesh
    meshvalue
    output
    outputderiv
    oxs
    oxscmds
    oxsexcept
    oxsthread
    oxswarn
    scalarfield
    simstate
    threevector
    uniformscalarfield
    uniformvectorfield
    util
    vectorfield
}

# Extension modules.  Note that extsrcs includes relative path and .cc
# extension, whereas extobjs holds just bare base names.  Sort these
# so that any order-dependent bugs will at least be reproducible.
set extsrcs [lsort [glob -nocomplain -- [file join ext *.cc]]]
set extobjs {}
foreach src $extsrcs {
    lappend extobjs [file rootname [file tail $src]]
}

set lclsrcs [list]
foreach subdir [Oc_FindSubdirectories local] {
   lappend lclsrcs {*}[glob -nocomplain -directory $subdir -- *.cc *.cpp *.C *.cxx]
}
set lclsrcs [lsort $lclsrcs]
set lclobjs {}
foreach src $lclsrcs {
   lappend lclobjs [join [file split [file rootname $src]] _]
}
# Note: The lclsrcs compilation command further down assumes that the
# number and order of lclsrcs and lclobjs match.

# Library dependencies extension modules
set RULESGLOB [list *.rules]
set rules [list]
foreach subdir [Oc_FindSubdirectories local] {
   lappend rules {*}[glob -nocomplain -directory $subdir -types f {*}$RULESGLOB]
}
set lcllibs [list]
foreach fn $rules {
   # Each rules file is a Tcl script that potentially sets the variable
   # Oxs_external_libs to a list of external libraries (stems only)
   # needed by an extension. (Maintenance note: This code is also used
   # by the oxspkg "requires" command. Changes here should be reflected
   # there.)
   if {[file readable $fn]} {
      set chan [open $fn r]
      set contents [read $chan]
      close $chan
      set slave [interp create -safe]
      # In safe interps tcl_platform array includes the "platform"
      # but not "os". Add "os" to aid in library selection code.
      global tcl_platform
      $slave eval set tcl_platform(os) [list $tcl_platform(os)]
      $slave eval $contents
      if {![catch {$slave eval set Oxs_external_libs} libs]} {
	 lappend lcllibs {*}$libs
      }
      interp delete $slave
   }
}
set lcllibs [lsort -unique $lcllibs]

set cuda_settings {}
set cuda_objects {}
set cuda_link_options {}
set cuda_compile_options {}
if {[info exists env(OOMMF_CUDA_HOME)] && $env(OOMMF_CUDA_HOME) ne ""} {
    if {![string match linux-* [Platform Name]]} {
        error "The Oxs CUDA build requires Linux."
    }
    set cuda_home [file normalize $env(OOMMF_CUDA_HOME)]
    set cuda_libdir [file join $cuda_home lib64]
    if {[info exists env(OOMMF_CUDA_LIBDIR)]} {
        set cuda_libdir [file normalize $env(OOMMF_CUDA_LIBDIR)]
    }
    set cuda_arch all-major
    if {[info exists env(OOMMF_CUDA_ARCH)]} {
        set cuda_arch $env(OOMMF_CUDA_ARCH)
    }
    set cuda_nvcc [file join $cuda_home bin nvcc]
    set cuda_settings [list $cuda_nvcc $cuda_libdir $cuda_arch]
    set cuda_objects {demag-cuda-kernels uniformexchange-cuda-kernels rkf-cuda-kernels}
    set cuda_compile_options [list -[Platform Name] {-DOOMMF_OXS_CUDA}]
    set cuda_link_options [list -[Platform Name] \
        [list -L$cuda_libdir -Wl,-rpath,$cuda_libdir -lcufft -lcudart]]

    foreach stem {demag-cuda uniformexchange-cuda rkf-cuda} {
        set cuda_source [file join ext $stem.cu]
        set cuda_target [Platform Objects $stem-kernels]
        MakeRule Define {
            -targets $cuda_target
            -dependencies [list [Platform Name] $cuda_source \
                               [file join ext $stem-api.h] \
                               [file join ext demag-cuda-api.h] makerules.tcl]
            -script [list Oc_Exec Foreground $cuda_nvcc --std=c++14 -O2 \
                    -arch=$cuda_arch -c $cuda_source -o $cuda_target]
        }
    }
    set flexo_dir [file join local flexomeenergy]
    set flexo_source [file join $flexo_dir flexomeenergy-cuda.cu]
    if {[file isfile $flexo_source]} {
        lappend cuda_objects flexomeenergy-cuda-kernels
        set cuda_target [Platform Objects flexomeenergy-cuda-kernels]
        MakeRule Define {
            -targets $cuda_target
            -dependencies [list [Platform Name] $flexo_source \
                            [file join $flexo_dir flexomeenergy-cuda-api.h] \
                            [file join $flexo_dir flexomeenergy-cell.h] \
                            [file join ext demag-cuda-api.h] makerules.tcl]
            -script [list Oc_Exec Foreground $cuda_nvcc --std=c++14 -O2 -Iext \
                    -arch=$cuda_arch -c $flexo_source -o $cuda_target]
        }
    }
}

# pimake tracks source timestamps but not compiler or linker options.
# Invalidate just the affected artifacts when the build settings change.
set cuda_stamp [file join [Platform Name] demag-cuda.settings]
set previous_cuda_settings {}
if {[file exists $cuda_stamp]} {
    set chan [open $cuda_stamp r]
    set previous_cuda_settings [read $chan]
    close $chan
}
if {$cuda_settings ne $previous_cuda_settings} {
    DeleteFiles {*}[Platform Objects {demag-cuda demag-cuda-kernels uniformexchange-cuda uniformexchange-cuda-kernels local_flexomeenergy_flexomeenergy-cuda flexomeenergy-cuda-kernels rkf-cuda-kernels rungekuttaevolve}] \
                {*}[Platform Executables oxs]
    if {[llength $cuda_settings]} {
        file mkdir [Platform Name]
        set chan [open $cuda_stamp w]
        puts -nonewline $chan $cuda_settings
        close $chan
    } else {
        DeleteFiles $cuda_stamp
    }
}

set psrcs [lsort [glob -nocomplain -- [file join preisach *.cc]]]
set pobjs {}
foreach src $psrcs {
    lappend pobjs [file rootname [file tail $src]]
}

MakeRule Define {
    -targets		all
    -dependencies       [concat configure [Platform Specific appindex.tcl]]
}

MakeRule Define {
    -targets		configure
    -dependencies	[Platform Name]
}

MakeRule Define {
    -targets		[Platform Name]
    -dependencies	{}
    -script		{MakeDirectory [Platform Name]}
}

# Could use better support for this:
MakeRule Define {
    -targets		[Platform Specific appindex.tcl]
    -dependencies	[Platform Executables $executables]
    -script		[format {
        puts "Updating [Platform Specific appindex.tcl]"
        set f [open [Platform Specific appindex.tcl] w]
	foreach e {%s} {
            puts $f "
                Oc_Application Define {
                    -name		[list $e]
                    -version		2.1a0
                    -machine		[list [Platform Name]]
                    -file		[list [file tail \
					[Platform Executables [list $e]]]]
                }"
	}
        close $f
    } $executables]
}

set oxslibs {vf xp nb oc}
set fn [file join local makeextras.tcl]
if {[file readable $fn]} { source $fn }
MakeRule Define {
    -targets		[Platform Executables oxs]
    -dependencies	[concat [Platform Objects $objects] \
				[Platform Objects extinit] \
				[Platform Objects [concat $extobjs $cuda_objects]] \
				[Platform Objects $lclobjs] \
			        [Platform StaticLibraries $oxslibs] \
				[file join base tclIndex]]
    -script		[format {
			    Platform Link -obj {%s %s %s extinit} \
			            -lib {%s %s tk tcl} \
			            -sub CONSOLE -out oxs %s
			} $objects [concat $extobjs $cuda_objects] $lclobjs \
                          $oxslibs $lcllibs $cuda_link_options]
}

set dtobjs [list demagtensor demagcoef oxswarn oxsthread oxsexcept]
MakeRule Define {
    -targets		[Platform Executables demagtensor]
    -dependencies	[concat [Platform Objects $dtobjs] \
			        [Platform StaticLibraries $oxslibs] \
				[file join base tclIndex]]
    -script		[format {
			    Platform Link -obj {%s} \
			            -lib {%s tk tcl} \
			            -sub CONSOLE -out demagtensor
			} $dtobjs $oxslibs]
}
unset dtobjs
MakeRule Define {
   -targets	     [Platform Objects demagtensor]
   -dependencies     [concat [list [Platform Name]] \
           [[CSourceFile New _ demagtensor.cc -inc base] Dependencies]]
   -script           [format {Platform Compile C++ -opt 1 \
                         -inc [[CSourceFile New _ %s -inc base] DepPath] \
                         -out %s -src %s
                      } demagtensor.cc demagtensor demagtensor.cc]
}

MakeRule Define {
    -targets		[Platform Executables opmsh]
    -dependencies	[concat [Platform Objects $pobjs] \
			        [Platform StaticLibraries {nb oc}]]
    -script		[format {
			    Platform Link -obj {%s} \
			            -lib {nb oc tk tcl} \
			            -sub WINDOWS -out opmsh
			} $pobjs ]
}

foreach obj $objects {
    set src [file join base $obj.cc]
    MakeRule Define {
        -targets	[Platform Objects $obj]
        -dependencies	[concat [list [Platform Name]] \
		[[CSourceFile New _ $src] Dependencies]]
        -script		[format {Platform Compile C++ -opt 1 \
			        -inc [[CSourceFile New _ %s] DepPath] \
			        -out %s -src %s
			} $src $obj $src]
    }
}
unset obj src

set path base
foreach src $extsrcs {
    set obj [file rootname [file tail $src]]
    set compile_options {}
    if {$obj in {demag-cuda uniformexchange-cuda rungekuttaevolve}} {
        set compile_options $cuda_compile_options
    }
    MakeRule Define {
        -targets      [Platform Objects $obj]
        -dependencies [concat [list [Platform Name]] \
		[[CSourceFile New _ $src -inc $path] Dependencies]]
        -script       [format {Platform Compile C++ -opt 1 \
		-inc [[CSourceFile New _ %s -inc {%s}] DepPath] \
		-out %s -src %s %s
			} $src $path $obj $src $compile_options]
    }
    unset obj
}
catch {unset src}
unset path

set path [list base ext]
foreach src $lclsrcs obj $lclobjs {
    set compile_options {}
    if {$obj eq "local_flexomeenergy_flexomeenergy-cuda"} {
        set compile_options $cuda_compile_options
    }
    MakeRule Define {
        -targets      [Platform Objects $obj]
        -dependencies [concat [list [Platform Name]] \
		[[CSourceFile New _ $src -inc $path] Dependencies]]
        -script       [format {Platform Compile C++ -opt 1 \
		-inc [[CSourceFile New _ %s -inc {%s}] DepPath] \
		-out %s -src %s %s
			} $src $path $obj $src $compile_options]
    }
    unset obj
}
catch {unset src}
unset path

set path [list]
foreach src $psrcs {
    set obj [file rootname [file tail $src]]
    MakeRule Define {
        -targets      [Platform Objects $obj]
        -dependencies [concat [list [Platform Name]] \
		[[CSourceFile New _ $src -inc $path] Dependencies]]
        -script       [format {Platform Compile C++ -opt 1 \
		-inc [[CSourceFile New _ %s -inc {%s}] DepPath] \
		-out %s -src %s
			} $src $path $obj $src]
    }
    unset obj
}
catch {unset src}
unset path

##########################################################################
# extinit.cc and extinit.o files.  These might disappear in the future.
set src [file join base extinit.cc]
set header [file join base ext.h]
MakeRule Define {
    -targets		[Platform Objects extinit]
    -dependencies	[concat [list [Platform Name]] $src \
		        	[[CSourceFile New _ $header] Dependencies]]
    -script		[format {Platform Compile C++ -opt 1 \
			        -inc [[CSourceFile New _ %s] DepPath] \
			        -out extinit -src %s
			} $src $src]
}
unset src header
set extsources {}
set src [file join base extinit.cc]
MakeRule Define {
    -targets            $src
    -dependencies       $extsources
    -script             [concat MakeOxsExtInit $src $extsources]
}
unset src extsources
##########################################################################

MakeRule Define {
    -targets		upgrade
    -script		{DeleteFiles \
             [file join ext atlasscalarfieldinit.cc] \
             [file join ext atlasscalarfieldinit.h]  \
             [file join ext atlasvectorfieldinit.cc] \
             [file join ext atlasvectorfieldinit.h]  \
             [file join ext filevectorfieldinit.cc] \
             [file join ext filevectorfieldinit.h]  \
             [file join ext planerandomvectorfieldinit.cc] \
             [file join ext planerandomvectorfieldinit.h]  \
             [file join ext randomvectorfieldinit.cc] \
             [file join ext randomvectorfieldinit.h]  \
             [file join ext rectangularregion.cc] \
             [file join ext rectangularregion.h]  \
             [file join ext rectangularsection.cc] \
             [file join ext rectangularsection.h]  \
             [file join ext scriptscalarfieldinit.cc] \
             [file join ext scriptscalarfieldinit.h]  \
             [file join ext scriptvectorfieldinit.cc] \
             [file join ext scriptvectorfieldinit.h]  \
             [file join ext sectionatlas.cc] \
             [file join ext sectionatlas.h]  \
             [file join ext standarddriver.cc] \
             [file join ext standarddriver.h]  \
             [file join ext uniformscalarfieldinit.cc] \
             [file join ext uniformscalarfieldinit.h]  \
             [file join ext uniformvectorfieldinit.cc] \
             [file join ext uniformvectorfieldinit.h]  \
             [file join base region.cc] \
             [file join base region.h]  \
             [file join base scalarfieldinit.cc] \
             [file join base scalarfieldinit.h]  \
             [file join base section.cc] \
             [file join base section.h]  \
             [file join base vectorfieldinit.cc] \
             [file join base vectorfieldinit.h]  \
    }
}

MakeRule Define {
    -targets            distclean
    -dependencies       clean
    -script             {DeleteFiles [Platform Name] base/extinit.cc}
}

MakeRule Define {
    -targets            clean
    -dependencies       mostlyclean
}

MakeRule Define {
    -targets            mostlyclean
    -dependencies       objclean
    -script             [format {eval DeleteFiles [concat \
			        [Platform Specific appindex.tcl] \
			        [Platform Executables {%s}]]
                         Recursive mostlyclean} $executables]
}

MakeRule Define {
    -targets            objclean
    -dependencies       {}
    -script             [format {
       eval DeleteFiles [Platform Objects {%s %s %s %s demagtensor extinit demag-cuda-kernels uniformexchange-cuda-kernels flexomeenergy-cuda-kernels rkf-cuda-kernels}]
       eval DeleteFiles [Platform Intermediate {%s %s %s %s %s extinit}]
    } $objects $extobjs $lclobjs $pobjs \
      $objects $extobjs $lclobjs $pobjs $executables]
}

unset objects extobjs lclobjs lcllibs pobjs executables oxslibs
