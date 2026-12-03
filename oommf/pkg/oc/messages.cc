/* FILE: messages.cc             -*-Mode: c++-*-
 *
 *      Routines which provide message display services.
 *
 * NOTICE: Please see the file ../../LICENSE
 *
 * Last modified on: $Date: 2013/05/22 07:15:35 $
 * Last modified by: $Author: donahue $
 */


#include <cassert>
#include <cstdarg>
#include <cstring>
#include <cstdio>
#include <ctime>

#include <chrono>    // chrono
#include <fstream>   // filebuf
#include <future>    // async
#include <memory>    // unique_ptr
#include <streambuf> // streambuf
#include <string>    // to_string
#include <thread>    // this_thread
#include <utility>   // move
#include <vector>    // vector

#include <sys/types.h>  // Windows docs say types.h should be
#include <sys/stat.h>   // #included before stat.h
#include <fcntl.h>   // open() on unix, O_CREAT etc. on all

#include "messages.h"
#include "oc.h"

// Note: The following OS check uses macros  defined in ocport.h,
// so this check requires ocport.h to be already loaded (here
// via oc.h).
#if (OC_SYSTEM_TYPE == OC_WINDOWS)
# include <io.h>
#endif

/* End includes */     /* Optional directive to pimake */

// The following macros are not picked up from headers on Windows???
#ifndef F_OK
# define F_OK 00
#endif
#ifndef W_OK
# define W_OK 02
#endif
#ifndef R_OK
# define R_OK 04
#endif


#if (OC_SYSTEM_TYPE == OC_WINDOWS)
static int
WindowsMessageBox(const char *buf)
{
  MessageBeep(MB_ICONEXCLAMATION);
  // Title?
  MessageBoxExW(NULL,Oc_AutoWideBuf(buf),Oc_AutoWideBuf("OOMMF Error"),
                MB_ICONSTOP | MB_OK | MB_TASKMODAL | MB_SETFOREGROUND,
                0);
  return TCL_OK;
}

int
Oc_WindowsMessageBoxCmd(ClientData, Tcl_Interp *interp,
                        int argc,const char **argv)
{
    Tcl_ResetResult(interp);
    if (argc != 2) {
        Tcl_AppendResult(interp, argv[0], " must be called with"
            " 1 argument: message", (char *) NULL);
        return TCL_ERROR;
    }
    return WindowsMessageBox(argv[1]);
}

#endif // OC_WINDOWS


/************************************************************************/
/* Tcl-based file access utilities                                      */

Tcl_Obj* Oc_GetDirName(const std::string& filename)
{ // Returns null ptr on error, otherwise a Tcl_Obj holding
  // the normalized path to the parent directory of filename.
  Tcl_Obj* tmpobj = Tcl_NewStringObj(filename.c_str(),
                                     static_cast<int>(filename.length()));
  if(tmpobj == nullptr) return nullptr; // Shouldn't happen
  Tcl_IncrRefCount(tmpobj);

  Tcl_Obj* dirpath = nullptr;
  Tcl_Obj* fullpath = Tcl_FSGetNormalizedPath(nullptr, tmpobj);

  if(fullpath != nullptr) {
    Tcl_IncrRefCount(fullpath);
    Tcl_Size pathsize;
    Tcl_Obj* splitpath = Tcl_FSSplitPath(fullpath, &pathsize);
    if(splitpath != nullptr) { // splitpath should be non-null
      Tcl_IncrRefCount(splitpath);
      if(pathsize < 2) {
        // No bits; return original path?! Special cases include
        // devices such as "NUL" and "PRN" on Windows.
        dirpath = Tcl_DuplicateObj(fullpath) ;
      } else {
        dirpath = Tcl_FSJoinPath(splitpath, pathsize - 1);
      }
      Tcl_DecrRefCount(splitpath);
    }
    Tcl_DecrRefCount(fullpath);
  }
  Tcl_DecrRefCount(tmpobj);
  return dirpath;
}

