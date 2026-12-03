# OOMMF: Object Oriented MicroMagnetic computing Framework
## Release 2.1a4

[OOMMF](https://math.nist.gov/oommf/) is a project in the Mathematical
Software Group of the [Applied and Computational Mathematics
Division](https://www.nist.gov/itl/math) of ITL/NIST aimed at developing
portable, extensible public domain micromagnetic programs and tools. The
released code forms a completely functional, micromagnetics package, with
the additional capability to be extended by other programmers so that
developers outside the OOMMF project can build on the OOMMF foundation.

The main contributors to OOMMF are Mike Donahue and Don Porter.
When referencing OOMMF software, please cite the release number and
include the OOMMF DOI, for example:

>M.J. Donahue and D.G. Porter, "OOMMF User's Guide, Version 2.1a4,"  
National Institute of Standards and Technology, Gaithersburg, MD.  
DOI: [10.18434/T4/1502495](https://doi.org/10.18434/T4/1502495)

Citations are an important metric allowing us to track the impact of the
OOMMF project. We periodically collect citations and post them
on the [OOMMF Citation List](https://math.nist.gov/oommf/oommf_cites.html).

OOMMF is written in C++ with a Tcl/Tk interface. Target systems
include a wide range of Unix, Windows, and Mac OS X platforms.
The release number format is X.YqZ, where X.Y is the major.minor
version, q is either "a" or "b", and Z is the patch level. Here "a"
denotes development releases, and "b" indicates stable releases.

------------------------------------------------------------------------

# Installation

Before you can do anything with OOMMF, you must have Tcl/Tk installed
on your computer.  The Tcl/Tk Core is available for free download from
the [Tcl Developer eXchange](http://www.tcl.tk/).  We recommend
the latest Tcl/Tk releases, currently 9.0.4.  OOMMF software does not
support any alpha or beta versions of Tcl/Tk, or any releases before
Tcl/Tk 8.5.

Your computer systems may still have installations of Tcl/Tk 8.  The
OOMMF sources continue to be compatible with Tcl/Tk installations
of versions 8.5 or greater.

Starting with the OOMMF 2.1a2 release, problem specifications in MIF
files may be written in the language Python instead of Tcl.  If you
wish to use this optional capability, your system will need an installation
of Python 3, preferably 3.10 or greater.

## Quick install:
Most OOMMF users on MS Windows platforms will download a release
with pre-compiled executables compatible with Tcl/Tk 9.0.x.  Type
the following commands at an MS-DOS Prompt to start using OOMMF:

	unzip oommf21a4.zip
	cd oommf
	tclsh90 oommf.tcl pimake upgrade
	tclsh90 oommf.tcl

For most OOMMF users on Unix and Mac OS X, the following sequence of
commands should upgrade, build, and run your OOMMF installation:

	gunzip -c oommf21a4.tar.gz | tar xvf -
	cd oommf
	oommf.tcl pimake distclean
	oommf.tcl pimake upgrade
	oommf.tcl pimake
	oommf.tcl

If that does not work, read the more detailed instructions in the
_OOMMF User's Guide_.

------------------------------------------------------------------------

# Documentation and contact information

The _OOMMF User's Guide_ is included in each OOMMF release in PDF,
PostScript, and HTML formats under the directory oommf/doc/userguide/.
These are also available [online](https://math.nist.gov/oommf/doc/).
For detailed instructions on downloading, installing and using OOMMF
software, see the Installation section of the _OOMMF User's Guide_.
For the latest information about OOMMF software, see the
[OOMMF project page](https://math.nist.gov/oommf/).
To contact the OOMMF developers, send e-mail to
<michael.donahue@nist.gov>.
Major updates to the OOMMF project are announced on the "muMAG
Announcement" mailing list.  Visit the [muMAG Mailing
List](http://www.ctcms.nist.gov/~rdm/email-list.html) page to join.

------------------------------------------------------------------------
