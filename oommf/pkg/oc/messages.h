/* FILE: messages.h                   -*-Mode: c++-*-
 *
 *	Routines which provide message display services
 *
 * NOTICE: Please see the file ../../LICENSE
 *
 * Last modified on: $Date: 2011/06/02 08:42:29 $
 * Last modified by: $Author: donahue $
 */

#ifndef _OC_MESSAGES
#define _OC_MESSAGES

#include <chrono>
#include <cstdio>
#include <cstdarg>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>

#include "ocport.h"
#include "autobuf.h"
#include "imports.h"

/* End includes */     /* Optional directive to pimake */

/* Prototypes for the routines defined in messages.cc */
#if (OC_SYSTEM_TYPE == OC_WINDOWS)
Tcl_CmdProc Oc_WindowsMessageBoxCmd;
#endif

/************************************************************************/
/* Tcl-based file access utilities                                      */
/*                                                                      */
/* Oc_GetDirName(string&) takes a filename string and returns a Tcl_Obj */
/* holding the normalized path to the file's parent directory. Returns  */
/* nullptr on error. The client is responsible for freeing the Tcl_Obj. */
/*                                                                      */
/* Oc_GetDirName(string&,string&) is the same as Oc_GetDirName(string), */
/* but fills a std::string and returns 1 on success, 0 on error.        */
/*                                                                      */
/* The Oc_IsFileWritable routines import either a std::string or a      */
/* Tcl_Obj holding a file path. Return is 1 if the file is writable,    */
/* otherwise 0.                                                         */

Tcl_Obj* Oc_GetDirName(const std::string& filename);
int Oc_GetDirName(const std::string& filename,std::string& dirname);
int Oc_IsFileWritable(Tcl_Obj* filepath);
int Oc_IsFileWritable(const std::string& filename);

/* Tcl-based file access utilities end                                  */
/************************************************************************/

/************************************************************************/
/* C-level file locking. This code should be kept compatible with       */
/* the Tc-level file locking code Oc_LockFile in oc/messages.tcl.       */
/* Typical usage is through Oc_Report::Log, e.g.,                       */
/*                                                                      */
/*   Oc_Report::Log << "\n" << Oc_LogSupport::GetLogMark()              */
/*                  << "\nNUMA node count/memory interleave mask: "     */
/*                  << Oc_NumaGetNodeCount()                            */
/*                  << "/" << ab.GetStr()                               */
/*                  << std::endl;                                       */
/*   Oc_Report::Log.FlushFileBuffer();                                  */
/*                                                                      */
/* Oc_Report::Log immediately writes messages to clog (if enabled) and  */
/* also stores them into a buffer. The buffer is only written to disk   */
/* when Oc_Report::Log.FlushFileBuffer() is called, which uses          */
/* Oc_FileLock to lock and and unlock the log file around the buffer    */
/* dump.                                                                */
/*                                                                      */
class Oc_FileLock {
public:
  static std::string ConstructLockName(const std::string& logfile) {
    std::string lockfile = logfile + std::string(".lock");
    return lockfile;
  }

  static int AcquireLock(const std::string& lockfile,
                         int wait_time,int stale_time,
                         std::string& lockmsg);

  // C++ implementation of the Tcl routine Oc_LockFile AcquireLock in
  // oc/log.tcl.
  // Return is 1 on success, 0 on timeout.
  // Information detailing atypical processing, if any, is appended to the
  // lockmsg export.
  //
  // Note: If wait_time<0 then locking is disabled, and the return value
  //       will be 0. This doesn't represent a failure mode, so adjust
  //       error and warning messages accordingly.

  // When writing is complete, call ReleaseLock iff AcquireLock returned
  // true.
  static void ReleaseLock(const std::string& lockfile) {
    std::remove(lockfile.c_str());
  }

private:
  static constexpr int min_retry_ms =  15;  // Min and max retry wait times,
  static constexpr int max_retry_ms = 125;  // in ms, for lock acquistion.
  // The retry times should probably match those for Oc_LockFile in
  // filelog.tcl.

  static int ExclusiveOpen(const std::string& filename,
                           const std::string message);

  static int GetFileModTime(const std::string& filename,
             std::chrono::time_point<std::chrono::system_clock>& modtime);
};

/* C-level file locking end.                                            */
/************************************************************************/

void
Oc_EllipsizeMessage(char* buf,OC_INDEX bufsize,const char* msg);

Tcl_CmdProc Oc_SetPanicHeaderCmd;
void Oc_InitPanic(const char *);
void Oc_SetPanicHeader(const char *);
OC_INDEX Oc_Snprintf(char *, size_t, const char *, ...);
OC_INDEX Oc_Vsnprintf(char *, size_t, const char *, va_list);
void Oc_BytesToAscii(const unsigned char *,OC_INDEX,Oc_AutoBuf&);
void Oc_ErrorWrite(const char *,...);

class Oc_LogSupport {
public:
  void static InitPrefix(const std::string& prefix);
  static std::string GetTimeStamp();
  static std::string GetLogMark(); // Prefix + timestamp
private:
  static std::string log_prefix;
  static std::mutex log_mutex;
};

Tcl_CmdProc Oc_LogSupportInitPrefixCmd;
Tcl_CmdProc Oc_LogSupportGetLogMarkCmd;

namespace Oc_Report {
  class TeeBuffer; // Forward declaration
  class TeeStream : public std::ostream {
  public:
    TeeStream(TeeBuffer* buf);
    TeeStream() = delete;
    TeeStream(const TeeStream&) = delete;
    TeeStream& operator=(const TeeStream&) = delete;
    bool CopyToClog(bool status);
    void FlushFileBuffer();
    void ClearFileList();
    void AddFile(const std::string& filename);
    void SetLockControls(int wait_time,int stale_time);
    void GetLockControls(int& wait_time,int& stale_time);
    // NOTE 1: ClearFileList() and AddFile() are automatically called by
    //         the Tcl Oc_FileLogger class in pkg/oc/log.tcl. So there
    //         is typically no reason to call these two routines from
    //         C-level code (i.e., usually the Tcl script entry code
    //         such as oxsii.tcl or boxsi.tcl will handle setting up
    //         logging destinations). SetLockControls is called in the
    //         Oc_LockFile class constructor (pkg/oc/log.tcl).
    //
    // NOTE 2: Imports to AddFile must be a fully resolved pathname,
    //         e.g. output from the Tcl 'file normalize' command.

  private:
    TeeBuffer* tbuf;
  };
  extern TeeStream Log;
} // namespace Oc_Report

Tcl_CmdProc Oc_ReportClearLogFileList;
Tcl_CmdProc Oc_ReportAddLogFile;
Tcl_CmdProc Oc_ReportCopyToClog;
Tcl_CmdProc Oc_SetLogLockControls;
Tcl_CmdProc Oc_GetLogLockControls;

// Template wrapper around ostringstream string conversion code.
// Intended primarily for use in building error message std::strings.
template <typename T>
std::string Oc_MakeString(const T& obj) {
  std::ostringstream oss;
  oss << obj;
  return oss.str();
}

#endif /* _OC_MESSAGES */
