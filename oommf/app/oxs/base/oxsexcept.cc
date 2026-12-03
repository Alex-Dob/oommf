/* FILE: oxsexcept.cc                 -*-Mode: c++-*-
 *
 * Exception classes for Oxs.
 *
 */

#include <iostream>
#include <cctype>    // std::tolower
#include <cstdlib>

#include "oxsexcept.h"

/* End includes */

#ifndef NDEBUG
enum class OxsExceptionAbortBehavior { immediate, unwind };
OxsExceptionAbortBehavior CheckAbort()
{
  std::string request = "immediate"; // Default setting
  Oc_GetOcOption("","DebugAbort",request);
  for(auto it=request.begin(); it!= request.end(); ++it) {
    // Make lowercase to simplify comparison
    *it = static_cast<char>(std::tolower(*it));
  }
  OxsExceptionAbortBehavior oeab = OxsExceptionAbortBehavior::immediate;
  if(request.compare("immediate")!=0) {
    oeab = OxsExceptionAbortBehavior::unwind;
  }
  return oeab;
}
#endif // NDEBUG


// Note: We put these constructors in a separate file so we
// have a convenient place to put a debugger breakpoint
// from which a backtrace may be obtained.
Oxs_Exception::Oxs_Exception(const std::string& text)
  : msg(text), line(-1), suggested_display_count(-1)
{}

Oxs_Exception::Oxs_Exception
(const std::string& text,
 const std::string& msgsubtype,
 const std::string& msgsrc,
 const char* msgfile,
 int msgline,
 int sd_count)
  : msg(text), subtype(msgsubtype),
    src(msgsrc), file(msgfile), line(msgline),
    suggested_display_count(sd_count)
{}

std::string Oxs_Exception::FullType() const
{
  std::string full_type = MessageType();
  if(!subtype.empty()) {
    if(!full_type.empty()) {
      full_type += " : ";
    }
    full_type += subtype;
  }
  return full_type;
}

std::string Oxs_Exception::FullSrc() const
{
  std::string full_src = src;
  if(!file.empty()) {
    if(!src.empty()) {
      full_src += "; ";
    }
    full_src += "File: ";
    full_src += file;
    if(line>=0) {
      char numbuf[256];
      Oc_Snprintf(numbuf,sizeof(numbuf),", line %d",line);
      full_src += numbuf;
    }
  }
  return full_src;
}

std::string Oxs_Exception::DisplayCountAsString() const
{
  char numbuf[256];
  Oc_Snprintf(numbuf,sizeof(numbuf),"%d",DisplayCount());
  return static_cast<std::string>(numbuf);
}

const char* Oxs_Exception::what() const noexcept
{
  std::string wrkmsg;
  std::string wrksrc = FullSrc();
  std::string wrktype = FullType();
  if(wrksrc.size()>0)  wrkmsg += wrksrc  + std::string("\n");
  if(wrktype.size()>0) wrkmsg += wrktype + std::string("\n");
  wrkmsg += MessageText();
  workspace = wrkmsg;
  return workspace.c_str();
}


// Debug support: Oxs_ExceptionDebugAbort is a mediator class or thunk
// lying between concrete exception classes and Oxs_Exception which
// allows one point control on abort behavior during exception class
// creation, to wit: Any class which inherits from this class will abort
// upon creation if NDEBUG is not defined. In that case the abort call
// will originate inside the Oxs_ExceptionDebugAbort::AbortControl
// constructor in oxsexcept.cc. This behavior can be overridden via the
// DebugAbort Oc_Option in oommf/config/local/options.tcl.
#ifdef NDEBUG
Oxs_ExceptionDebugAbort::AbortControl::AbortControl(const Oxs_Exception*) {}
#else
Oxs_ExceptionDebugAbort::AbortControl::AbortControl
(const Oxs_Exception* except)
{
  std::cerr << "\nDEBUG EXCEPTION---\n" <<
    except->MessageText() << "\n---" << std::endl;
  if(CheckAbort() == OxsExceptionAbortBehavior::immediate) {
    abort();
  }
}
#endif