int Oc_IsFileWritable(Tcl_Obj* filepath)
{ // Returns 1 if writable, 0 on error or if not writable.
  int writable = 0;
  Tcl_IncrRefCount(filepath);
  if (Tcl_FSConvertToPathType(nullptr,filepath) == TCL_OK) {
    writable = (Tcl_FSAccess(filepath, W_OK) == 0);
  }
  Tcl_DecrRefCount(filepath);
  return writable;
}

int Oc_GetDirName(const std::string& filename,std::string& dirname)
{ // Returns 0 on error. Otherwise fills dirname and returns 1.
  Tcl_Obj* dirpath = Oc_GetDirName(filename);
  if(dirpath == nullptr) return 0;
  Tcl_IncrRefCount(dirpath);
  dirname = Tcl_GetString(dirpath);
  Tcl_DecrRefCount(dirpath);
  return 1;  // Return 1 on success
}

int Oc_IsFileWritable(const std::string& filename)
{ // Returns 1 if writable, 0 on error or if not writable
  int result = 0;
  Tcl_Obj* tmpobj = Tcl_NewStringObj(filename.c_str(),
                                     static_cast<int>(filename.length()));
  if(tmpobj == nullptr) return 0; // Shouldn't happen
  Tcl_IncrRefCount(tmpobj);

  Tcl_Obj* fullpath = Tcl_FSGetNormalizedPath(nullptr, tmpobj);
  if(fullpath != nullptr) {
    Tcl_IncrRefCount(fullpath);
    result = Oc_IsFileWritable(fullpath);
    Tcl_DecrRefCount(fullpath);
  }

  Tcl_DecrRefCount(tmpobj);
  return result;
}

/* Tcl-based file access utilities end                                  */
/************************************************************************/


/************************************************************************/
/* C-level file locking. This code should be kept compatible with       */
/* the Tc-level file locking code Oc_LockFile in oc/messages.tcl.       */
/*                                                                      */
/* Note: There is another file locking implementation, Oc_LockChannel,  */
/*       in oc.cc.  That code goes back to 1999 (as compared to         */
/*       Oc_FileLock from Mar 2025). It uses fcntl() on unix,           */
/*       LockFile() on Windows, and is exported to the Tcl interpreter. */
/*       The fcntl() call might work on NFS v2? AFAICT Oc_LockChannel   */
/*       is not used in OOMMF in Mar 2025.                              */

int Oc_FileLock::ExclusiveOpen
(const std::string& filename,
 const std::string message)
{ // Portability wrapper. Attempts to do a O_CREAT|O_EXCL open of
  // filename. If successful, then writes message to the file, closes
  // it, and returns 1.  Otherwise returns 0.
  //
  // Portability note: The low-level command open() is posix, so should
  //   be OK on all unix variants. Windows provides an equivalent
  //   _open() command, but it's marked as deprecated. The recommended
  //   alternative is apparently _sopen_s().  Likewise write() ->
  //   _write() amd close() -> _close().  On Windows _open() is declared
  //   in io.h, and the flag values _O_WRONLY, _O_CREAT, and _O_EXCL in
  //   fcntl.h. An alternative to the OC_WINDOWS #if would be to use the
  //   Tcl C-library wrappers.
#if (OC_SYSTEM_TYPE != OC_WINDOWS)
  // POSIX
  int fd = open(filename.c_str(), O_WRONLY|O_CREAT|O_EXCL, 0666);
  if(fd>=0) { // Success
    std::ignore = write(fd,message.c_str(),message.size());
    close(fd);
    return 1;
  }
#else
  // Windows
  int fd = _open(filename.c_str(), _O_WRONLY|_O_CREAT|_O_EXCL, 0666);
  if(fd>=0) { // Success
    _write(fd,message.c_str(),static_cast<unsigned int>(message.size()));
    _close(fd);
    return 1;
  }
#endif // OS check
  return 0;
}


int
Oc_FileLock::GetFileModTime
(const std::string& filename,
 std::chrono::time_point<std::chrono::system_clock>& modtime)
{ // Portability wrapper around system stat() call.
  // Extracts the file modification time and set export modtime.
  // Returns 0 on success, 1 on error.
#if (OC_SYSTEM_TYPE != OC_WINDOWS)
  // POSIX
  struct stat statbuf;
  if(stat(filename.c_str(),&statbuf) != 0)  return 1; // Error
  time_t mtime = statbuf.st_mtime;
#else
  // Windows
  struct _stat statbuf;
  if(_stat(filename.c_str(),&statbuf) != 0) return 1; // Error
  time_t mtime = statbuf.st_mtime;
#endif // OS check

  modtime = std::chrono::system_clock::from_time_t(mtime);
  return 0;
}

