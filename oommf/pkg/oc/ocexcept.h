/* FILE: except.h                    -*-Mode: c++-*-
 *
 *   Simple exception object for C++ exceptions.
 *
 * NOTICE: Please see the file ../../LICENSE
 *
 * Last modified on: $Date: 2015/05/13 02:03:00 $
 * Last modified by: $Author: donahue $
 */

#ifndef _OC_EXCEPT
#define _OC_EXCEPT

#include <cstdarg>
#include <cstdlib>
#include <atomic>
#include <string>

#include "autobuf.h"
#include "imports.h"

#if OC_ASYNC_EXCEPTION_HANDLING == OC_ASYNC_EXCEPT_SEH
// NB: OC_ASYNC_EXCEPT* macros defined in ocport.h, which
//     is #include'd in imports.h
# include <eh.h> // For _set_se_translator (structured exception handling)
                 // Defines struct _EXCEPTION_POINTERS.
# include <winternl.h> // RtlNtStatusToDosError
#endif


/* End includes */     /* Optional directive to pimake */

//////////////////////////////////////////////////////////////////////////
// Class documentation structure
struct ClassDoc {
public:
  const char* const classname;
  const char* const maintainer;
  const char* const revision;
  const char* const revdate;
  ClassDoc(const char* classname_,const char* maintainer_,
	   const char* revision_, const char* revdate_)
    : classname(classname_), maintainer(maintainer_),
      revision(revision_), revdate(revdate_) {}
};

////////////////////////////////////////////////////////////////////////
// A simple throw wrapper
#define OC_THROWTEXT(text)                                       \
  OC_THROW(std::string("ERROR\n"                                 \
               "   in file: " __FILE__ "\n"                      \
               "   at line: " OC_STRINGIFY(__LINE__) "\n")       \
           + std::string(text) )

// Wrapper for throwing a pure string Oc_Exception (no formatting)
#define OC_THROWEXCEPT(class,func,errmsg) \
  OC_THROW(Oc_Exception(__FILE__,__LINE__,class,func,errmsg))

// Wrapper for PlainError replacement. Note that the Oc_Exception
// constructor required parameter "fmt" is embedded in the macro
// ellipsis; this is necessary to allow a fmt string without args.
#define OC_PLAINERROR(errcode,func,...)                             \
  throw(Oc_Exception(errcode,func,__FILE__,__LINE__,__VA_ARGS__))

////////////////////////////////////////////////////////////////////////
// Simple exception object.  Sample usage is:
//
//   OC_THROW(Oc_Exception(__FILE__,__LINE__,"My_Class","My_Function",
//            4096,"Too many fubars (%d) for input string %.3500s",
//            fubar_count,fubar_input);
//
// The fifth argument to the Oc_Exception constructor, errmsg_size (here
// 4096), must be large enough to hold the result of evaluating the
// format string errfmt with the appended arguments.  It is strongly
// recommended that any %s format directives include a precision
// setting (".3500" in the above example) to protect against overflow
// in filling the extended error message buffer.
//
class Oc_Exception {
public:
  Oc_Exception
  (const char* file_in,      // File from which exception is thrown
   int lineno_in,            // Line number from which exception is thrown
   const char* classname_in, // Name of class throwing exception
   const char* funcname_in,  // Name of function throwing exception
   size_t errmsg_size,       // Buffer size needed to hold extd. error msg
   const char* errfmt,       // Format string for extended error message
   ...);                     // arguments for errfmt
  // Any of the char* may be set to nullptr, in which case an empty
  // string will be substituted.

  // Versions of the previous where the error message is a pure string
  // not requiring any formatting.
  Oc_Exception
  (const char* file_in,      // File from which exception is thrown
   int lineno_in,            // Line number from which exception is thrown
   const char* classname_in, // Name of class throwing exception
   const char* funcname_in,  // Name of function throwing exception
   const char* errmsg_in);   // Error message

  Oc_Exception
  (const char* file_,      // File from which exception is thrown
   int lineno_,            // Line number from which exception is thrown
   const char* classname_, // Name of class throwing exception
   const char* funcname_,  // Name of function throwing exception
   const std::string& errmsg_) // Error message
    : Oc_Exception(file_,lineno_,classname_,funcname_,errmsg_.c_str()) {}

  // Drop-in replacement for oommf/pkg/nb/errorhandlers: FatalError()
  Oc_Exception
  (int errorcode,const char* membername,
   const ClassDoc &class_doc,
   const char* filename,int lineno,
   const char* fmt,...);

  Oc_Exception
  (int errorcode,const char* membername,
   const ClassDoc &class_doc,
   const char* filename,int lineno,
   const std::string& errmsg)
    : Oc_Exception(errorcode,membername,class_doc,filename,lineno,
                   errmsg.c_str()) {}

  // Replacement for oommf/pkg/nb/errorhandlers: PlainError()
  Oc_Exception(int errorcode,const char* func,
               const char* filename,int lineno,
               const char* fmt,...);

  virtual ~Oc_Exception() {} // Make sure all child classes get
  /// their destructor called on destruction of base class ptr.

