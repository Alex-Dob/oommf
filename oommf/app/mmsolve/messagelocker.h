/* FILE: messagelocker.h                    -*-Mode: c++-*-
 *
 * Non-reentrant error handling routines, for use only by single
 * threaded code (like mmsolve). The static Nb_Dstring msg buffer
 * would be a mess if accessed by multiple threads.
 */

#ifndef _MM_MESSAGELOCKER
#define _MM_MESSAGELOCKER

#include "oc.h"
#include "nb.h"

/* End includes */     /* Optional directive to build.tcl */

//////////////////////////////////////////////////////////////////////////
// Class to store error & warning messages in a global Nb_DString
class MessageLocker
{
private:
  static Nb_DString msg;
public:
  static int Reset() { msg.Free(); return 0; }
  static int Append(const OC_CHAR *fmt,...);
  static int GetMessage(Nb_DString& _msg);   // Dup's msg into _msg.
};

#endif // _MM_MESSAGELOCKER