int Oc_FileLock::AcquireLock
(const std::string& lockfile,   // Name of lock file
 int wait_time,  // Max time to wait for lock acquire (seconds)
 int stale_time, // Automatic removal of lock file older than this (seconds)
 std::string& lockmsg)  // Info/warning/error message re locking
{ // This is a C++ implementation of the Tcl routine Oc_LockFile AcquireLock
  // in oc/log.tcl.
  // Return is 1 on success, 0 on timeout.
  // Information detailing atypical processing, if any, is appended to the
  // lockmsg export.
  //
  // Special case: If wait_time<0 then this routine immediately returns
  // with value 0. This should probably not be treated as a failure.

  if(wait_time<0) return 0; // Locking disabled

  // Timing
  const std::chrono::time_point<std::chrono::system_clock> startclick
    = std::chrono::system_clock::now();
  std::chrono::time_point<std::chrono::system_clock> stopclick;
  std::chrono::time_point<std::chrono::system_clock> lockclick;
  std::chrono::time_point<std::chrono::system_clock> locklockclick;

  // Form lock file id message
  std::string locksrc = std::to_string(Oc_GetPid())
    + std::string("\n");

  // Try to acquire lock. repeat as necessary
  int result = 0;
  while(!(result = Oc_FileLock::ExclusiveOpen(lockfile,locksrc))) {
    // Lock request failed.
    stopclick = std::chrono::system_clock::now();

    // Check lockfile age. If stale, delete and retry lock.
    bool stale = false;
    if(GetFileModTime(lockfile,lockclick) == 0) {
      // Check age and delete if necessary
      auto lock_age = std::chrono::duration_cast<std::chrono::seconds>
      (stopclick - lockclick).count();  //seconds
      if(lock_age>stale_time) { // Stale lock
        stale = true;
        std::string locklock = ConstructLockName(lockfile);
        if(Oc_FileLock::ExclusiveOpen(locklock,locksrc)) {
          std::remove(lockfile.c_str());
          std::remove(locklock.c_str());
          if(lockmsg.length()>0 && lockmsg.back() != '\n') lockmsg += "\n";
          lockmsg += "Deleted stale lockfile: " + lockfile + "\n";
        } else {
          // Is locklock stale?
          if(GetFileModTime(locklock,locklockclick) == 0) {
            auto locklock_age
              = std::chrono::duration_cast<std::chrono::seconds>
              (stopclick - locklockclick).count();  //seconds
            if(locklock_age>stale_time) {
              // Stale locklock. Delete with prejudice.
              std::remove(locklock.c_str());
              if(lockmsg.length()>0 && lockmsg.back() != '\n') lockmsg += "\n";
              lockmsg += "Deleted stale locklockfile: " + locklock + "\n";
            }
          }
        }
      }
    }
    // Assume GetFileModTime failure means some other process
    // deleted lockfile between our ExclusiveOpen fail and
    // GetFileModTime call. In that case the lock is not stale
    // so leave stale == false.

    auto spent_time = std::chrono::duration_cast<std::chrono::seconds>
      (stopclick - startclick).count();  // seconds
    if(!stale && spent_time>wait_time) {
      std::string errmsg = "ERROR: Timeout trying to lock file \""
        + lockfile + "\" from host " + Oc_GetHostName()
        + ", pid=" + std::to_string(Oc_GetPid());
      std::cerr << errmsg << std::endl;
      if(lockmsg.length()>0 && lockmsg.back() != '\n') lockmsg += "\n";
      lockmsg += errmsg + "\n";
      break; // Failure: Timeout
    }

    // Otherwise, pause and retry
    int sleep_time = min_retry_ms
      + int(floor(Oc_UnifRand()*(max_retry_ms - min_retry_ms)+0.5));
    std::this_thread::sleep_for(std::chrono::milliseconds(sleep_time));
  }

  return result;
}