  // ConstructMessage is intended to build a generic error message
  // out of the data stored in this object.  We may add interfaces
  // to the private data if there arises a need for specially
  // tailored error messages.  As a convenience, the return value is
  // a pointer to the import msg buffer.
  std::string ConstructMessage() const;
  const char* ConstructMessage(Oc_AutoBuf& msg) const {
    msg = ConstructMessage();
    return msg.GetStr();
  }

  // Routines to modify errmsg.  These are intended for use
  // by routines that catch and rethrow the exception, in
  // order to add additional info.
  void PrependMessage(const char* prefix);
  void PostpendMessage(const char* suffix);
  void PrependMessage(const std::string& prefix) {
    PrependMessage(prefix.c_str());
  }
  void PostpendMessage(const std::string& suffix) {
    PostpendMessage(suffix.c_str());
  }

  int ExitCode() const { return exitcode; }

protected:
  void SetErrMsg(size_t errmsg_size,const char* errfmt,va_list ap);

private:
  std::string file;      // File from which exception is thrown
  int         lineno;    // Line number from which exception is thrown
  std::string classname; // Name of class throwing exception, or
  /// empty if exception is being thrown from outside a class.
  std::string funcname;  // Name of function throwing exception
  std::string errmsg;    // Extended error information
  std::string source_extras; // Typically maintainer information from ClassDoc
  int         exitcode;  // Optional exit code
};

// Error reported by Tcl interpreter
class Oc_TclError : public Oc_Exception {
private:
  std::string error_info;
  std::string error_code;
public:
  const char* ErrorInfo() { return error_info.c_str(); }
  const char* ErrorCode() { return error_code.c_str(); }
  const char* MessageType() const { return "Tcl error"; }
  Oc_TclError
  (const char* file,      // File from which exception is thrown
   int lineno,            // Line number from which exception is thrown
   const char* classname, // Name of class throwing exception
   const char* funcname,  // Name of function throwing exception
   const char* ei,        // Tcl error info
   const char* ec,        // Tcl error code
   size_t errmsg_size,       // Buffer size needed to hold extd. error msg
   const char* errfmt,    // Format string for extended error message
   ...)                   // arguments for errfmt
    : Oc_Exception(file,lineno,classname,funcname,0,0),
      error_info(ei), error_code(ec)
  {
    // Finish initialization by setting formatted error message
    va_list arg_ptr;
    va_start(arg_ptr,errfmt);
    SetErrMsg(errmsg_size,errfmt,arg_ptr);
    va_end(arg_ptr);
  }
};

// Asynchronous exception handling
#if OC_ASYNC_EXCEPTION_HANDLING == OC_ASYNC_EXCEPT_NONE
class Oc_AsyncError {
public:
  static void RegisterHandler();
  static void RegisterThreadHandler() {}
};
#else // OC_ASYNC_EXCEPTION_HANDLING != OC_ASYNC_EXCEPT_NONE
class Oc_AsyncError {
public:
  // RegisterHandler queries the Oc_Option database for the desired
  // handler type, stores that in the private handler_type variable, and
  // sets up the handler. The Oc_Option database is part of the global
  // Tcl interp (Oc_GlobalInterpreter), and as such should only be
  // accessed from the main thread. Also, don't call this until after
  // Oc_InitScript has been run so that the Oc_Option database is set
  // up from oommf/config/{options.tcl,local/options.tcl}.
  //
  // On unix systems signal handlers are inherited by child threads, so
  // no additional registration is necessary. Under Windows, however,
  // each child thread needs to make a separate registration. Do this by
  // calling RegisterThreadHandler, which uses the cached handler_type
  // value instead of accessing the Oc_Option database. It is therefore
  // necessary that RegisterHandler is called from the main thread
  // before any children may call RegisterThreadHandler.
  //
  // To simplify client coding, RegisterThreadHandler is a nop on
  // non-Windows (i.e., presumed unix-based) systems.
  static void RegisterHandler();
#if OC_SYSTEM_TYPE == OC_WINDOWS
  static void RegisterThreadHandler();
#else
  static void RegisterThreadHandler() {} // NOP on unix-like platforms
#endif

private:
  static volatile std::atomic<int> handler_type;
  // std::signal handling
  static void CatchSignal(int signalNumber);
  static void HandleSignal();
#if OC_ASYNC_EXCEPTION_HANDLING == OC_ASYNC_EXCEPT_SEH
  static void CatchSEH(unsigned int errcode,_EXCEPTION_POINTERS*);
  static void HandleSEH();
  static void SignalSEH();
  static void NoCatchSEH(unsigned int errcode,_EXCEPTION_POINTERS*);
#endif

  // clang++ on macOS, at least as of late 2023, does not support the
  // C++11 standard function quick_exit(), but does have _Exit().
  // _Exit() doesn't call at_quick_exit() handlers, but is better than
  // nothing?!
#if OC_HAVE_QUICKEXIT
  [[noreturn]] static void QuickExit (int status) noexcept {
    std::quick_exit(status);
  }
#else // !OC_HAVE_QUICKEXIT
  [[noreturn]] static void QuickExit (int status) noexcept {
    std::_Exit(status);
  }
#endif // OC_HAVE_QUICKEXIT

};
#endif // OC_ASYNC_EXCEPTION_HANDLING == OC_ASYNC_EXCEPT_NONE

#endif // _OC_EXCEPT
