/* FILE: mmdispsh.cc                 -*-Mode: c++-*-
 *
 * A shell program which includes Tcl commands needed to support a
 * vector display application.
 *
 */

#include "oc.h"
#include "vf.h"
#include "mmdispcmds.h"

/* End includes */

int Tcl_AppInit(Tcl_Interp *interp)
{
    Oc_SetDefaultTkFlag(1);
    if (Oc_Init(interp) != TCL_OK) { return TCL_ERROR; }
    Tcl_StaticPackage(interp, "Oc", Oc_Init, NULL);

    Oc_Utils::StaticPkgInit(interp,Nb_Init,"Nb");
    Oc_Utils::StaticPkgInit(interp,Vf_Init,"Vf");
    Oc_Utils::StaticPkgInit(interp,Mmdispcmds_Init,"Mmdispcmds");

    return TCL_OK;
}

int Oc_AppMain(int argc, char **argv)
{
    Oc_Main(argc,argv,Tcl_AppInit);
    return 0;
}
