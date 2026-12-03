/* File: crc.cc
 *
 * Table-based 32-bit crc calculator.
 *
 * NOTICE: Please see the file ../../LICENSE
 *
 * Last modified on: $Date: 2016/02/12 06:11:05 $
 * Last modified by: $Author: donahue $
 */

#include <cstdio>
#include <cstring>

#include <iomanip>
#include <string>
#include <sstream>

#include "crc.h"

/* End includes */     

class NbCRCLookupTable {
private:
  // The CRC-32 polynomial is 0x04C11DB7.  The algorithm below is a
  // "reversed" algorithm, so we need to bit-reverse this polynomial.
  static constexpr OC_UINT4m POLY        = 0xEDB88320;
  static constexpr unsigned int TABLE_SIZE = 256;
  OC_UINT4m lookup[TABLE_SIZE];
public:
  static constexpr OC_UINT4m START_VALUE = 0xFFFFFFFF;
  static constexpr OC_UINT4m END_FLIP    = 0xFFFFFFFF;
  NbCRCLookupTable() { // Constructor
    for(OC_UINT4m i=0;i<TABLE_SIZE;++i) {
      OC_UINT4m r = i;
      for(int j=0;j<8;++j) {
        if (r & 0x01) {
          r >>= 1;  r ^= POLY;
        } else {
          r >>= 1;
        }
      }
      lookup[i] = r;
    }
  }
  inline OC_UINT4m operator[](int i) const { return lookup[i]; }
};

static NbCRCLookupTable crctable;  // Static initialized

OC_UINT4m Nb_ComputeCRC(OC_UINDEX size,const unsigned char* bytebuf)
{
  OC_UINT4m r = NbCRCLookupTable::START_VALUE;
  for(OC_UINDEX i=0;i<size;++i) {
    r = crctable[(r&0xFF)^bytebuf[i]] ^ (r>>8);
  }
  r ^= NbCRCLookupTable::END_FLIP;
  return r;
}

std::string Nb_ComputeCrcStr(const std::string& str)
{ // Returns CRC as a hex string
  OC_INT4m crc = Nb_ComputeCRC(str.size(),
                   reinterpret_cast<const unsigned char*>(str.data()));
  std::ostringstream ss;
  ss << "0x"
     << std::setfill ('0') << std::setw(8)
     << std::hex << crc;
  return ss.str();
}

#if OC_HAS_INT8 && OC_INDEX_WIDTH<8
// Big file support.  On 32-bit machines, OC_UINDEX will only span 4
// GB, but Nb_ComputeCRC only works with a small chunk of the file at
// a time, so in principle can handle larger files.  Using an 8-byte
// int for byte count allows for this.

typedef OC_UINT8m NB_CRCFCNTYPE;

// Wrapper for small index compatibility.  WARNING: MAY OVERFLOW!
OC_UINT4m Nb_ComputeCRC(Tcl_Channel chan,OC_UINDEX* bytes_read) {
  OC_UINT8m bigbytes;
  OC_UINDEX smallbytes;

  OC_UINT4m val = Nb_ComputeCRC(chan,&bigbytes);
  if(bytes_read==nullptr) return val;

  smallbytes = static_cast<OC_UINDEX>(bigbytes);
  if(static_cast<OC_UINT8m>(smallbytes)!=bigbytes) {
    *bytes_read = static_cast<OC_UINDEX>(-1);  // OVERFLOW
  } else {
    *bytes_read = smallbytes;
  }
  return val;
}

// printf output support (using C99 hack)
#ifndef PRIu64
#if OC_SYSTEM_TYPE == OC_WINDOWS
# define PRIu64 "I64u"
#else
# define PRIu64 "llu"
#endif
#endif

#else

typedef OC_UINDEX NB_CRCFCNTYPE;

#endif