/* C-level file locking end.                                            */
/************************************************************************/


/*
 * Return msg, truncated to have at most maxLines lines.
 * Don't write past (msg + bufLength).
 */
static char *
TruncateMessage(char* msg, int maxLines, int bufLength)
{
    const char *tag = "(message truncated)";
    char* p = msg;
    char* limit = msg + bufLength - strlen(tag) - 1;
    int numLines = 0;
    while ((p < limit) && (numLines < maxLines) && (*p != '\0')) {
        if (*p == '\n') {
            numLines++;
        }
        p++;
    }
    if (*p != '\0') {
        strcpy(p, tag);
    }
    return msg;
}

/*
 * Copies  msg into buf, truncating and adding "..." if msg
 * is longer than bufsize.  Note that bufsize must be at
 * least 5, so there is room for content plus ellipsis
 * plus trailing null.  This routine guarantees a trailing
 * null.
 */
void
Oc_EllipsizeMessage(char* buf,OC_INDEX bufsize,const char* msg)
{
  if(bufsize<5) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"","Oc_EllipsizeMessage",1024,
                          "Import bufsize must not be smaller than 5."));
  }
  buf[bufsize-1] = '\0';
  strncpy(buf,msg,size_t(bufsize));
  if(buf[bufsize-1]!='\0') { // Overflow
    strcpy(buf+bufsize-4,"...");
  }
}

static std::mutex panicHeader_mutex;
static Oc_AutoBuf panicHeader = "";

static const char *
GetPanicHeader()
{
  std::lock_guard<std::mutex> panic_lock(panicHeader_mutex);
  return panicHeader.GetStr();
}

void
Oc_SetPanicHeader(const char* header)
{
  std::lock_guard<std::mutex> panic_lock(panicHeader_mutex);
  panicHeader.Dup(header);
}

int
Oc_SetPanicHeaderCmd(ClientData, Tcl_Interp *interp, int argc,
                     const char **argv)
{
    Tcl_ResetResult(interp);
    if (argc != 2) {
        Tcl_AppendResult(interp, argv[0], " must be called with"
            " 1 argument: message", (char *) NULL);
        return TCL_ERROR;
    }
    Oc_SetPanicHeader(argv[1]);
    return TCL_OK;
}

// Wrappers around snprintf and vsnprintf that throw an exception if
// buffer is too short.
// Q: Am I the only one who is concerned that the return type for
// snprintf and vsnprint, "int", is potentially more narrow than import
// size of type "size_t"?  Not to mention signed versus unsigned?
OC_INDEX
Oc_Vsnprintf(char *str, size_t n, const char *format, va_list ap)
{
  int result = vsnprintf(str,n,format,ap);
  if(result<0 || static_cast<size_t>(result)>=n) {
    // Some error occurred --- probably output truncation, but
    // differences in library support make it difficult to be certain.
    if(str==NULL) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,"","Oc_Vsnprintf",1024,
                            "Error in Oc_Vsnprintf; buffer pointer is NULL."));
    }
    if(format==NULL) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,"","Oc_Vsnprintf",1024,
                            "Error in Oc_Vsnprintf; format pointer is NULL."));
    }
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"","Oc_Vsnprintf",1024,
                 "Error in Oc_Vsnprintf; probably buffer overflow."));
  }
  return static_cast<OC_INDEX>(result);
}

OC_INDEX
Oc_Snprintf(char *str, size_t n, const char *format, ...)
{
  va_list arg_ptr;
  va_start(arg_ptr,format);
  OC_INDEX len = Oc_Vsnprintf(str,n,format,arg_ptr);
  va_end(arg_ptr);
  return len;
}

