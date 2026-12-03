/* FILE: chanwrap.cc                 -*-Mode: c++-*-
 *
 * C++ wrappers for Tcl channels.  These wrappers are exception safe,
 * and also provide low-overhead, buffered byte-at-a-time access to
 * the channels.  Support is only for strictly read-only or write-only
 * channels.  Also, once a channel is attached to one of these objects,
 * only access through the object is allowed; e.g., direct calls to
 * Tcl_Read will almost certainly result in undetected reordering or
 * lossage of bytes on the input channel.  If the channel supports
 * random seeks (via Tcl_Tell and Tcl_Seek), then the channel can
 * be detached from the object, after which all the standard Tcl
 * I/O calls can be used again.
 *
 * NOTICE: Please see the file ../../LICENSE
 *
 * Last modified on: $Date: 2015/04/17 17:17:03 $
 * Last modified by: $Author: dgp $
 */

#include <cassert>

#include "oc.h"

#include "chanwrap.h"
#include "functions.h"

/* End includes */     /* Optional directive to build.tcl */


////////////////////////////////////////////////////////////////////////
// Wrapper for read-access Tcl channels

#define NB_INPUTCHANNEL_BUFSIZE 65536
#define NB_INPUTCHANNEL_ERRBUFSIZE 4096

Nb_InputChannel::Nb_InputChannel(Tcl_Interp* use_interp)
  : interp(use_interp), chan(nullptr),buf_fillsize(0),buf_offset(0)
{
    assert(NB_INPUTCHANNEL_BUFSIZE>0);
    buf.SetLength(NB_INPUTCHANNEL_BUFSIZE);
}

Nb_InputChannel::Nb_InputChannel()
  : Nb_InputChannel::Nb_InputChannel(nullptr) {}

void Nb_InputChannel::OpenFile(const char* filename,
                               const char* translation)
{
  Close();

  Oc_DirectPathname(filename,file_descriptor);

  chan = Tcl_OpenFileChannel(interp,file_descriptor.GetStr(), "r",0);
  if(chan==nullptr) {
    // Unable to open file.
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Nb_InputChannel","OpenFile",
                       NB_INPUTCHANNEL_ERRBUFSIZE+2000,
                       "Unable to open file \"%.2000s\" for reading.",
                       file_descriptor.GetStr()));
  }

  if(Tcl_SetChannelOption(interp,chan, "-translation", translation)!=TCL_OK ||
     Tcl_SetChannelOption(interp,chan, "-buffering", "full")!=TCL_OK ||
     Tcl_SetChannelOption(interp,chan,"-buffersize", OC_STRINGIFY(NB_INPUTCHANNEL_BUFSIZE))!=TCL_OK) {
    // Channel configuration error.
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Nb_InputChannel","OpenFile",
                       NB_INPUTCHANNEL_ERRBUFSIZE+2000,
                       "Unable to configure input channel"
                       " for file \"%.2000s\".",
                       file_descriptor.GetStr()));
  }
  buf_fillsize = buf_offset = 0;
}

int Nb_InputChannel::Close
(std::string* errorinfo,
 std::string* tclresult)
{ // Close channel.
  // Returns 0 if no error occurred.
  // If close returns an error, interp is set, and chan was a command pipeline, then
  //    Nb_InputChannel::Close returns the command exit code.
  // Otherwise returns 1.
  int errcode = TCL_OK;
  if(errorinfo) errorinfo->clear();
  if(tclresult) tclresult->clear();
  if(chan!=nullptr) {
    errcode = Tcl_Close(interp,chan);
  }
  chan=nullptr;
  buf_fillsize = buf_offset = 0; // Reset Nb_InputChannel
  file_descriptor.Dup("");

  // Fill tclresult, if requested
  if(interp && tclresult) {
    *tclresult = std::string(Tcl_GetStringResult(interp));
  }

  if(errcode == TCL_OK) {
    return 0; // No error
  }

  int return_code = 1; // Default (error) return code
  if(interp != nullptr && errcode == TCL_ERROR) {
    // Error occurred.
    // If requested, fill errorinfo.
    // If channel was a command pipeline, then extract command exit code.

    // Query interp for return code from close operation
    Tcl_Obj *options = Tcl_GetReturnOptions(interp, TCL_ERROR);
    Tcl_IncrRefCount(options); // Apparently optional (see DGP note
                               // below), but shouldn't hurt.
    if(errorinfo) {
      // Extract errorinfo
      Tcl_Obj* key = Tcl_NewStringObj("-errorinfo", -1); // dict key
      Tcl_Obj* val;
      Tcl_IncrRefCount(key);
      int lookup = Tcl_DictObjGet(nullptr, options, key, &val);
      Tcl_DecrRefCount(key);
      if(lookup == TCL_OK) {
        // The TCL_ERROR dictionary is guaranteed to contain an
        // -errorinfo key, so lookup should always be TCL_OK.
        *errorinfo = Tcl_GetString(val);
      }
      // Note on ref counts: The "key" obj is created here, and so needs
      // to be released, hence the Tcl_DecrRefCount(key). The preceding
      // Tcl_IncrRefCount(key) is probably optional, but doesn't hurt.
      // The returned value "val" points to an obj maintained by the
      // "options" dictionary. The pointer is valid as long as the
      // dictionary is unchanged. Moreover, the dictionary is responsible
      // for the lifetime of the *val, so the code here doesn't need to
      // mess with its reference count.
    }

    {
      // If the (TCL_ERROR guaranteed key) -errorcode is the 3 element
      // list "CHILDSTATUS <pid> <exitcode>" then chan was a command
      // channel, in which case use <exitcode> as the
      // Nb_InputChannel::Close() return value.
      Tcl_Obj *key = Tcl_NewStringObj("-errorcode", -1); // dict key
      Tcl_Obj *ec_vals;
      Tcl_IncrRefCount(key);
      int lookup = Tcl_DictObjGet(nullptr, options, key, &ec_vals);
      Tcl_DecrRefCount(key);
      if(lookup == TCL_OK) { // Should be guaranteed OK
        Tcl_Size code_count;
        Tcl_Obj **code_objs;
        Tcl_IncrRefCount(ec_vals);
        if(Tcl_ListObjGetElements(interp, ec_vals, &code_count, &code_objs)
           == TCL_OK && code_count>0) {
          std::string chkcode = Tcl_GetString(code_objs[0]);
          if(chkcode.compare("NONE")==0) {
            // No error. In the case of a command pipeline Tcl_Close
            // returns TCL_ERROR if the pipeline wrote to stderr, in which
            // case errorinfo above holds the stderr output.
            return_code = 0;
          } else if(chkcode.compare("CHILDSTATUS")==0 && code_count == 3) {
            // Non-zero command pipeline exit code
            int tmp_code;
            if(Tcl_GetIntFromObj(interp,code_objs[2],&tmp_code) == TCL_OK) {
              return_code = tmp_code;
            }
          }
        }
        Tcl_DecrRefCount(ec_vals);
      }
    }

    Tcl_DecrRefCount(options);
    // WRT Tcl_DecrRefCount(options), DGP writes (15-Jul-2025):
    //
    // The advice in the 8.6 man page (for Tcl_GetReturnOptions) is
    // correct.
    //
    // Tcl_GetReturnOptions() gives you an unshared *copy* of the
    // dictionary stored in the interp.  You can alter it as you
    // wish. When done, you should either free it with a decrement of
    // the refCount, or use another Tcl routine to transfer ownership
    // back to Tcl.  Often this will be a call to
    //
    //    Tcl_SetReturnOptions()
  }

  return return_code;
}

