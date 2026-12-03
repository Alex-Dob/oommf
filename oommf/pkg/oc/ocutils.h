/* FILE: ocutils.h                   -*-Mode: c++-*-
 *
 *      Utility code, wrapped in namespace Oc_Utils
 *
 * NOTICE: Please see the file ../../LICENSE
 *
 */

#ifndef _OCUTILS
#define _OCUTILS

namespace Oc_Utils {

  // Standard code block for initializing a Tcl static package,
  // with error handling. Note that this routine uses Oc_Log
  // to report errors, so StaticPkgInit should probably NOT
  // be used to initialize Oc. For that, try
  //
  //   if(Oc_Init(interp) != TCL_OK) { return TCL_ERROR; }
  //   Tcl_StaticPackage(interp, "Oc", Oc_Init, NULL);
  //
  inline void StaticPkgInit
  (Tcl_Interp* interp,
   Tcl_PackageInitProc init_func,
   const char* init_name) {
    try {
      if (init_func(interp) == TCL_ERROR) {
        Tcl_DString buf;
        Tcl_DStringInit(&buf);
        Tcl_DStringAppend(&buf, "Oc_Log Log", -1);
        Tcl_DStringAppendElement(&buf, Tcl_GetStringResult(interp));
        Tcl_Eval(interp, Tcl_DStringAppendElement(&buf, "error"));
        Tcl_DStringFree(&buf);
        Tcl_Exit(1);
      }
      Tcl_StaticPackage(interp, init_name, init_func, NULL);
    } catch(...) {
      std::cerr << "\n*** Initialization error in package "
                << init_name << " ***" << std::endl;
      throw;
    }
  }

} // End Oc_Utils namespace

#endif /* _OCUTILS */