static void
CustomPanic(char *format,...)
{
  constexpr int bufsize = 4096; // Good size? -- must be at least long
                            // enough for panicHeader plus the buffer
                            // overflow message. Really long error
                            // stacks might still overflow this.
                            // Consider printing truncated message even
                            // if buffer overflows.
  char buf[bufsize];

  va_list arg_ptr;
  va_start(arg_ptr,format);

  strncpy(buf,GetPanicHeader(),bufsize-1);
  buf[bufsize-1] = '\0'; // Safety
  Oc_Vsnprintf(buf + strlen(buf), sizeof(buf) - strlen(buf), format, arg_ptr);
  va_end(arg_ptr);

#if (OC_SYSTEM_TYPE==OC_WINDOWS)
    WindowsMessageBox(TruncateMessage(buf,40,sizeof(buf)));
    ExitProcess(1);
#else
    fputs(TruncateMessage(buf,40,sizeof(buf)),stderr);
    fputs("\n",stderr);
    fflush(stderr);
    abort();
#endif
}

void
Oc_InitPanic(const char *nameOfExecutable)
{
    char buf[4096];
    Oc_Snprintf(buf, sizeof(buf), "<%lu> %s %s panic:\n",
	    (unsigned long) Oc_GetPid(), nameOfExecutable, OC_VERSION);
    Oc_SetPanicHeader(buf);
    Tcl_SetPanicProc((Tcl_PanicProc *)CustomPanic);
}


// Code to convert an array of bytes into a null-terminated
// string of ASCII hex digits; each byte is converted into
// two hex characters, with a null byte appended to the end.
// Import len is the length of the byte array.
//   This routine may be useful for debugging operations.
void
Oc_BytesToAscii(const unsigned char *bytes,OC_INDEX len,Oc_AutoBuf& result)
{
  assert(len>=0);
  result.SetLength(2*size_t(len));
  char* outbuf = result.GetStr();
  for(OC_INDEX i=0;i<len;++i) {
    snprintf(outbuf,len-2*i,"%02X",bytes[i]);
    outbuf += 2;
  }
  *outbuf = '\0';
}

void
Oc_ErrorWrite(const char *format, ...) {
    char buf[4096];
    Tcl_DString cmd;
    Tcl_Interp *interp = Oc_GlobalInterpreter();
    Tcl_InterpState saved;
    va_list arg_ptr;
    va_start(arg_ptr,format);

    Oc_Vsnprintf(buf, sizeof(buf), format, arg_ptr);
    va_end(arg_ptr);

    Tcl_DStringInit(&cmd);
    Tcl_DStringAppend(&cmd, "puts -nonewline stderr", -1);
    saved = Tcl_SaveInterpState(interp, TCL_OK);
    Tcl_DStringAppendElement(&cmd, buf);
    if (Tcl_Eval(interp, Tcl_DStringValue(&cmd))
	    == TCL_ERROR) {
	if (Tcl_Write(Tcl_GetStdChannel(TCL_STDERR), buf, -1)
	    != int(strlen(buf))) {
	    fprintf(stderr,"%s",buf);
	}
    }
    Tcl_RestoreInterpState(interp, saved);
    Tcl_DStringFree(&cmd);
}


// Oc_LogSupport
std::string Oc_LogSupport::log_prefix;
std::mutex Oc_LogSupport::log_mutex;
void Oc_LogSupport::InitPrefix(const std::string& prefix)
{
  std::lock_guard<std::mutex> lck(log_mutex);
  log_prefix = prefix;
}

std::string
Oc_LogSupport::GetTimeStamp()
{
  using std::chrono::system_clock;
  using std::chrono::time_point;
  using std::chrono::duration_cast;

  const time_point<system_clock> current_time = system_clock::now();
  std::chrono::seconds sec =
    duration_cast<std::chrono::seconds>(current_time.time_since_epoch());
  std::chrono::milliseconds ms =
    duration_cast<std::chrono::milliseconds>(current_time.time_since_epoch())
    - duration_cast<std::chrono::milliseconds>(sec);
  // ms is the overhang time in milliseconds

  char tfmt[32];
  Oc_Snprintf(tfmt,sizeof(tfmt),"%%H:%%M:%%S.%03d %%Y-%%m-%%d",
              static_cast<int>(ms.count()));

  std::time_t ct = system_clock::to_time_t(current_time);
  char tbuf[32];
  std::strftime(tbuf,sizeof(tbuf),tfmt,localtime(&ct));

  return std::string(tbuf);
}