int Nb_InputChannel::FillBuf()
{
  buf_offset=0;
  buf_fillsize = static_cast<int>(Tcl_Read(chan,(char*)buf,
                                           NB_INPUTCHANNEL_BUFSIZE));
  if(buf_fillsize<0) {
    buf_fillsize = 0;
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Nb_InputChannel","FillBuf",
                       NB_INPUTCHANNEL_ERRBUFSIZE+4000,
                       "Read error on \"%.2000s\": %.2000s",
                       file_descriptor.GetStr(),
                       Tcl_ErrnoMsg(Tcl_GetErrno())));
  }
  return buf_fillsize;
}

#undef NB_INPUTCHANNEL_BUFSIZE
#undef NB_INPUTCHANNEL_ERRBUFSIZE

////////////////////////////////////////////////////////////////////////
// Very simple C++ wrapper for Tcl_OpenFileChannel.
// Throws an Oc_Exception on error.

void Nb_FileChannel::Open
(const char* filename_in,
 const char* mode,
 int permissions)
{
  Close();
  filename = filename_in;

  int orig_errno=Tcl_GetErrno();
  Tcl_SetErrno(0);
  chan = Tcl_OpenFileChannel(NULL,filename,
                             const_cast<char*>(mode),
                             permissions);
  /// We'll *ASSUME* Tcl isn't really going to modify filename/mode.
  int new_errno=Tcl_GetErrno();
  Tcl_SetErrno(orig_errno);

  if(chan==nullptr) {
    // File open failure
    std::string msg=std::string("Failure to open file \"") + std::string(filename_in)
      + std::string("\" with mode %.8s permissions 0%o");
    if(new_errno!=0) msg += std::string(": ") + std::string(Tcl_ErrnoMsg(new_errno));
    else             msg += std::string(".");
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Nb_FileChannel","Open",
                          msg.size()+256,msg.c_str(),mode,permissions));
  }

  try {
    // Set default channel options.  Client may call Tcl_SetChannelOption
    // directly to change these if desired.
    Tcl_SetChannelOption(NULL,chan,"-buffering", "full");
    Tcl_SetChannelOption(NULL,chan,"-buffersize", "100000"); // What's a good size???
    // Binary mode
    Tcl_SetChannelOption(NULL,chan,"-translation", "binary");
  } catch (...) {
    Close();
    throw;
  }
}

void Nb_FileChannel::Flush()
{
  if(Tcl_Flush(chan)!=TCL_OK) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Nb_FileChannel","Flush",
                          4000 + filename.GetLength(),
                          "Error flushing channel for file \"%s\": %.3500s",
                          filename.GetStr(),
                          Tcl_ErrnoMsg(Tcl_GetErrno())));
  }
}

void Nb_FileChannel::Close()
{
  if(chan!=0) {
    if(Tcl_Close(NULL,chan)!=TCL_OK) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,"","Nb_CloseChannel",
                            4000 + filename.GetLength(),
                            "Error closing channel for file \"%s\": %.3500s",
                            filename.GetStr(),
                            Tcl_ErrnoMsg(Tcl_GetErrno())));
    
    }
    chan = 0;
  }
  filename.Dup("");
}
