# FILE: mif.tcl
#
# Class for holding micromagnetic problem spec
#
# The input file should look like
#
#       # MIF 2.2
#       Specify Energy:UniformExchange: {
#           A 21e-12
#       }
#       Specify Energy:UniformAnisotropy: {
#           Type Uniaxial
#           K1   0.5e3
#           Axis 1 0 0
#       }
#
# This is evaluated inside a slave interpreter, where "unsafe" commands
# are likely not available, depending upon the setting of the "MIFinterp
# safety" config option (cf. oommf/config/options.tcl).
#
package require Oc
Oc_Class Oxs_Mif {
    # regression_test_level defaults to 0, which means not a regression
    # test. Level 1 indicates a load test, level 2 or higher is a debug
    # test. See proc SetRegressionTestLevel for details on setting up a
    # regression test run.
    private common regression_test_level 0
    private common regression_test_basename {}

    private variable random_seed = {}

    private variable speckeys        ;# Ordered list of Specify keys
    private array variable spec      ;# Maps spec keys to Specify values

    private variable destkeys = {}   ;# Ordered list of Destination keys (tags)
    private array variable dest      ;# Maps dest keys to app launch info
    private variable destextra       ;# Destination cmd args (dict of dicts)

    private array variable assign    ;# Maps dest keys to OIDs
    private array variable assigned  ;# Maps OIDs to keys keys
    private array variable schedule
    private array variable oid_wait  ;# PIDs awaiting OID assignment

    # ------------------ DESTINATION ASSIGNMENT PROCESS ------------------
    # The following notes describe the destination assignment process. The
    # account server is involved in resolving oid and nickname identities,
    # which necessitates going through the event loop. Account server
    # replies are handled using the Oc_EventHandler class.
    #
    # 0) (Oxsii/Boxsi) After setup, the bottom of the oxsii.tcl and
    #    boxsi.tcl scripts create a Net_Account link and wait for a
    #    Ready message from the account server. Once Ready, a request is
    #    sent to the account server for a list of services. An
    #    Oxs_Destination object is created for each service. This occurs
    #    through the event loop, so the ordering is uncertain, but
    #    typically this finishes before the MIF file reading (step 1),
    #    which is processed via an 'after idle' command. In other words,
    #    Oxs_Destination objects are typically created for pre-existing
    #    services before the MIF file is read in step 1. In particular,
    #    problem basename and other options are not available for these
    #    Oxs_Destination objects at construction time but must be added
    #    in at a later point (see Step Z).
    #
    # 1) (Oxsii/Boxsi) Oxsii and Boxsi load a MIF file through the
    #    Oxs_Director::ProbInit C++ member function. In this call each MIF
    #    file Specify block constructs Oxs_Ext objects, SetOption blocks
    #    populate the Tcl Oxs_Mif 'options' variable, and Destination
    #    commands append onto the Oxs_Mif 'destkeys' list, 'dest' array,
    #    and 'destextra' dict. The Destination command has the form
    #
    #       Destination archive mmArchive[:Fred] [new] [args]
    #
    #    where "archive" is the key (called "tag" in most of the Oxs_Mif
    #    code), mmArchive is the application, optional ':Fred' is a
    #    nickname, and optional 'new' requests a new application be
    #    launched. The optional 'args' field is a list of label+value
    #    pairs, which may include a '-basename <basename_override>' pair
    #    that sets the basename variable in the Oc_Class Oxs_Destination
    #    instance.
    #
    #    WRT the aforementioned Oxs_Mif variables,
    #             destkeys : ordered list of all keys
    #           dest($key) : [list $app $nickname <0|1>]
    #      destextra($key) : $args
    #    where the <0|1> in the second item is 1 if "new" is specified,
    #    otherwise 0. The $args is a list of label+value pairs, with
    #    the first character of each label a hyphen, e.g., "-basename".
    #
    # 2) (Oxs_Mif SetupSchedule) Upon return from Oxs_Director::ProbInit,
    #    the oxsii/boxsi.tcl scripts call the Oxs_Mif SetupSchedule
    #    method. If there are any keys stored in destkeys, then the
    #    Oxs_Mif FindDestinations method is called to process that list.
    #
    # 3) (Oxs_Mif FindDestinations) Any keys in destkeys with the 'new'
    #    request are passed on to the Oxs_Mif LaunchNewDestination (step
    #    6) method. The rest are passed to the account server 'find'
    #    interface.
    #
    # 4) (Oxs_Mif FindReply) The replies from the account server are used
    #    to either map keys to oids (Oxs_Mif Assign method), or else a new
    #    application is launched. If the Destination command included a
    #    nickname, then the launching is handled through the Oxs_Mif
    #    NameClaim method; otherwise the LaunchNewDestination method is
    #    called.
    #
    # 5) (Oxs_Mif NameClaim) Send a 'claim' request on the nickname to the
    #    account server. The answer is handled by the Oxs_Mif ClaimReply
    #    method, which calls LaunchNewDestination (step 6) if the claim
    #    request was successful, otherwise assume a race on the claim was
    #    lost to another. In the latter case, the Oxs_Mif NotifyClaim
    #    method is used to catch a 'notify claim' message from the account
    #    server, which triggers a call to the Oxs_Mif FindDestinations
    #    (step 3) method with the key.
    #
    # 6) (Oxs_Mif LaunchNewDestination) Execs the application, and sends a
    #    getoid request to the account server with the exec pid. The
    #    account server reply goes to the Oxs_Mif GetOidReply method.
    #    Depending on timing, if the getoid request is positive, then call
    #    Oxs_Mif method Assign to tie the key and oid. If a nickname was
    #    requested, then an 'associate' request is sent to the account
    #    server. If the getoid request failed, then the Oxs_Mif
    #    NotifyNewOid method is set up to handle oid updates. NotifyNewOid
    #    does essentially the same processing as GetOidReply.
    #
    # Z) The Oxs_Mif Assign method, accessed in steps 4 and 6, checks to
    #    see if the number of assigned keys matches the length of the
    #    destkeys list. If so, then all tags have been assigned and a pass
    #    is made through all Oxs_Destination objects. Any missing basename
    #    fields in the Oxs_Destination objects are filled in---these will
    #    be Oxs_Destinations from Step 0 that existed prior to the loading
    #    of the MIF file. Then a <DestinationTagsAssigned> event is
    #    raised, which instigates the Oxs_Mif CreateSchedule method.
    # --------------------------------------------------------------------

    # ----------------- MIF OUTPUT OPTION PROCESSING ---------------------
    #
    # Beginning in MIF 2.2, MIF files support the SetOption command that
    # allow user control of various control settings, and in particular
    # control over output filenames and formats. The effects of the
    # SetOption command are file-position dependent, allowing different
    # option values to hold sway across different portions of the MIF
    # file.
    #
    # Each output involves a source Oxs_Output object, consisting of both
    # C++ and Tcl components, and a target destination represented in the
    # Oxs simulation by a Tcl Oxs_Destination object. Sources are
    # generated and "owned" by Oxs_Ext objects created by MIF Specify
    # commands. Oxs_Ext object constructors query the Oxs_Mif object for
    # its default and current Option settings, and store the result in the
    # Oxs_Ext's mif_option std::map<std::string,std::string>
    # variable. TAKE NOTE: The current Option settings take precedence,
    # but any *unset or empty* settings are backfilled by the Oxs_Mif
    # default settings. Oxs_Output objects obtain their option settings
    # from their Oxs_Ext owner.
    #
    # Each Oxs_Destination object is the Oxs representation of an OOMMF
    # server object accepting connections on TCP/IP ports registered with
    # the OOMMF Account Server application. The servers may exist prior to
    # the start of a simulation, launched as a consequence of Destination
    # commands inside the MIF file, or launched subsequently via
    # interactive or programmatic action outside the Oxs simulation
    # control. Oxs_Destination objects are created via a poll of the
    # Account Server prior to MIF problem loading (see Step (0) in the
    # DESTINATION ASSIGNMENT PROCESS description above), and subsequently
    # in response to Account Server "NewService" Tell messages by
    # oxsii/boxsi.
    #
    # An important point is that Oxs_Destination objects are created off
    # of the event loop with uncertain timings, and, moreover, are NOT
    # created directly by MIF Destination commands. Instead, Destination
    # command simply record the current MIF Options settings augmented
    # with any Destination command trailing options in the Oxs_Mif
    # destextra dictionary. TAKE NOTE: The Oxs_Mif default option
    # settings are *not* referenced, so unset or empty settings
    # remain unset or empty.
    #
    # Refer to the aforementioned DESTINATION ASSIGNMENT PROCESS
    # description above for details on destination launching. But,
    # regardless, Oxs_Destination objects set their options during
    # construction by querying Oxs_Mif Options. If this occurs after the
    # MIF destination assignment process is complete (as signaled by
    # Oxs_Mif FinalizeAssign), then those are the Oxs_Destination final
    # options. Otherwise, if the Oxs_Destination is matched up with a MIF
    # Destination command, then the Oxs_Destination options are changed to
    # in FinalizeAssign to match the MIF Options at the point of the
    # Destination command, as saved in the Oxs_Mif destextra dictionary.
    #
    # With that background, here is how scalar/vector field output
    # options are assigned for MIF 2.2+ files:
    #
    # 1) Apply options from the Oxs_Destination object.
    #
    # 2) Any unset or empty settings are filled in from the Oxs_Output
    #    object.
    #
    # In particular, the Oxs_Destination options may have missing or empty
    # settings that denote deference to Oxs_Output settings, which should
    # always be complete (i.e., no empty or missing settings),
    #
    # The effect of this process is a 4-fold priority hierarchy:
    #
    # A) MIF Destination command trailing options have highest priority.
    #
    # B) Non-empty MIF Options settings current at the point of the MIF
    #    Destination have second priority
    #
    # C) Non-empty MIF Options settings current at the point of the Oxs_Ext
    #    Specify block owning the output come third.
    #
    # D) MIF default option settings, as specified by the Oxs_Mif method
    #    GetAllDefaultOptions, have lowest priority
    #
    # For Oxs_Destination objects not associated with a MIF Destination
    # command, the option priority chain starts at step (B) using the
    # MIF Option setting at the bottom of the MIF file as the "current"
    # Option settings.
    #
    # For MIF 2.1- files, the MIF SetOptions command is not supported, and
    # output options are set from inside Oxs_*Driver Specify blocks.
    # Specify blocks in MIF 2.1 files are not order dependent, so to
    # simulate MIF 2.1 behavior in a manner compatible with MIF 2.2+
    # processing, for MIF 2.1 files the MIF Destination command saves only
    # Destination command trailing options into the Oxs_Mif destextra
    # dictionary. Then in FinalizeAssign the current (i.e., final) MIF Options
    # are combined with the MIF default options and the destextra settings,
    #
    #    MIF default options < current MIF options < destextra
    #
    # to produce a full set of options that are stored in the
    # Oxs_Destination object.
    #
    # The DataTable scalar outputs are a little different, because the
    # source comes from multiple Oxs_Ext objects. So, at least at this
    # time, the Oxs_Ext settings are ignored and formatting is taken
    # solely from the Oxs_Destination objects (i.e., A + B above).
    #
    # --------------------------------------------------------------------


    # mif_interp is a slave interpreter in which the MIF file is
    # eval'ed.  Normally this slave is deleted along with Oxs_Mif
    # object deletion, but there are some cases where errors occurring
    # inside the slave lead to destruction of the Oxs_Mif object,
    # but we don't want to delete the slave while it is inside
    # an eval.  The mif_interp_nodelete variable protects against
    # this.
    const public variable mif_interp
    private variable mif_interp_nodelete = 0

    private variable mif_filename = {}
    private variable parameters
    private array variable tmp_params

    private variable safety_level
    private variable mif_crc
    private variable mif_file_contents = {}
    private variable mif_major_version  ;# *Effective* file version, as stored
    private variable mif_minor_version  ;# in mif_file_contents.  May differ
    ## from version in file, if mifconvert was automatically called to
    ## up-convert.

    private array variable options

    private variable cleanup_handlers = {}

    Constructor { args } {
        eval $this Configure $args
        set speckeys {}
        set dictextra [dict create]
        foreach odi [Oxs_Destination Instances] {
           $odi ClearOutputOptions  ;# Reset options in any pre-existing
                                    ## Oxs_Destination instances.
        }

        # Setup slave interpreter
        if {[Oc_Option Get MIFinterp safety safety_level]} {
            return -code error \
                    "Option value \"MIFinterp safety\" not set\
                    (see file oommf/config/options.tcl)."
        }
        if {[string match unsafe $safety_level]} {
            set mif_interp [interp create]
        } else {
            set mif_interp [interp create -safe]
        }

        # Make sure tcl_precision is set appropriately in slave
        # (Probably only an issue in Tcl earlier than 8.0.)
        # Note: A bug in Tcl 8.0 causes
        #    interp eval $mif_interp info exists tcl_precision
        # to report 0, even though
        #    interp eval $mif_interp set tcl_precision
        # returns 17.  Moreover, in Tcl 8.0 and later, it is
        # illegal to reset tcl_precision from inside a safe
        # interpreter.
        if {[catch {interp eval $mif_interp set tcl_precision} _] || \
               (0<$_ && $_<17)} {
           interp eval $mif_interp set tcl_precision 17
        }

        # Add basic aliases
        interp alias $mif_interp Specify {} $this CreateExtObject
        interp alias $mif_interp ClearSpec {} $this UnsetSpec
        interp alias $mif_interp Report {} $this Status
        interp eval $mif_interp [list proc Ignore args {}]
        interp alias $mif_interp RandomSeed {} $this RandomSeed
        interp alias $mif_interp Random {} Oc_UnifRand
        interp alias $mif_interp ReadRNGState {} Oc_ReadRNGState
        interp alias $mif_interp NormalRV {} Oc_NormalRV
        interp alias $mif_interp OOMMFRootDir {} Oc_Main GetOOMMFRootDir
        interp alias $mif_interp Parameter {} $this SetParameter
        interp alias $mif_interp Destination {} $this Destination
        interp alias $mif_interp Schedule {} $this Schedule
        interp alias $mif_interp GetMifFilename {} $this GetFilename
        interp alias $mif_interp GetMifParameters {} $this GetParameters
        interp alias $mif_interp GetOptions {} $this GetAllOptions
        interp alias $mif_interp SetOptions {} $this SetOptions
        interp alias $mif_interp EvalScalarField {} Oxs_EvalScalarField
        interp alias $mif_interp EvalVectorField {} Oxs_EvalVectorField
        interp alias $mif_interp QueryState {} Oxs_QueryState
        interp alias $mif_interp GetStateData {} Oxs_Mif GetStateData
        interp alias $mif_interp SanitizeFilename {} \
           Oxs_Output SanitizeFilename
        interp alias $mif_interp DefaultFieldFilename {} \
           Oxs_Output DefaultFieldFilename
        interp alias $mif_interp GetAtlasRegions {} Oxs_GetAtlasRegions
        interp alias $mif_interp GetAtlasRegionByPosition {} \
           Oxs_GetAtlasRegionByPosition
        interp alias $mif_interp GetAtlasExtent {} Oxs_GetAtlasExtent
        interp alias $mif_interp ExitHandler {} $this RegisterCleanupHandler
        if {![string match safe $safety_level]} {
            # Add extras to "custom" and "unsafe" interpreters
            if {[Oc_Application CompareVersions [info tclversion] 8.0]<0} {
               # Hack for 7.6 auto loader bug
               catch {auto_load Oxs_ReadFile}
               catch {auto_load Oxs_RGlob}
               catch {auto_load Oxs_DateSort}
               catch {auto_load Oxs_RAvf2Odt}
            }
            interp alias $mif_interp ReadFile {} Oxs_ReadFile
            interp alias $mif_interp RGlob {} Oxs_RGlob
            interp alias $mif_interp DateSort {} Oxs_DateSort
            interp alias $mif_interp Avf2Odt {} Oxs_RAvf2Odt
        } else {
            # In safe interpreters, set up "extra" commands
            # to raise errors
            interp alias $mif_interp ReadFile {} $this Missing ReadFile
            interp alias $mif_interp RGlob {} $this Missing RGlob
            interp alias $mif_interp DateSort {} $this Missing DateSort
        }
        # Make sure child interp uses same atan2 function as parent. (In
        # particular, as concerns behavior of atan2(0.,0.).)
        interp alias $mif_interp ::tcl::mathfunc::atan2 {} ::tcl::mathfunc::atan2

        # Initialize "guaranteed to exist" options
        $this SetDefaultOptions *

        ## Let child know if regression test is running.
        if {$regression_test_level>0} {
           interp eval $mif_interp set regression_test $regression_test_level
           $this RandomSeed 72 ;# Default initialization
        } else {
           $this RandomSeed ;# Initialize random number generators from
                            ## system clock
        }
    }

    method KillOids {killtags} {
       if {([llength $killtags] == 1)
           && [string match all [lindex $killtags 0]]} {
          set killtags [array names assign]
       }
       set oidlist {}
       foreach tag $killtags {
          if {[catch {set assign($tag)} oid]} {
             Oc_Log Log "No such tag: $tag\nTags are:\
                        [array names assign]" warning
          } else {
             lappend oidlist $oid
          }
       }
       return $oidlist
    }

    callback method Status {m} {
       Oc_Log Log $m info $class
       if {![info exists ::quiet] || $::quiet<2} {
          puts stdout "\[[Oc_FileLogger TimeStamp]\] $m"
       }
    }

    method GetAllDefaultOptions {} {
       set allopts [dict create \
          scalar_output_format                "%.17g"         \
          scalar_field_output_format          "binary 8"      \
          scalar_field_output_meshtype        "rectangular"   \
          scalar_field_output_filename_script {}              \
          scalar_field_output_writeheaders    "1"             \
          vector_field_output_format          "binary 8"      \
          vector_field_output_meshtype        "rectangular"   \
          vector_field_output_filename_script {}              \
          vector_field_output_writeheaders    "1"
       ]

       if {[string match {} $mif_filename]} {
          set fn oxs
       } else {
          set fn [file rootname [file tail $mif_filename]]
       }
       dict set allopts basename [Oxs_Mif MakeFullPath $fn]
       return $allopts
    }

    method SetDefaultOptions { glob } {
       ## NOTE 1: This code implicitly assumes that none of the option
       ##    labels includes any glob meta-characters, so that if
       ##    glob is the explicit name of a label then it alone will
       ##    match.
       ## NOTE 2: The basename option is reset to a form based on
       ##    the MIF filename when a file is loaded.  This may
       ##    of course be overridden by a SetOptions command in
       ##    the MIF file itself.
       ## NOTE 3: The scalar/vector_field_output_writeheaders options
       ##    are currently nop placeholders. In the future, the
       ##    DataTable communication protocol may be extended to
       ##    support raw output, in which case output.tcl can be
       ##    modified to query this value and adjust its output stream
       ##    accordingly.
       foreach {key val} [dict filter [$this GetAllDefaultOptions] key $glob] {
          set options($key) $val
       }
    }

    method Destination {tag instance args} {
       # Used to "declare" a destination in a MIF file.  The $tag is a
       # name that is associated with that destination for use in
       # [Schedule] commands in the same MIF file.  $instance is the name
       # of the program instance to run.  It has the form $app(:$name)?
       # where $app is the name of a program, and $name is an identifier
       # for the particular instance.

       # Set up output options. For MIF files 2.2 and later the default
       # options are read from the "options" variable (cf. Oxs_Mif method
       # SetOptions) current at the point of the Destination command in
       # the MIF file. For MIF files 2.1 the default options are left
       # blank until Oxs_Mif method FinalizeAssign is run after the full
       # MIF file has been processed, which effectively sets the default
       # destination options to the final setting in the MIF file. (This
       # allows Specify blocks in the MIF 2.1 file to be position
       # independent, contrary to MIF 2.2+ behavior.)
       #
       # In both cases MIF Destination command trailing options (e.g.
       # -basename) override default settings. To be consistent with the
       # version-specific behavior described above, for MIF 2.2+ files
       # read in the current option settings, override them with the
       # Destination command options, and then in FinalizeAssign only
       # change unset options. For MIF 2.1 files set the command options
       # only, ignoring the current option settings, and then as before
       # FinalizeAssign changes only unset options, which in the MIF 2.1
       # case will be all options except those set in the Destination
       # command.

       if {$mif_major_version==2 && $mif_minor_version<2} {
          set argdict [dict create] ;# Defaults handled in FinalizeAssign
       } else {
          set argdict [dict create {*}[$this GetAllOptions]]
       }

       # $args is a list of 2*N + M arguments, where N is the number of
       # name-value pairs holding optional extra arguments, and M is 0 or
       # 1 depending on the presence of a "new" argument.
       set new {}
       for {set i 0} {$i<[llength $args]} {incr i} {
          set label [lindex $args $i]
          if {[string compare $label "new"] == 0} {
             set new $label
          } else {
             if {![string match "-*" $label] || $i+1 >= [llength $args]} {
                return -code error "Invalid Destination args: \"$args\""
             }
             # Note: Strip leading "-" from option label before storing
             # in option dictionary
             dict set argdict [string range $label 1 end] [lindex $args $i+1]
             incr i
          }
       }
       # Ensure basename is an absolute path
       if {[dict exists $argdict basename]} {
          dict set argdict basename \
             [Oxs_Mif MakeFullPath [dict get $argdict basename]]
       }
       dict set destextra $tag $argdict

       # Set up dest($tag) array entry
       if {[lsearch -exact $destkeys $tag] != -1} {
          return -code error "Duplicate definition of Destination \"$tag\""
       }
       set parts [split $instance :]
       if {[llength $parts] == 0} {
          return -code error "No application for Destination \"$tag\""
       }
       set app [lindex $parts 0]
       if {[catch {Oc_Application CommandLine $app}]} {
          # NOTE: this tests what programs we know how to launch,
          # which might not necessarily be the same as what programs
          # are registered with the account server, but assume the same
          # for now.
          return -code error "Unknown application \"$app\" for\
                           Destination \"$tag\""
       }
       set name [join [lrange $parts 1 end] :]
       if {[string match new $new] && [regexp {^[0-9]+$} $name]} {
          return -code error \
             "Destination nicknames must contain non-numeric character;\
                            Invalid nickname: $name"
       }
       lappend destkeys $tag
       set dest($tag) [list $app $name [string match new $new]]
    }

    method Schedule {o d e {filter_freq {}} {filter_script {}}} {
       # Establish an initial schedule to set output named $o to
       # destination with tag $d on the event $e with optional filter
       # frequency and script.  This amounts to setting up for the
       # creation of an Oxs_Schedule instance.

       # NOTE: The 'filter_script' option is undocumented as of 22-Sep-2025,
       #       although the example file yoyo.mif provides an example use.
       #       I'm (mjd) holding off on documentation because I think perhaps
       #       a more general-purpose filter might be more useful than the
       #       current implementation that filters only on the event count
       #       field.

       # Would like to check for unknown outputs, but we don't know them
       # yet.  They will appear during problem reset.
       if {[lsearch -exact $destkeys $d] == -1} {
          return -code error "Unknown Destination Tag \"$d\""
       }
       set e [string toupper \
                 [string index $e 0]][string tolower [string range $e 1 end]]
       if {[lsearch -exact {Step Stage Done} $e] == -1} {
          return -code error "Unknown Event \"$e\""
       }
       if {[string compare Done $e] == 0 && [string match {} $filter_freq]} {
          set filter_freq 1  ;# Done event doesn't require a frequency count
       }
       if {[catch {incr filter_freq 0}] || ($filter_freq < 0)} {
          return -code error "Frequency must be a non-negative integer,\
                    not \"$filter_freq\""
       }
       if {[string compare Done $e] == 0 && ($filter_freq > 1)} {
          return -code error "Frequency for Done event must have value 1,\
                              not \"$filter_freq\""
       }
       # Only one schedule per (output, dest, event) triple.
       if {[info exists schedule($o,$d,$e)]} {
          return -code error "Multiple schedules for sending\
                         \"$o\" to \"$d\" on \"$e\" events"
       }
       set schedule($o,$d,$e) \
          [list $o $d $e [list $filter_freq $filter_script]]
    }

    method CreateSchedule {} {
       Oxs_Schedule ProblemInit $mif_interp

       # Check that all outputs in schedule exist. For any that
       # don't, see if there is a unique glob match, and adjust
       # name if so.
       set known_outputs [Oxs_Output GetOutputNames]
       foreach key [array names schedule] {
          lassign $schedule($key) o tag e f
          if {[lsearch -exact $known_outputs $o]<0} {
             # No exact match. Try glob search
             set matches [lsearch -glob -all -nocase -inline $known_outputs $o]
             if {[llength $matches]==1} {
                # Unique match.
                set o [lindex $matches 0]
                set schedule($key) [list $o $tag $e $f]
             } else {
                if {[llength $matches]==0} { ;# No matches
                   Oc_Log Log "Error in \"Schedule $o $tag $e $f\":\
                                 no output matching \"$o\"" error
                } else { ;# Multiple matches
                   Oc_Log Log "Error in \"Schedule $o $tag $e $f\":\
                      [llength $matches] outputs match \"$o\": $matches" error
                }
                unset schedule($key)  ;# Remove offender
             }
          } ;# Otherwise, $key is OK as is
       }

       # Make schedule assignments
       set script ""
       foreach key [array names schedule] {
          # Get the arguments of the [Schedule] command.
          # Here o is the output object, tag is the destination tag,
          # e is the event and f is filter frequency+script
          lassign $schedule($key) o tag e f

          # Verify that $o names an output
          if {[catch {Oxs_Output Lookup $o} output]} {
             Oc_Log Log "Error in \"Schedule $o $tag $e $f\":\
                        no such output \"$o\"" error
             continue
          }

          # Transform the destination tag into an Oxs_Destination name
          # The destination tag directly determines an OID.
          set oid $assign($tag)

          # The OID identifies a running process.  The service protocol
          # sought by the output determines which service of that process
          # we want to use as a destination.

          # NB: At this point we know that the application we seek is
          # known to the account server; we do not know if the service
          # has been registered there, let alone whether an
          # Oxs_Destination instance exists here to represent it!
          #
          # Ack!  DataTable is special!
          if {[catch {
             if {[string match DataTable $output]} {
                set d [Oxs_Destination Find $oid DataTable]
             } else {
                set d [Oxs_Destination Find $oid [$output Protocol]]
             }
          }]} {
             # A destination could not be found; wait until another
             # destination is created and try again.
             Oc_EventHandler New _ Oxs_Destination NewDestination \
                [list $this CreateSchedule] -oneshot 1 -groups [list $this]
             return
          }

          # Set up the schedule
          append script "
            [list Oxs_Schedule Set $o $d Filter $e $f]
            [list Oxs_Schedule Set $o $d Active $e 1]\n"
       }
       eval $script
       Oxs_Schedule RemoveInvalid
       Oc_EventHandler Generate $this ScheduleReady
    }

    method SetupSchedule {acct} {
        # Once the destination tags are all assigned values, create the
        # schedule:
        if {[llength $destkeys]} {
            Oc_EventHandler New _ $this DestinationTagsAssigned \
                    [list $this CreateSchedule] -oneshot 1 -groups [list $this]
            $this FindDestinations $acct $destkeys
        } else {
           $this FinalizeAssign
           $this CreateSchedule
        }
    }

    method LaunchNewDestination {acct app tag {claim 0}} {
        # Launch the application in the background; get the process id
        set pid [Oc_Application Exec $app \
                    > [[Oc_Config RunPlatform] GetValue path_device_null] \
                    2> [[Oc_Config RunPlatform] GetValue path_device_null] &]

        # Retrieve the OID for that process id from the account server
        set qid [$acct Send getoid $pid]
        Oc_EventHandler New _ $acct Reply$qid \
           [list $this GetOidReply $acct $tag $pid $claim] -oneshot 1 \
           -groups [list $this $acct]
        return $pid
    }

    method NotifyNewOid {acct tag p claim} {
        set reply [$acct Get]
        if {![string match notify [lindex $reply 0]]} {
            return
        }
        if {![string match newoid [lindex $reply 1]]} {
            return
        }
        set pid [lindex $reply 2]
        if {[string compare $pid $p]} {
            return
        }
        Oc_EventHandler DeleteGroup NotifyNewOid-$pid
        unset oid_wait($pid)
        if {[array size oid_wait] == 0} {
           Oc_EventHandler DeleteGroup AccountServerReset-$this
        }

        # If we claimed a name, make that association
        set oid [lindex $reply 3]
        if {$claim} {
           lassign $dest($tag) app name new
           set qid [$acct Send associate $app:$name $oid]
           Oc_EventHandler New _ $acct Reply$qid \
              [list $this AssociateCheck $acct $name $oid] \
              -oneshot 1 -groups [list $this $acct]
        }

        $this Assign $tag $oid
        return -code return
    }

    method AccountServerReset { acct } {
       # If account server crashes, then this method resets
       # NotifyNewOid requests for launched PIDs still awaiting OID
       # assignment.
       #   If the account server goes down again time while this
       # method is still resetting from a previous account server
       # crash, then this routine may be recursively called.  It's not
       # clear if that is a problem or not...
       if {[array size oid_wait]==0} { return }
       array set oid_wait_copy [array get oid_wait]
       unset oid_wait ;# GetOidReply may be called while this
                      ## method is running.
       foreach pid [array names oid_wait_copy] {
          Oc_EventHandler DeleteGroup [list NotifyNewOid-$pid]
          lassign $oid_wait_copy($pid) tag claim
          set qid [$acct Send getoid $pid]
          Oc_EventHandler New _ $acct Reply$qid \
              [list $this GetOidReply $acct $tag $pid $claim] -oneshot 1 \
              -groups [list $this $acct]
       }
    }

    method GetOidReply {acct tag pid claim} {
        set reply [$acct Get]
        if {[lindex $reply 0]} {
            # The process ID was not known by the account server, but
            # a watch has been set to notify us when it shows up.  Set
            # up to receive that notification
            Oc_EventHandler New _ $acct Readable \
                    [list $this NotifyNewOid $acct $tag $pid $claim] \
                    -groups [list $this NotifyNewOid-$pid]
            if {[array size oid_wait]==0} {
               # Register handler for account server crash.
               Oc_EventHandler New _ $acct NewAccountServer \
                   [list $this AccountServerReset $acct] \
                   -groups [list $this AccountServerReset-$this $acct] \
                   -oneshot 1
            }
            set oid_wait($pid) [list $tag $claim]
        } else {
            # We got the OID
            set oid [lindex $reply 1]

            # If we claimed a name, make that association
            if {$claim} {
                lassign $dest($tag) app name new
                set qid [$acct Send associate $app:$name $oid]
                Oc_EventHandler New _ $acct Reply$qid \
                        [list $this AssociateCheck $acct $name $oid] \
                        -oneshot 1 -groups [list $this $acct]
            }

            # Assign the OID to the destination tag
            $this Assign $tag $oid
        }
    }

    method AssociateCheck {acct name oid} {
        # All this does is report an error message in case of trouble
        set reply [$acct Get]
        if {[lindex $reply 0]} {
            set msg "associate $name $oid failed: [lindex $reply 1]"
            error $msg $msg
        }
    }

    proc MakeFullPath { fname } {} {
       if {[string match relative [file pathtype $fname]]} {
          # The relative check may not be strictly necessary, but may
          # be helpful in case basename is volume relative...in which
          # case we punt and don't change it.
          global output_directory workdir  ;# Set in oxsii.tcl/boxsi.tcl
          if {[string match {} $output_directory]} {
             set fname [file join $workdir $fname]
          } else {
             set fname [file join $output_directory $fname]
          }
       }
       return $fname
    }

    method FinalizeAssign {} {
       # Fill any uninitialized basename fields in Oxs_Destination
       # objects. (These will include destinations existing before
       # loading of the MIF file.)

       # Make certain the basename stored in options is an absolute path.
       # The SetOptions method should already ensure this, so this is just
       # a fallback against misguided code tinkering.
       if {[$this HaveOption basename]} {
          set tmpname [$this GetOption basename]
          if {[string length $tmpname]>0} {
             $this SetOptions basename [Oxs_Mif MakeFullPath $tmpname]
          }
       }

       # Construct a "base_options" set from the current (i.e., final)
       # options array. For MIF 2.2+ files this may include unset or
       # empty settings. For MIF 2.1- files this is augmented with the
       # default options so that all settings are set.
       set base_options [$this GetAllOptions]
       if {$mif_major_version==2 && $mif_minor_version<2} {
          set dftopts [$this GetAllDefaultOptions]
          dict for {key value} $dftopts {
             set chkval {}
             if {[dict exists $base_options $key]} {
                set chkval [dict get $base_options $key]
             }
             if {[string length $chkval] == 0} {
                dict set base_options $key $value
             }
          }
          $this SetOptions $base_options
       }

       # For MIF 2.2+ files, if an Oxs_Destination instance appears in the
       # destextra dictionary, then set its options from its destextra
       # value. Oxs_Destination instances not in the destextra dictionary
       # have their options set using base_options.
       #
       # For MIF 2.1- files, each Oxs_Destination instance has its options
       # set from the base_options, with overrides from the destextra
       # dictionary for Oxs_Destinations appearing in destextra.
       #
       # Note: Some destinations, for example mmArchive, have multiple
       #  Oxs_Destination objects, one for each server (DataTable,
       #  ScalarField, VectorField). The di_opts should be the same for
       #  each.
       #
       # Oxs_Destination objects are created off the event loop whenever
       # the boxsi.tcl/oxsii.tcl received a NewService event. This will
       # lag behind destination assignments in this class, so that at
       # this point in the code flow the destination tag list may
       # reference Oxs_Destination objects that don't yet exist. (Note
       # too that a separate Oxs_Destination object is created for each
       # service offered by an oid, e.g. DataTable, ScalarField,
       # VectorField, so the mapping from destination tags to
       # Oxs_Destination objects is one to many.)
       #
       # The strategy below is to update the destextra dictionary into
       # its final form, and then make a pass updating the option
       # settings for each existing Oxs_Destination instance. Assigned
       # but not constructed Oxs_Destination objects will pick up the
       # proper option settings when they call $this_mif GetOptionsByOid
       # from their Constructor.

       foreach { oid tag } [array get assigned] {
          set di_opts [dict get $destextra $tag]
          if {$mif_major_version==2 && $mif_minor_version<2} {
             # Adjust for MIF 2.1- files; no adjustment for MIM 2.2+
             set di_opts [dict merge $base_options $di_opts]
          }
          # Ensure basename is an absolute path
          if {[dict exists $di_opts basename]} {
             set tmpname [dict get $di_opts basename]
             if {[string length $tmpname]>0} {
                dict set di_opts basename [Oxs_Mif MakeFullPath $tmpname]
             }
          }
          dict set destextra $tag $di_opts
       }

       foreach di [Oxs_Destination Instances] {
          set name [$di Cget -name]
          if {![regexp {<([0-9]+):[0-9]+>} $name _ oid]} {
             return -code error "Invalid Oxs_Destination name: $name"
          }
          if {[info exists assigned($oid)]} {
             set tag $assigned($oid)
             set di_opts [dict get $destextra $tag]
          } else {
             set di_opts $base_options
          }
          $di SetOutputOptions $di_opts
       }

       # Signal tag assignment completion
       Oc_EventHandler Generate $this DestinationTagsAssigned
    }

    method Assign {tag oid} {
        if {[info exists assigned($oid)]} {
            return -code error "Attempt to assign OID \"$oid\" to two tags"
        }
        set assign($tag) $oid
        set assigned($oid) $tag
        if {[array size assign] == [llength $destkeys]} {
           # We have as many OID assignments as tags; all must be assigned
           $this FinalizeAssign
        }
    }

    method FindDestinations {acct taglist} {
        # Make sure we know what process corresponds to each
        # Destination tag...
        # The "dest" array maps tag -> (app, name) as recorded
        # from Destination commands

        # Construct the "find" command
        set cmd [list $acct Send find]
        set seeking [list]
        foreach tag $taglist {
           lassign $dest($tag) app nickname new
           if {$new} {
              set claim [expr {[string length $nickname] ? 1 : 0}]
              $this LaunchNewDestination $acct $app $tag $claim
           } else {
              lappend seeking $tag
              if {[string length $nickname]} {
                 lappend cmd $app:$nickname
              } else {
                 lappend cmd $app:*
              }
           }
        }

        if {[llength $seeking]>0} {
           # Issue the "find" command to the account server.
           set qid [eval $cmd]
           Oc_EventHandler New _ $acct Reply$qid \
              [list $this FindReply $acct $seeking] \
              -groups [list $this $acct] -oneshot 1
        }
    }

    method FindReply {acct seeking} {
        set reply [$acct Get]
        if {[lindex $reply 0]} {
            set msg "Error in find reply: [join [lrange $reply 1 end]]"
            error $msg $msg
        }

        set answers [lindex $reply 1]
        foreach tag $seeking {
            set candidates [lindex $answers 0]
            set answers [lrange $answers 1 end]
            lassign $dest($tag) app n new
            foreach oid $candidates {
               if {![catch {$this Assign $tag $oid}]} {
                  break
               }
            }
            if {![info exists assign($tag)]} {
                # None of them worked.  Launch a new one instead.
                # If the name was specific, we should claim the name.
                # If not, then there's just no app of the right kind
                # running and we should launch one.
                if {[string length $n]} {
                    $this NameClaim $acct $app $tag $n
                } else {
                    $this LaunchNewDestination $acct $app $tag
                }
            }
        }
    }

    method NameClaim {acct app tag name} {
        set qid [$acct Send claim $app:$name]
        Oc_EventHandler New _ $acct Reply$qid \
            [list $this ClaimReply $acct $app $tag $name] \
            -groups [list $this $acct] -oneshot 1
    }

    method ClaimReply {acct app tag name} {
        set reply [$acct Get]
       if {[lindex $reply 0]==0} {
          # We claimed the name; Launch the program;
          $this LaunchNewDestination $acct $app $tag 1
       } elseif {[lindex $reply 0]==1} {
          # We lost the race;  someone else got the name.
          # Set up to receive the notice when the name is associated
          Oc_EventHandler New _ $acct Readable \
             [list $this NotifyClaim $acct $tag $name] \
             -groups [list NotifyClaim-$name]
       } else {
          # Some other error condition
          set msg "Error in claim reply: [join [lrange $reply 1 end]]"
          error $msg $msg
       }
    }

    method NotifyClaim {acct tag n} {
        set reply [$acct Get]
        if {![string match notify [lindex $reply 0]]} {
            return
        }
        if {![string match claim [lindex $reply 1]]} {
            return
        }
        set name [lindex $reply 2]
        if {[string compare $name $n]} {
            return
        }
        Oc_EventHandler DeleteGroup NotifyClaim-$name
        $this FindDestinations $acct [list $tag]
        return -code return
    }

    method Missing { name args } {
        # Used for aliases missing from safe interpreters
        return -code error \
                "Command \"$name\" is not available in safe interpreter.\
                Safe level determined by option value \"MIFinterp safety\"\
                in file oommf/config/options.tcl."
    }

    method RandomSeed { args } {
       # Stores random seed.  Uses InitRandom to feed seed to both Tcl
       # interpreters and C-level random number generators. If called
       # with no args or with an empty string then a seed is generated
       # from the system clock.
       if {[llength $args] > 1} {
          return -code error \
             "wrong # args: should be \"$this RandomSeed ?arg?\""
       }
       if {[llength $args]==0 || [string match {} [lindex $args 0]]} {
          if {$regression_test_level!=1} {
             Oc_Srand   ;# Use clock-based seed
             set random_seed [expr {round([Oc_UnifRand]*((1<<31)-1))}]
             ## random_seed is an integer determined by clock-based seed
          }
          ## If regression_test_level == 1 ("load" test drawn from
          ## oxs/examples/) then clock-based seeding is disabled, and
          ## the default seed set in the Oxs_Mif constructor is
          ## retained.
       } else {
          set random_seed [lindex $args 0]
       }
       # Issue: We want to have an as-specified seed value for use
       # during the processing of the MIF file, and creation of
       # the Oxs_Ext objects, and yet have a reproducible seed
       # for use at the ProbReset (i.e., Oxs_Ext::Init) point.
       # So, we call InitRandom here with random_seed as specified,
       # and then increment random_seed for future use.
       $this InitRandom
       incr random_seed
    }

    method InitRandom {} {
       # Initializes random number generators in both Tcl interpreters
       # and at C-level.
       if {![string is integer -strict $random_seed]} {
          return -code error \
             "Oc_Class Oxs_Mif method InitRandom:\
              Invalid random_seed; \"$random_seed\" is not a 32-bit integer"
       }
       Oc_Srand $random_seed ;# Set C-level random number generator
       Oc_SeedRV $random_seed

       # There is a bug in srand Obj handling prior to Tcl 8.4.  If the
       # value of random_seed is a literal value, and if that *literal
       # value* (as opposed to random_seed itself) has been assigned a
       # double representation, then srand may pull out the double
       # representation instead of the integer one.  This yields the
       # error message
       #
       #     can't use floating-point value as argument to srand
       #
       # This error can be generated, for example, by having a Tcl
       # script in the input MIF file return the list "[list 0 1 2]"
       # for interpretation as a list of doubles by
       # Oxs_ScriptVectorField.  If any of the literals 0, 1, or 2 are
       # used as literal imports to RandomSeed in the MIF file, then
       # this bug may be exercised.
       #
       # Work around by appending an empty string to cause
       # re-interpretation.  We've only seen this problem in the child
       # interpreter, but there doesn't seem any reason to not protect
       # the srand call in the master too.
       expr {srand([concat $random_seed {}])} ;# RNG in master interp
       interp eval $mif_interp "expr {srand(\[concat $random_seed {}])}"
       ## RNG in slave
    }

    method GetSpecKeys {} {
        return $speckeys
    }

    method GetSpecValue { name } {
       # "name" here is a key into the spec array.  If this method is
       # ever exposed to the user, we may want to check for a ":" and
       # append one if necessary (e.g., see SetSpecValue method below).
       # At present (2008-04) this method is only accessed by one branch
       # in the ReadMif method below, and in the Oxs_Director::ProbInit
       # function in director.cc
       return $spec($name)
    }

    method NormalizeSpecKey { key } {
       if {[string first ":" $key]<0} {
          # Append default instance name (empty string)
          append key ":"
       }
       return $key
    }

    method SetSpecValue { key args } {
        set ac [llength $args]
        if {$ac != 1} {
            return -code error \
                    "Bad argument count ($ac) in Specify block (KEY $key)"
        }
        set key [$this NormalizeSpecKey $key]
        if {[info exists spec($key)]} {
            return -code error "Key $key already in use"
        }
        lappend speckeys $key
        set spec($key) [lindex $args 0]
    }

    method UnsetSpec { key } {
        # If $key is {}, then clears out all specs.  This does not
        # raise an error even if there are no specs.
        #   If $key is not {}, then removes only that spec, from
        # both the spec array and the speckeys list.  This operation
        # will raise an error if the spec $key is not set.
        #   NB: This method is *not* the inverse of CreateExtObject,
        # because it does not affect the registration or existence
        # of any Oxs_Ext objects in the director.
        if {[string match {} $key]} {
           if {[info exists spec]} {unset spec}
            set speckeys {}
        } else {
            set key [$this NormalizeSpecKey $key]
            unset spec($key)
            set keyindex [lsearch -exact $speckeys $key]
            if {$keyindex>=0} {
                set speckeys [lreplace $speckeys $keyindex $keyindex]
            }
        }
    }
    # It might also be useful to have a 'ReplaceSpec' method
    # that does an Unset + Set without changing key order.

    method Clear {} {
        $this UnsetSpec {}
    }

    method CreateExtObject { spec_key spec_init_str } {
      # Stores the key and init string in this' speckeys list and spec
      # array, and, for MIF version 2.2 files, creates a new Oxs_Ext
      # object.  The new Oxs_Ext object is stored and registered with
      # the director.  For MIF version 2.1 files, Oxs_Ext object
      # creation is delayed until after all Specify blocks are parsed.
      # see NOTE below.
      #   NB: The Clear and UnsetSpec methods can be used to
      # remove a spec from this mif object, but the Oxs_Ext
      # object still exists and is registered with the director.
      # At present (Sept 2008) there is no support for removing
      # individual Oxs_Ext from the director.

      set spec_key [$this NormalizeSpecKey $spec_key]

      set version_2_1 0
      if {$mif_major_version==2 && $mif_minor_version==1} {
         set version_2_1 1
      }

      # NOTE: In MIF version 2.2, the MIF Specify command stores the
      # Specify keys and init strings, and calls the
      # Oxs_ExtCreateAndRegister command to create and register the
      # Oxs_Ext object with the director.  This means that the Oxs_Ext
      # object is itself available beyond that point in the MIF file
      # (through, for example, Oxs_EvalScalarField and
      # Oxs_EvalVectorField commands).  In contrast, in MIF version 2.1,
      # the Specify command only stores the Specify keys and init
      # strings, but does not call Oxs_ExtCreateAndRegister.  This means
      # that the contents of the init strings are not processed until
      # after the whole MIF file has been sourced.  This allows more
      # flexibility in the ordering of top-level objects (such as
      # support procs) in the MIF file, but on the other hand means that
      # Oxs_ExtScalar/VectorFields cannot be accessed outside of Specify
      # blocks.
      #    Also, because of the way v2.2 files are processed, the MIF
      # SetOptions command can be called multiple times inside a MIF 2.2
      # file, and each Specify block will read whatever options were
      # last set before it.

      if {$version_2_1} {
         # MIF version 2.1
         if {[regexp {^Oxs_[^:]*Driver} $spec_key]} {
            # Tweak for 2.1 format: move various options out of driver
            # Spec block and into SetOptions array.
            set driverkey $spec_key
            set initstr $spec_init_str
            foreach label [list basename \
                              vector_field_output_format \
                              vector_field_output_meshtype \
                              vector_field_output_writeheaders \
                              scalar_field_output_format \
                              scalar_field_output_meshtype \
                              scalar_field_output_writeheaders \
                              scalar_output_format \
                              scalar_output_writeheaders] {
               # Find matches to $label in initstr.  Any match
               # which has an odd index is a value rather than
               # a label (not likely, but just in case).  Copy
               # all others into option array, and remove from
               # initstr.
               set striplist {}
               set optlist {}

               set matchlist [lsearch -exact -all $initstr $label]
               foreach i $matchlist {
                  if {$i%2 == 0} {
                     set striplist [linsert $striplist 0 $i]
                     ## Build index list in reverse order
                     lappend optlist [lindex $initstr $i]
                     lappend optlist [lindex $initstr [expr {$i+1}]]
                  }
               }
               if {[llength $optlist]>0} {
                  $this SetOptions $optlist
                  foreach i $striplist {
                     set initstr [lreplace $initstr $i [expr {$i+1}]]
                  }
               }
            }
            set spec_init_str $initstr
         }
         $this SetSpecValue $spec_key $spec_init_str
         # For this MIF format, calls to Oxs_ExtCreateAndRegister
         # occur at the end of the ReadMif method.
      } else {
         # Version 2.2 or later
         $this SetSpecValue $spec_key $spec_init_str
         Oxs_ExtCreateAndRegister $spec_key $spec_init_str
      }
   }

    method SetParameter { param_name args } {
        if {[$mif_interp eval [list info exists $param_name]]} {
            return -code error "Parameter \"$param_name\" already set"
        }
        if {[info exists tmp_params($param_name)]} {
            # Set parameter using tmp_params common value.
            set val $tmp_params($param_name)
            $mif_interp eval [list set $param_name $val]
            unset tmp_params($param_name)
        } else {
            # Parameter not mentioned in tmp_params; use default.
            if {[llength $args]<1} {
                return -code error "Parameter \"$param_name\" not set\
                        on command line, and no default value specified."
            } elseif {[llength $args]==1} {
                $mif_interp eval [list set $param_name [lindex $args 0]]
            } else {
                return -code error "wrong # args: should be\
                        \"Parameter [list $param_name] ?default_value?\""
            }
        }
    }

    method GetFilename { args } {
       # Returns filename used during most recent ReadMif
       # operation.
       if {[llength $args]>0} {
          return -code error "wrong # args: should be\
                        \"GetMifFilename\""
       }
       return $mif_filename
    }

    method GetParameters { args } {
       # Returns parameter string used during most recent ReadMif
       # operation.
       if {[llength $args]>0} {
          return -code error "wrong # args: should be\
                        \"GetMifParameters\""
       }
       return $parameters
    }

    method CheckParameters { checkparam_list } {
        # Returns 1 if checkparam_list agrees with the parameters
        # as stored in the instance variable parameters, or 0
        # if there are any differences.
        if {[llength $checkparam_list] != [llength $parameters]} {
            return 0
        }
        array set check_params $checkparam_list
        array set tmp_params $parameters
        set tmp_names [array names tmp_params]
        foreach name $tmp_names {
            if {![info exists check_params($name)]} {
                # Name in $parameters missing from $check_params
                return 0
            }
            if {[string compare $check_params($name) $tmp_params($name)] \
                    != 0 } {
                # Values disagree
                return 0
            }
        }
        # If we get here, then all name-value pairs in $parameters
        # appear in $checkparam_list, with the same values.  Since
        # we already checked that both lists have the same number of
        # elements, we know the converse holds too.
        return 1
    }

    method GetCrc {} {
        # Returns CRC of file read during most recent ReadMif
        # operation.  The CRC is computed on the buffer filled
        # via the Tcl "read" command, i.e., after newline
        # translations (if any).
        return $mif_crc
    }

    method GetFileContents {} {
       return $mif_file_contents
    }

    proc GetStateData { args } {
       # Interface to Oxs_QueryState with wildcard support
       # Usage:
       #    GetStateData [-glob -exact -regexp] [-nocase] [-not] \
       #        [-pairs] -- state_id [pattern ...]
       # If no patterns are specified then the list of keys is
       # returned.

       # Scan args for option flags
       set match_type -glob
       set nocase {}
       set not {}
       set return_pairs 0
       for {set i 0} {$i<[llength $args]} {} {
          set elt [lindex $args $i]
          switch -exact $elt {
             -- {
                set args [lreplace $args $i $i]
                break ;# End option processing
             }
             -exact -
             -glob -
             -regexp {
                set match_type $elt
                set args [lreplace $args $i $i]
             }
             -nocase {
                set nocase "-nocase"
                set args [lreplace $args $i $i]
             }
             -not {
                set not "-not"
                set args [lreplace $args $i $i]
             }
             -pairs {
                set return_pairs 1
                set args [lreplace $args $i $i]
             }
             default {
                incr i
             }
          }
       }

       if {[llength $args]<1} {
          error "wrong # args: should be \"GetStateData\
           ?-glob -exact -regexp -nocase -not -pairs --?\
           state_id ?pattern ...?\""
       }
       set patterns [lassign $args state_id]

       if {[llength $patterns]==0} {
          # Keys request
          return [Oxs_QueryState $state_id keys]
       }

       # Get state keys
       set keys [Oxs_QueryState $state_id keys]
       set match_keys {}
       set nomatch {}
       foreach elt $patterns {
          set matched [lsearch -all -inline {*}$nocase\
                       {*}$not $match_type $keys $elt]
          if {[llength $matched]==0} {
             lappend nomatch $elt
          } else {
             lappend match_keys {*}$matched
          }
       }
       if {[llength $nomatch]>0} {
          error "No match for key request(s): $nomatch"
       }
       set pairs [Oxs_QueryState $state_id values {*}$match_keys]
       if {$return_pairs} {
          return $pairs
       }
       set vals {}
       foreach {k v} $pairs {
          lappend vals $v
       }
       return $vals
    }

    method NotHere { cmdname args } {
       return -code error "MIF command \"$cmdname\" not available in\
                  MIF ${mif_major_version}.${mif_minor_version} format\
                  (try MIF 2.2)"
    }

    method ReadMif { filename params } {
       # Fill spec from filename, using mif_interp to source the file.

       set filename [Oc_DirectPathname $filename]  ;# Insure full path is used
       set mif_filename $filename
       set parameters $params

       # Re-initialize default basename, using mif_filename
       if {$regression_test_level<1} {
          set options(basename) [file rootname [file tail $mif_filename]]
       } else {
          # Regression test branch. For regression test level >= 2 output
          # destinations (mmArchive) are set up in the MIF file, so it is
          # important to have the proper test basename in place before any
          # Oxs_Destination commands are processed.
          set options(basename) $regression_test_basename
       }

       # Empty out any previous specifications (should we do this?)
       $this Clear

       # Reset tmp_params array
       if {[info exists tmp_params]} {unset tmp_params}
       array set tmp_params $parameters

       # Read file into a string.  Hopefully this isn't too big.
       set chan [open $filename]
       if {[package vsatisfies [package provide Tcl] 9.0-]} {
          fconfigure $chan -profile tcl8
       } else {
          fconfigure $chan -encoding utf-8
       }
       set filestr [read $chan]
       close $chan

       # Check that file is in MIF format
       set ws "\[ \t\]"   ;# Horizontal white space (no newlines)
       set mifpat \
          "^#$ws*MIF$ws*(|/$ws*(Tcl|Python))$ws*(\[0-9\]+)\\.(\[0-9\]+)$ws*"
       set miftclpat \
          "^#$ws*MIF$ws*(|/$ws*(Tcl))$ws*(\[0-9\]+)\\.(\[0-9\]+)$ws*"
       set major 0
       set minor 0
       if {[regexp -nocase -- $mifpat $filestr dum0 dum1 \
               langtype major minor]} {
          switch -nocase -exact $langtype {
             {} -
             Tcl { set miflang tcl }
             Python { set miflang python }
             default {
                return -code error "Unrecognized MIF language format\
                                    (\"$langtype\") in file \"$filename\""
             }
          }
       } else {
          return -code error \
             "Input file \"$filename\" not in any MIF format"
       }
       if {[string equal python $miflang]} {
          if {[info exists ::env(OOMMF_NO_PYTHON)] && $::env(OOMMF_NO_PYTHON)} {
             return -code error "Input file \"$filename\" is in PyMIF format,\
                                 but OOMMF Python support is disabled."
          }
          # PyMif format.  Try to convert with mifpy2tcl.
          if {[catch {
             Oc_Application CommandLine mifpy2tcl
          } cmdLine]} {
             return -code error "Can't find mifpy2tcl program to\
                    convert input file $filename to MIF/Tcl format. ($cmdLine)"
          }
          set cmdLine [linsert $cmdLine 0 |]
          if {[array size tmp_params]>0} {
             lappend cmdLine --parameters {*}[array get tmp_params]
          }
          lappend cmdLine "<<" $filestr
          set chan [open $cmdLine r]
          set filestr [read $chan]
          if {[catch {close $chan} errmsg]} {
             return -code error "Error reading processing file $filename\
                               ---\n$errmsg"
          }
          array unset tmp_params  ;# mifpy2tcl should eat all command line
          ## parameters and throw an error if any are unrecognized.

          # Safety check
          if {![regexp -nocase -- $miftclpat $filestr dum0 dum1 \
                   langtype major minor] || $major!=2 || $minor<1} {
             return -code error "Input file \"$filename\"\
                   not in or convertible to MIF/Tcl 2.1 format"
          }

       } elseif {$major!=2 || $minor<1} {
          # MIF 1.x or 2.0 format.  Try to convert with mifconvert.
          if {[catch {
             Oc_Application CommandLine mifconvert \
                --format 2.1 --quiet - -
          } cmdLine]} {
             return -code error "Can't find mifconvert program to\
                    convert input file $filename to MIF 2.1 format."
          }
          set cmdLine [linsert $cmdLine 0 |]
          if {[string match unsafe $safety_level]} {
             lappend cmdLine "--unsafe"
          }
          lappend cmdLine "<<" $filestr
          set chan [open $cmdLine r]
          set filestr [read $chan]
          if {[catch {close $chan} errmsg]} {
             return -code error "Error reading input file $filename\
                               ---\n$errmsg"
          }

          # Safety check
          if {![regexp -nocase -- $miftclpat $filestr dum0 dum1 \
                   langtype major minor] || $major!=2 || $minor<1} {
             return -code error "Input file \"$filename\"\
                   not in or convertible to MIF 2.1 format"
          }
       }

       # Store effective file contents
       set mif_file_contents $filestr
       set mif_major_version $major
       set mif_minor_version $minor
       set version_2_1 0
       if {$mif_major_version==2 && $mif_minor_version==1} {
          set version_2_1 1
          # Remove MIF commands not in version 2.1
          interp alias $mif_interp SetOptions {} $this NotHere SetOptions
          interp alias $mif_interp GetOptions {} $this NotHere GetOptions
          interp alias $mif_interp EvalScalarField {} \
             $this NotHere EvalScalarField
          interp alias $mif_interp EvalVectorField {} \
             $this NotHere EvalVectorField
          interp alias $mif_interp GetAtlasRegions {} \
             $this NotHere GetAtlasRegions
          interp alias $mif_interp GetAtlasRegionByPosition {} \
             $this NotHere GetAtlasRegionByPosition
          interp alias $mif_interp GetAtlasExtent {} \
             $this NotHere GetAtlasRegionByPosition
          interp alias $mif_interp GetMifFilename {} \
             $this NotHere GetMifFilename
          interp alias $mif_interp GetMifParameters {} \
             $this NotHere GetMifParameters
       }

       # Compute the CRC
       set mif_crc [Nb_ComputeCRCBuffer filestr]

       # Error source details
       set error_prefix "MIF processing error ---"
       append error_prefix "\nMIF File: \"$mif_filename\""
       append error_prefix "\nMIF CRC: [lindex $mif_crc 0], [lindex $mif_crc 1] bytes"
       append error_prefix "\nMIF Parameters: [list [array get tmp_params]]"

       # Source filestr
       set mif_interp_nodelete 1
       set mif_interp_local_copy $mif_interp
       $mif_interp_local_copy eval {proc {} script {
          global errorInfo errorCode
          rename {} {}
          set code [catch {uplevel 1 $script} msg]
          if {$code == 2} {
             return -code error {"return" from outside of proc}
          }
          if {$code == 1} {
             set key "    \(\"uplevel\" body line "
             set last [string last $key $errorInfo]
             set fixed [string range $errorInfo 0 $last]
             incr last [string length $key]
             set scanme [string range $errorInfo $last end]
             scan $scanme %d line
             append fixed [subst {   (file "%FILE%" line $line)}]
             return -code $code -errorinfo $fixed \
                -errorcode $errorCode $msg
          } else {
             return -code $code $msg
          }
       }}

       # Source MIF file script
       set errcode [catch [list $mif_interp_local_copy \
                              eval [list {} $filestr]] errmsg]

       if {[info exists mif_interp_nodelete]} {
          set mif_interp_nodelete 0
       } else {
          # Presumably "this" has been deleted.
          catch {interp delete $mif_interp_local_copy}
       }

       if {$errcode} {
          # Error occurred sourcing $filename
          global errorInfo errorCode
          lassign [list $errorInfo $errorCode] ei ec
          catch {$this Clear}  ;# Clear out partial problem spec
          set ei [string map [list %FILE% $filename] $ei]
          set errmsg "$error_prefix $errmsg"
          return -code error -errorinfo $ei -errorcode $ec $errmsg
       }

       if {[llength [array names tmp_params]]>0} {
          $this Clear
          return -code error "Unused parameters: [array names tmp_params]"
       }

       if {$version_2_1} {
          # MIF version 2.1.  In this version, the MIF Specify command
          # only stores the Spec keys.  Oxs_ExtCreateAndRegister must be
          # run separately on each key after the entire MIF file has been
          # sourced.  Cf. notes in the CreateExtObject class.
          foreach key [$this GetSpecKeys] {
             set init_str [$this GetSpecValue $key]
             Oxs_ExtCreateAndRegister $key $init_str
          }
       }

       if {$regression_test_level>0} {
          $this RegressionTestSetup
       }
    }

    method SetOptions { args } {
       # For convenience, SetOptions can either be called with
       # an even number of separate arguments, or they can all
       # be wrapped up into a single list (with an even number
       # of arguments).
       set ac [llength $args]
       if {$ac == 1} {
          # One list
          set initstr [lindex $args 0]
       } else {
          # Separate args
          set initstr $args
       }
       if {[llength $initstr]%2!=0} {
          return -code error "Error in Oxs_Mif SetOptions method:\
               arglist should have an even number of elements\
               ([llength $initstr] elements received)."
       }
       set unrecognized {}
       foreach {label value} $initstr {
          switch -exact $label {
             basename {
                if {$regression_test_level<1} {
                   # Ignore basename request when regression testing.
                   if {[string match {} $value]} {
                      $this SetDefaultOptions $label
                   } else {
                      set options(basename) [Oxs_Mif MakeFullPath $value]
                   }
                }
             }

             scalar_output_format -

             scalar_field_output_format -
             scalar_field_output_meshtype -
             scalar_field_output_filename_script -
             scalar_field_output_writeheaders -

             vector_field_output_format -
             vector_field_output_meshtype -
             vector_field_output_filename_script -
             vector_field_output_writeheaders {
                set options($label) $value
             }
             comment {}
             default {
                lappend unrecognized $label
             }
          }
       }
       if {[llength $unrecognized]>0} {
          return -code error "Unrecognized option label(s) in\
                      Oxs_Mif SetOptions method: $unrecognized"
       }
    }

    method HaveOption { label } {
       return [info exists options($label)]
    }

    method GetOption { label } {
        if {![info exists options($label)]} {
            return -code error "Option \"$label\" not set."
        }
        return $options($label)
    }

    method GetAllOptions { args } {
       if {[llength $args]>0} {
          return -code error "wrong # args: should be\
                        \"GetOptions\""
       }
       return [array get options]
    }

    method GetOptionsByOid { oid protocol } {
       # Retuns options array modified by destextra settings for the
       # oid, if any. Provides behavior similar to method FinalizeAssign
       # but for Oxs_Destination objects constructed after
       # FinalizeAssign has finished.
       # Note: "protocol" argument reserved for future use (not used
       #       at this time).
       if {[info exists assigned($oid)]} {
          set tag $assigned($oid)
          set di_opts [dict get $destextra $tag]
       } else {
          set di_opts [array get options]
       }
       return $di_opts
    }

    method GetDestExtra { oid } {
       if {![info exists assigned($oid)]} {
          return -code error \
             "Destination oid \"$oid\" not registered in Oxs_Mif"
       }
       set tag $assigned($oid)
       if {![dict exists $destextra $tag]} {
          return -code error \
             "Destination \"$tag\" not registered in Oxs_Mif"
       }
       return [dict get $destextra $tag]
    }

    method RegisterCleanupHandler { script } {
       lappend cleanup_handlers $script
    }

    method Cleanup {} {
       foreach script $cleanup_handlers {
          interp eval $mif_interp $script
       }
    }

    method Dump {} {
        # Return specify block data.
        # NB: There may be additional data stored away
        #  in $mif_interp, for example, proc definitions.
        set specstr ""
        foreach k $speckeys {
            append specstr "[list Specify $k $spec($k)]\n"
        }
        return $specstr
    }

    # To set up a regression test run, call the SetRegressionTestLevel
    # proc to initialize the testing level and base output names before
    # creating the Oxs_Mif object. This will adjust random number
    # generation and run parameters in accordance with the specified
    # level. After the Oxs_Ext objects are created the
    # Oxs_DriverLoadTestSetup command can be called by the controlling
    # script (e.g., boxsi.tcl) to modify driver behavior.
    proc SetRegressionTestLevel { level testname } {
       set regression_test_level $level
       set regression_test_basename $testname
    }

    private method RegressionTestSetup {} {
       # This is not a standard run, but rather part of a regression
       # test.  If level == 1, then make the following changes to the
       # problem specification:
       #
       #   1) Clear any mif-specified output destination and schedules
       #   2) Make an archive destination
       #   3) Introduce a per-step DataTable output.
       #   4) Initialize random number stream to a fixed value.
       #
       # The last won't work as intended if the random number stream is
       # used during the parsing of the MIF file.  The only workaround
       # would appear to be to initialize RandomSeed and then disable
       # the interface before the MIF file is loaded.
       #
       # For all non-zero level, the run basename (as used for
       #  mmArchive output) is set to
       #
       #      "$regressiontest_basename"
       #
       # IMPORTANT NOTE: This routine only affects variables local to
       # Oxs_Mif, and so must be called *BEFORE* SetupInitialSchedule.
       #
       if {$regression_test_level < 1 } { return }  ;# Not a regression test
       $this SetOptions [list basename $regression_test_basename]
       if {$regression_test_level < 2} {
          catch {unset schedule}
          set destkeys {}
          catch {unset dest}
          set destextra [dict create]
          $this Destination archive mmArchive
          $this Schedule DataTable archive Step 1
       }
    }

    Destructor {
       Oc_EventHandler Generate $this Delete
       Oc_EventHandler DeleteGroup $this
       if {!$mif_interp_nodelete} {
          catch {interp delete $mif_interp}
       }
    }
}