std::string
Oc_LogSupport::GetLogMark()
{
  std::lock_guard<std::mutex> lck(log_mutex); // Protect log_prefix
  std::string mark = std::string("[")
    + log_prefix +  std::string(" ")
    + GetTimeStamp() + std::string("] ");
  return mark;
}

int
Oc_LogSupportInitPrefixCmd
(ClientData, Tcl_Interp *interp,
 int argc,const char **argv)
{
    Tcl_ResetResult(interp);
    if (argc != 2) {
        Tcl_AppendResult(interp, argv[0], " must be called with"
            " 1 argument: message", (char *) NULL);
        return TCL_ERROR;
    }
    Oc_LogSupport::InitPrefix(std::string(argv[1]));
    return TCL_OK;
}

int
Oc_LogSupportGetLogMarkCmd
(ClientData, Tcl_Interp *interp,
 int argc,const char **argv)
{
    Tcl_ResetResult(interp);
    if (argc != 1) {
        Tcl_AppendResult(interp, argv[0], " must be called with"
            " no arguments", (char *) NULL);
        return TCL_ERROR;
    }
    std::string mark = Oc_LogSupport::GetLogMark();
    Tcl_AppendResult(interp,mark.c_str(),(char *)NULL);
    return TCL_OK;
}

////////////////////////////////////////////////////////////////////////
// Oc_Report logging routines. Not called Oc_Log to prevent confusion
// with the OOMMF Oc_Log Tcl (Oc_Class) class.
//   This class is based in part on public domain code by Thomas Guest,
// 2009-05-13:
//    https://wordaligned.org/articles/cpp-streambufs
namespace Oc_Report {
  class TeeBuffer: public std::streambuf {
    // Note: This class is not designed thread safe. Be careful!
  public:
    // streambuf which copies output to std::clog and a list of files.
    TeeBuffer()
      : copy_to_clog(true), default_lock_wait(10), lock_stale(60) {}

    ~TeeBuffer() {
      FlushFileBuffer();  // Safety flush
      // On normal exit client code should have ensured
      // that buffer was already empty.
    }

    bool CopyToClog(bool status) {
      bool old_status = copy_to_clog;
      copy_to_clog = status;
      return old_status;
    }

    void FlushFileBuffer();

    void ClearFileList() {
      FlushFileBuffer();
      log_files.clear();
    }

    void AddFile(const std::string& filename) {
#if 0  // TEST
      std::cerr << "+++ File " << filename;
      if(Oc_IsFileWritable(filename)) {
          std::cerr << " is writable +++" << std::endl;
      } else {
        std::cerr << " is NOT writable +++" << std::endl;
      }

      std::string xdirname;
      if(Oc_GetDirName(filename,xdirname)) {
        std::cerr << "+++ Parent directory of " << filename
                  << " is " << xdirname;
        if(Oc_IsFileWritable(xdirname)) {
          std::cerr << "; It is writable +++" << std::endl;
        } else {
          std::cerr << "; It is NOT writable +++" << std::endl;
        }
      }
#endif // TEST

      FlushFileBuffer();
      int wait_time = default_lock_wait;
      std::string dirname;
      if(Oc_GetDirName(filename,dirname)) {
        if(!Oc_IsFileWritable(dirname)) {
          wait_time = -1; // Disable file locking
          std::cerr << "WARNING: Log file lock directory "
                    << dirname << " is not writable;"
                    << " log file locking disabled." << std::endl;
        }
      }
      log_files.push_back(LogFile(filename,wait_time));
    }

    void SetLockControls(int import_wait,int import_stale) {
      default_lock_wait = import_wait;
      lock_stale = import_stale;
    }

    void GetLockControls(int& wait,int& stale) {
      wait = default_lock_wait;
      stale = lock_stale;
    }

  private:
    // TeeBuffer has no buffer. So every character "overflows"
    // and can be put directly into the teed buffers.
    bool copy_to_clog;

    struct LogFile {
      std::string name;
      int lock_wait;  // Set to -1 to disable locking
      LogFile() = delete;
      LogFile(const std::string& filename,int wait_time)
        : name(filename), lock_wait(wait_time) {}
    };
    std::vector<LogFile> log_files;

