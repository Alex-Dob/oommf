/* FILE: oxsexcept.h                 -*-Mode: c++-*-
 *
 * Exception classes for Oxs.
 *
 */

#ifndef _OXS_EXCEPT
#define _OXS_EXCEPT

#include <string>
#include <exception>

#include "oc.h"

/* End includes */

// Dummy declarations that should move over to oommf/pkg/oc

#define OXS_THROW(except,text)                                          \
  throw except(std::string("ERROR\n"                                    \
                      "   in file: " __FILE__ "\n"                      \
                      "   at line: " OC_STRINGIFY(__LINE__) "\n")       \
               + text )

#define OXS_TCLTHROW(text,ei,ec)                                        \
  throw Oxs_TclError(std::string("ERROR\n"                              \
                            "   in file: " __FILE__ "\n"                \
                            "   at line: " OC_STRINGIFY(__LINE__) "\n") \
                     + text, ei, ec)

#define OXS_EXTTHROW(except,text,count)                                 \
  throw except(text,"",this->InstanceName(),__FILE__,__LINE__,count)


// Oxs exceptions
class Oxs_Exception : public std::exception {
private:
  std::string msg;

  // Optional extended info
  std::string subtype;
  std::string src;
  std::string file;  // File where exception occurred
  int line;     // Line in "file" where exception occurred
  int suggested_display_count; // Maximum recommended number of times
  /// to show this message; may be used by non-interactive loggers.
  /// Use -1 to indicate no limit.

  mutable std::string workspace; // Buffer for building compound error string;
  /// Exists for lifetime of object.  This is not mutex locked, so any
  /// instance should only be used in one thread.

public:
  Oxs_Exception(const std::string& msgtext);

  // Extended version
  Oxs_Exception(const std::string& msgtext,
                const std::string& msgsubtype,
                const std::string& msgsrc,
                const char* msgfile,int msgline,
                int sdcount);

  virtual ~Oxs_Exception() {}

  void SetSubtype(const std::string& st) { subtype = st; }

  virtual const char* MessageType() const =0;

  std::string MessageText() const { return msg; }
  void Prepend(const std::string& prefix) { msg = prefix + msg; }
  void Postpend(const std::string& suffix) { msg += suffix; }

  // Extended info.  If not available, then string quantities
  // will be empty, and integer quantities will be -1.
  std::string MessageSrc() const { return src; }
  std::string MessageSubtype() const { return subtype; }
  std::string MessageFile() const { return file; }
  int MessageLine() const { return line; }

  std::string FullType() const;  // MessageType + subtype
  std::string FullSrc() const;   // src + file + line

  int DisplayCount() const { return suggested_display_count; }
  std::string DisplayCountAsString() const;

  const char* what() const noexcept; // Virtual member from std::exception
};

// Debug support: Oxs_ExceptionDebugAbort is a mediator class or thunk
// lying between concrete exception classes and Oxs_Exception which
// allows one point control on abort behavior during exception class
// creation, to wit: Any class which inherits from this class will abort
// upon creation if NDEBUG is not defined. In that case the abort call
// will originate inside the Oxs_ExceptionDebugAbort::AbortControl
// constructor in oxsexcept.cc. This behavior can be overridden via the
// DebugAbort Oc_Option in oommf/config/local/options.tcl.
class Oxs_ExceptionDebugAbort : public Oxs_Exception {
public:
  // Inherit all constructors from parent
  using Oxs_Exception::Oxs_Exception;
private:
  class AbortControl {
  public:
    AbortControl(const Oxs_Exception* except);
  };
  AbortControl abort_control{static_cast<const Oxs_Exception*>(this)};
};

// Bad pointer
class Oxs_BadPointer : public Oxs_ExceptionDebugAbort {
public:
  const char* MessageType() const { return "Bad pointer"; }
  // Inherit constructors from parent
  using Oxs_ExceptionDebugAbort::Oxs_ExceptionDebugAbort;
};

// Bad code
class Oxs_BadCode : public Oxs_ExceptionDebugAbort {
public:
  const char* MessageType() const { return "Bad code"; }
  // Inherit constructors from parent
  using Oxs_ExceptionDebugAbort::Oxs_ExceptionDebugAbort;
};

// Data structure lock action failure
class Oxs_BadLock : public Oxs_ExceptionDebugAbort {
public:
  const char* MessageType() const { return "Bad lock"; }
  // Inherit constructors from parent
  using Oxs_ExceptionDebugAbort::Oxs_ExceptionDebugAbort;
};

// Data structure index invalid
class Oxs_BadIndex : public Oxs_ExceptionDebugAbort {
public:
  const char* MessageType() const { return "Bad data index"; }
  // Inherit constructors from parent
  using Oxs_ExceptionDebugAbort::Oxs_ExceptionDebugAbort;
};