OC_UINT4m Nb_ComputeCRC(Tcl_Channel chan,NB_CRCFCNTYPE* bytes_read)
{
  const int READSIZE = 1024*32;
  Tcl_Size count;
  NB_CRCFCNTYPE total_count = 0;
  OC_UINT4m r = NbCRCLookupTable::START_VALUE;

  Tcl_Obj* obj = Tcl_NewObj();
  Tcl_IncrRefCount(obj);
  const unsigned char* buf = nullptr;

  do {

    count = Tcl_ReadChars(chan,obj,READSIZE,0);

    if(count<0) { // Error
      if(bytes_read!=nullptr) *bytes_read = static_cast<NB_CRCFCNTYPE>(-1);
      Tcl_DecrRefCount(obj);
      obj = nullptr; // Safety
      return 0;
    }

    buf = Tcl_GetByteArrayFromObj(obj,&count);

    total_count += static_cast<NB_CRCFCNTYPE>(count);
    for(int i=0;i<count;++i) {
      r = crctable[(r&0xFF)^buf[i]] ^ (r>>8);
    }
  } while(count==READSIZE);
  r ^= NbCRCLookupTable::END_FLIP;

  if(bytes_read!=nullptr) *bytes_read = total_count;

  Tcl_DecrRefCount(obj);
  obj = nullptr; // Safety

  return r;
}

// Tcl wrappers
int NbComputeCRCBufferCmd(ClientData,Tcl_Interp *interp,
			  int argc,const char** argv)
{
  char msg[1024];
  Tcl_ResetResult(interp);
  if(argc!=2) {
    Oc_Snprintf(msg,sizeof(msg),
		"Nb_ComputeCRCBuffer must be called with 1 argument,"
		" varname (%d arguments passed)",argc-1);
    Tcl_AppendResult(interp,msg,nullptr);
    return TCL_ERROR;
  }

  const char* crcbuf = Tcl_GetVar(interp,argv[1],TCL_LEAVE_ERR_MSG);
  if(crcbuf==nullptr) return TCL_ERROR;

  OC_UINDEX crcbufsize = static_cast<OC_UINDEX>(strlen(crcbuf));
  OC_UINT4m crc = Nb_ComputeCRC(crcbufsize,(const unsigned char*)crcbuf);

  Oc_Snprintf(msg,sizeof(msg),"0x%08lX %lu",
	      static_cast<unsigned long>(crc),
	      static_cast<unsigned long>(crcbufsize));
  Tcl_AppendResult(interp,msg,nullptr);
  return TCL_OK;
}

int NbComputeCRCChannelCmd(ClientData,Tcl_Interp *interp,
			int argc,const char** argv)
{
  char msg[1024];
  Tcl_ResetResult(interp);
  if(argc!=2) {
    Oc_Snprintf(msg,sizeof(msg),
		"Nb_ComputeCRCChannel must be called with 1 argument,"
		" channel (%d arguments passed)",argc-1);
    Tcl_AppendResult(interp,msg,nullptr);
    return TCL_ERROR;
  }

  int mode;
  Tcl_Channel chan = Tcl_GetChannel(interp,argv[1],&mode);
  if(!(mode & TCL_READABLE)) {
    Oc_Snprintf(msg,sizeof(msg),"Channel not opened for reading");
    Tcl_AppendResult(interp,msg,nullptr);
    return TCL_ERROR;
  }

  NB_CRCFCNTYPE bytes_read;
  OC_UINT4m crc = Nb_ComputeCRC(chan,&bytes_read);

  if(bytes_read == static_cast<NB_CRCFCNTYPE>(-1)) {
    // Error
    Tcl_AppendResult(interp,Tcl_PosixError(interp),nullptr);
    return TCL_ERROR;
  }

#if OC_HAS_INT8 && OC_INDEX_WIDTH<8
  // Special handling for big files
  Oc_Snprintf(msg,sizeof(msg),"0x%08lX %" PRIu64,
	      static_cast<unsigned long>(crc),bytes_read);
# else
  Oc_Snprintf(msg,sizeof(msg),"0x%08lX %lu",
	      static_cast<unsigned long>(crc),
	      static_cast<unsigned long>(bytes_read));
#endif
  Tcl_AppendResult(interp,msg,nullptr);
  return TCL_OK;
}