    int default_lock_wait;  // Default max seconds to wait for lock
    int lock_stale; // Max lock file age before automatic removal.
    /// Currently same for all files, but this could be managed
    /// on a per-file basis by expanding the LogFile struct.

    std::string file_output_buffer;

    virtual int overflow(int c) {
      if (c == EOF) return !EOF;
      bool eofcheck = false;
      if(copy_to_clog) {
        if(std::clog.rdbuf()->sputc(static_cast<char>(c)) == EOF) {
          eofcheck = true;
        }
      }
      if(log_files.size()>0) file_output_buffer += static_cast<char>(c);
      return (eofcheck ? EOF : c);
    }

    // Sync all buffers. Should this call FlushFileBuffer()?
    virtual int sync() {
      bool synccheck = true;
      if(copy_to_clog) {
        if(std::clog.rdbuf()->pubsync() != 0) synccheck = false;
      }
      return (synccheck ? 0 : -1);
    }
  };

  void TeeBuffer::FlushFileBuffer() {
    if(file_output_buffer.size()>0) {
#if 1
      // Lock/write/unlock in parallel, so in particular lock wait time
      // can overlap.
      std::vector<std::future<void>> futures;
      for(auto it=log_files.begin();it!=log_files.end();++it) {
        futures.emplace_back(std::async(std::launch::async,
          [this](const LogFile& file) {
            const std::string& filename = file.name;
            const int lock_wait = file.lock_wait;
            std::string writebuf = file_output_buffer;
            std::string lockfile = Oc_FileLock::ConstructLockName(filename);
            int have_lock
              = Oc_FileLock::AcquireLock(lockfile,lock_wait,lock_stale,writebuf);
            if(writebuf.back() != '\n') writebuf += "\n";
            // Note: Attempts at retaining an open file pointer across locking
            //   resulted in corrupted output under heavy testing, so just open,
            //   write and close on each message.
            FILE* fptr = fopen(filename.c_str(),"ab");
            fwrite(writebuf.c_str(),1,writebuf.length(),fptr);
            fclose(fptr);
            if(have_lock) Oc_FileLock::ReleaseLock(lockfile);
          }, *it));
      }
      for (auto &future : futures) {
        future.get(); // Wait for all tasks to complete
      }
#else
      // Sequential lock/write/unlock
      for(auto it=log_files.begin();it!=log_files.end();++it) {
        // Ideally, buffer lock/write/release would be done asynchronously!
        const std::string& filename = it->name;
        const int lock_wait = it->lock_wait;
        std::string writebuf = file_output_buffer;
        std::string lockfile = Oc_FileLock::ConstructLockName(filename);
        int have_lock
          = Oc_FileLock::AcquireLock(lockfile,lock_wait,lock_stale,writebuf);
        if(writebuf.back() != '\n') writebuf += "\n";
        // Note: Attempts at retaining an open file pointer across locking
        //   resulted in corrupted output under heavy testing, so just open,
        //   write and close on each message.
        FILE* fptr = fopen(filename.c_str(),"a");
        fwrite(writebuf.c_str(),1,writebuf.length(),fptr);
        fclose(fptr);
        if(have_lock) Oc_FileLock::ReleaseLock(lockfile);
      }
#endif // Parallel/sequential lock/write/unlock

      file_output_buffer.clear();
    }
  }

  TeeStream::TeeStream(TeeBuffer* buf) : std::ostream(buf), tbuf(buf) {}

  void TeeStream::ClearFileList() {
    tbuf->ClearFileList();
  }

  void TeeStream::AddFile(const std::string& filename) {
    tbuf->AddFile(filename);
  }
  void TeeStream::FlushFileBuffer() {
    tbuf->FlushFileBuffer();
  }
  bool TeeStream::CopyToClog(bool status) {
    return tbuf->CopyToClog(status);
  }
  void TeeStream::SetLockControls(int wait_time,int stale_time) {
    tbuf->SetLockControls(wait_time,stale_time);
  }
  void TeeStream::GetLockControls(int& wait_time,int& stale_time) {
    tbuf->GetLockControls(wait_time,stale_time);
  }