// Resource allocation failure
class Oxs_BadResourceAlloc : public Oxs_ExceptionDebugAbort {
public:
  const char* MessageType() const { return "Resource allocation failure"; }
  // Inherit constructors from parent
  using Oxs_ExceptionDebugAbort::Oxs_ExceptionDebugAbort;
};

// Resource deallocation failure
class Oxs_BadResourceDealloc : public Oxs_ExceptionDebugAbort {
public:
  const char* MessageType() const { return "Resource deallocation failure"; }
  // Inherit constructors from parent
  using Oxs_ExceptionDebugAbort::Oxs_ExceptionDebugAbort;
};

// Overflow detected
class Oxs_Overflow : public Oxs_ExceptionDebugAbort {
public:
  const char* MessageType() const { return "Overflow"; }
  // Inherit constructors from parent
  using Oxs_ExceptionDebugAbort::Oxs_ExceptionDebugAbort;
};

// Device full
class Oxs_DeviceFull : public Oxs_ExceptionDebugAbort {
public:
  const char* MessageType() const { return "Device full"; }
  // Inherit constructors from parent
  using Oxs_ExceptionDebugAbort::Oxs_ExceptionDebugAbort;
};

// Bad parameter
class Oxs_BadParameter : public Oxs_ExceptionDebugAbort {
public:
  const char* MessageType() const { return "Bad parameter"; }
  // Inherit constructors from parent
  using Oxs_ExceptionDebugAbort::Oxs_ExceptionDebugAbort;
};

// Bad user input
class Oxs_BadUserInput : public Oxs_ExceptionDebugAbort {
public:
  const char* MessageType() const { return "Bad user input"; }
  // Inherit constructors from parent
  using Oxs_ExceptionDebugAbort::Oxs_ExceptionDebugAbort;
};

// Bad data
class Oxs_BadData : public Oxs_ExceptionDebugAbort {
public:
  const char* MessageType() const { return "Bad data"; }
  // Inherit constructors from parent
  using Oxs_ExceptionDebugAbort::Oxs_ExceptionDebugAbort;
};

// Program logic error
class Oxs_ProgramLogicError : public Oxs_ExceptionDebugAbort {
public:
  const char* MessageType() const { return "Program logic error"; }
  // Inherit constructors from parent
  using Oxs_ExceptionDebugAbort::Oxs_ExceptionDebugAbort;
};

// No memory.  This exists for those broken C++ compilers (you
// know who you are) that don't throw a bad_alloc from new
class Oxs_NoMem : public Oxs_ExceptionDebugAbort {
public:
  const char* MessageType() const { return "Insufficient memory"; }
  // Inherit constructors from parent
  using Oxs_ExceptionDebugAbort::Oxs_ExceptionDebugAbort;
};

// Error inside child thread
class Oxs_BadThread : public Oxs_ExceptionDebugAbort {
public:
  const char* MessageType() const { return "Error running child thread"; }
  // Inherit constructors from parent
  using Oxs_ExceptionDebugAbort::Oxs_ExceptionDebugAbort;
};

// Bad Tcl return type
class Oxs_TclBadReturnType : public Oxs_ExceptionDebugAbort {
public:
  const char* MessageType() const {
    return "Wrong return type from Tcl script";
  }
  // Inherit constructors from parent
  using Oxs_ExceptionDebugAbort::Oxs_ExceptionDebugAbort;
};

// Incomplete initialization
// Note: No NDEBUG abort
class Oxs_IncompleteInitialization : public Oxs_Exception {
public:
  const char* MessageType() const {
    return "Incomplete or incorrect initialization";
  }
  // Inherit constructors from parent
  using Oxs_Exception::Oxs_Exception;
};

// Error reported by Tcl interpreter
// Note: No NDEBUG abort
class Oxs_TclError : public Oxs_Exception {
private:
  std::string error_info;
  std::string error_code;
public:
  const char* ErrorInfo() { return error_info.c_str(); }
  const char* ErrorCode() { return error_code.c_str(); }
  const char* MessageType() const { return "Tcl error"; }
  Oxs_TclError(const std::string& text,const std::string& ei,const std::string& ec)
    : Oxs_Exception(text), error_info(ei), error_code(ec) {}
  Oxs_TclError(const std::string& msgtext,const std::string& ei,const std::string& ec,
               const std::string& msgsubtype,
               const std::string& msgsrc,
               const char* msgfile,int msgline,int sd_count)
    : Oxs_Exception(msgtext,msgsubtype,msgsrc,msgfile,msgline,sd_count),
                    error_info(ei), error_code(ec) {}

};

#endif // _OXS_EXCEPT