  // Instances
  TeeBuffer teebuf; // teebuf should be accessed only by Oc_Report::Log
  TeeStream Log(&teebuf); // Primary external access point
} // namespace Oc_Report


// Tcl interfaces to Oc_Report::Log routines.  This allows the log file
// to be registered and controlled from Tcl code.
int Oc_ReportClearLogFileList
(ClientData, Tcl_Interp *interp,
 int argc,const char **argv)
{
    Tcl_ResetResult(interp);
    if (argc != 1) {
        Tcl_AppendResult(interp, argv[0], " must be called with"
            " no arguments", nullptr);
        return TCL_ERROR;
    }
    try {
      Oc_Report::Log.ClearFileList();
    } catch(const Oc_Exception& err) {
      Oc_AutoBuf msg;
      Tcl_AppendResult(interp,err.ConstructMessage(msg),nullptr);
      return TCL_ERROR;
    }
    return TCL_OK;
}
int Oc_ReportAddLogFile
(ClientData, Tcl_Interp *interp,
 int argc,const char **argv)
{
    Tcl_ResetResult(interp);
    if (argc != 2) {
        Tcl_AppendResult(interp, argv[0], " must be called with"
            " 1 argument: message", nullptr);
        return TCL_ERROR;
    }
    try {
      Oc_Report::Log.AddFile(std::string(argv[1]));
    } catch(const Oc_Exception& err) {
      Oc_AutoBuf msg;
      Tcl_AppendResult(interp,err.ConstructMessage(msg),nullptr);
      return TCL_ERROR;
    }
    return TCL_OK;
}
int Oc_ReportCopyToClog
(ClientData, Tcl_Interp *interp,
 int argc,const char **argv)
{
    Tcl_ResetResult(interp);
    if (argc != 2) {
        Tcl_AppendResult(interp, argv[0], " must be called with"
            " 1 argument: status", nullptr);
        return TCL_ERROR;
    }
    bool old_status;
    try {
      old_status = Oc_Report::Log.CopyToClog(std::stoi(argv[1]));
    } catch(const Oc_Exception& err) {
      Oc_AutoBuf msg;
      Tcl_AppendResult(interp,err.ConstructMessage(msg),nullptr);
      return TCL_ERROR;
    }
    const char* value = "0";
    if(old_status) value = "1";
    Tcl_AppendResult(interp,value,nullptr);
    return TCL_OK;
}
int Oc_SetLogLockControls
(ClientData, Tcl_Interp *interp,
 int argc,const char **argv)
{  // Set C-level log locking control times
    Tcl_ResetResult(interp);
    if (argc != 3) {
        Tcl_AppendResult(interp, argv[0], " must be called with"
            " 2 arguments: wait_time, stale_time",nullptr);
        return TCL_ERROR;
    }
    int wait_time, stale_time;
    std::string param_errors;
    if (Tcl_GetInt(interp, argv[1], &wait_time) != TCL_OK) {
      param_errors += "\narg wait_time is not an integer";
    }
    if (Tcl_GetInt(interp, argv[2], &stale_time) != TCL_OK) {
      param_errors += "\narg stale_time is not an integer";
    }
    if(param_errors.length()>0) {
      Tcl_AppendResult(interp, argv[0], " call error:",
                       param_errors.c_str(),nullptr);
      return TCL_ERROR;
    }
    Oc_Report::Log.SetLockControls(wait_time,stale_time);
    return TCL_OK;
}
int Oc_GetLogLockControls
(ClientData, Tcl_Interp *interp,
 int argc,const char **argv)
{  // Retrieve C-level log locking control times
    Tcl_ResetResult(interp);
    if (argc != 1) {
        Tcl_AppendResult(interp, argv[0], " must be called with"
            " no arguments",nullptr);
        return TCL_ERROR;
    }
    int wait_time, stale_time;
    Oc_Report::Log.GetLockControls(wait_time,stale_time);
    Tcl_AppendResult(interp,std::to_string(wait_time).c_str(),
                     " ",   std::to_string(stale_time).c_str(),
                     nullptr);
    return TCL_OK;
}

// Oc_Report logging class.
////////////////////////////////////////////////////////////////////////
