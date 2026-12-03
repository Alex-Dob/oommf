/* FILE: vecfile.cc                 -*-Mode: c++-*-
 *
 * Main source file for vector field file I/O.
 *
 * Last modified on: $Date: 2016/03/18 23:14:41 $
 * Last modified by: $Author: donahue $
 */

#include <cassert>
#include <cctype>
#include <climits>
#include <cstddef>
#include <cstdio>
#include <cstring>

#include <fstream>
#include <iterator>
#include <iomanip>
#include <iostream>
#include <memory>
#include <regex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "oc.h"
#include "nb.h"

#include "fileio.h"  // Obsoleted *.vio input
#include "vecfile.h"

/* End includes */     // This is an optional directive to build.tcl,
                       // that excludes the remainder of the file from
                       // '#include ".*"' dependency building

///////////////////////////////////////////////////////////////////////////
// Vf_FileInputID Class

const ClassDoc Vf_FileInputID::class_doc("Vf_FileInputID",
              "Michael J. Donahue (michael.donahue@nist.gov)",
              "1.0.0","18-Mar-1997");


Vf_FileInputID::Vf_FileInputID(const char *new_filetype,
                               OC_BOOL (*newpIsType)(const char *,FILE *,
                                                  Tcl_Channel,const char *),
                               Vf_FileInput* (*newpMakeNew)(const char *,
                                                            FILE *,
                                                            Tcl_Channel,
                                                            const char *),
                               OC_BOOL (*pRegister)(const Vf_FileInputID &))
  : filetype(new_filetype)
{
#define MEMBERNAME "Vf_FileInputID"
  pIsType=newpIsType;
  pMakeNew=newpMakeNew;
  if(pRegister!=nullptr)  (*pRegister)(*this);
#undef MEMBERNAME
}

void Vf_FileInputID::Dup(const Vf_FileInputID &rhs)
{ // Assignment operator
#define MEMBERNAME "Dup"
  filetype=rhs.filetype;
  pIsType=rhs.pIsType;
  pMakeNew=rhs.pMakeNew;
#undef MEMBERNAME
}

Vf_FileInputID& Vf_FileInputID::operator=(
                           const Vf_FileInputID &rhs)
{ // Assignment operator
  Dup(rhs);
  return *this;
}

Vf_FileInputID::Vf_FileInputID
(const Vf_FileInputID& copyobj) // Copy constructor
{
  Dup(copyobj);
}

Vf_FileInputID::Vf_FileInputID()
{ // Default constructor; Needed by Nb_List<T>
#define MEMBERNAME "Vf_FileInputID()"
  pIsType=nullptr;
  pMakeNew=nullptr;
#undef MEMBERNAME
}

// Dummy constructor taking const char*.  This is wanted by
// compilers (e.g., gcc) that try to instantiate all template
// member functions regardless of whether or not they are
// ever called.  (The template in question is Nb_List<T>.)
Vf_FileInputID::Vf_FileInputID(const char*)
{
#define MEMBERNAME "Vf_FileInputID(const char*)"
  throw(Oc_Exception(-1,STDDOC,"Illegal constructor call."));
#undef MEMBERNAME
}


Vf_FileInputID::~Vf_FileInputID()
{ // Dummy function for now
#define MEMBERNAME "~Vf_FileInputID"
#undef MEMBERNAME
}

#ifdef __GNUC__
// gcc wants explicit instantiation.
template class Nb_List<Vf_FileInputID>;
#endif // __GNUC__

///////////////////////////////////////////////////////////////////////////
// Vf_FileInput Class

const ClassDoc Vf_FileInput::class_doc("Vf_FileInput",
              "Michael J. Donahue (michael.donahue@nist.gov)",
              "1.0.0","17-Mar-1997");

Nb_List<Vf_FileInputID> Vf_FileInput::child_list;

Vf_FileInput::Vf_FileInput(const char *input_filename,
                           FILE *new_infile,
                           Tcl_Channel new_channel,
                           const char *new_channelName)
  : filename(input_filename),infile(new_infile),
    channel(new_channel),channelName(new_channelName)
{
#define MEMBERNAME "Vf_FileInput"
#undef MEMBERNAME
}

Vf_FileInput::~Vf_FileInput()
{
#define MEMBERNAME "~Vf_FileInput"
  if(infile!=nullptr)  fclose(infile);
  Tcl_Interp* interp=Oc_GlobalInterpreter();
  if(channel!=nullptr && interp!=nullptr) {
    Tcl_InterpState saved = Tcl_SaveInterpState(interp, TCL_OK);
    Tcl_UnregisterChannel(interp, channel);
    Tcl_RestoreInterpState(interp, saved);
  // NOTE: "channel" should be registered with the global Tcl
  // interpreter, and should therefore be automatically
  // closed when "unregistered."
  }
#undef MEMBERNAME
}

// All children classes of VFFI should register themselves with
// RegisterChild so that they can be called as necessary from
// NewReader().
OC_BOOL Vf_FileInput::RegisterChild(const Vf_FileInputID &id)
{
#define MEMBERNAME "RegisterChild"
  Vf_FileInputID *id_ptr;
  // Check for repeats
  for(id_ptr=child_list.GetFirst(); id_ptr!=nullptr;
      id_ptr=child_list.GetNext()) {
    if(StringCompare(id.filetype,id_ptr->filetype)==0)
      throw(Oc_Exception(-1,STDDOC,"Type %s already registered",
                         (const char*)id_ptr->filetype));
  }
  child_list.Append(id);
  return 0;
#undef MEMBERNAME
}


// Clients should call NewReader() to get a VFFI instance.  The
// client is responsible for destroying (via delete) the returned
// object, i.e., treat this as a "new" operator.
Vf_FileInput *Vf_FileInput::NewReader(const char *new_file,
                                      Nb_DString* errmsg)
{
#define MEMBERNAME "NewReader"
  // Open to both a FILE* and a Tcl_Channel
  FILE *fptr=Nb_FOpen(new_file,"rb");
  if(fptr==nullptr) {
    if(errmsg==nullptr) {
      ClassMessage(STDDOC,"Unable to open file \"%s\" for reading",new_file);
    } else {
      *errmsg = "Unable to open file \"";
      *errmsg += new_file;
      *errmsg += "\" for reading";
    }
    return nullptr;
  }
  Tcl_Interp* interp=Oc_GlobalInterpreter();
  if(interp==nullptr) {
    throw(Oc_Exception(-1,STDDOC,"Tcl interpretor not initialized"));
  }
  Tcl_InterpState saved = Tcl_SaveInterpState(interp, TCL_OK);
  char *tmpbuf=new char[strlen(new_file)+16];
  strcpy(tmpbuf,new_file);
  Tcl_Channel mychannel=Tcl_OpenFileChannel(interp,tmpbuf, "r",0);
  delete[] tmpbuf;
  if(mychannel==nullptr) {
    if(errmsg==nullptr) {
      ClassMessage(STDDOC,"Unable to open file \"%s\" for Tcl reading",
                   new_file);
    } else {
      *errmsg = "Unable to open file \"";
      *errmsg += new_file;
      *errmsg += "\" for Tcl reading";
    }
    Tcl_RestoreInterpState(interp, saved);
    fclose(fptr);
    return nullptr;
  }
  // Note: I had intended to just associate "mychannel" with the input
  // stream "fptr" via a call to Tcl_MakeFileChannel, but I ran into
  // several problems: 1) there appear likely to be portability
  // difficulties between Unix and Windows, 2) the Tcl_MakeFileChannel
  // interface is different in Tcl 8.0 than in 7.x (though this can be
  // handled with a simple #ifdef), 3) Tcl closes the file itself when
  // the file is "unregistered", but Tcl_MakeFileChannel takes a file
  // descriptor, *not* a FILE* stream pointer, so I don't know if the
  // stream gets properly closed (and "fclose"-ing a file more than once
  // has undefined behavior, and in particular crashes on Linux/Axp, and
  // 4) the file descriptor, fileno(fptr), is passed as type ClientData,
  // which is a void*, so you need a call like
  //
  //  int handle=fileno(fptr);
  //  Tcl_Channel mychannel=Tcl_MakeFileChannel((void *)handle,nullptr,
  //                                            TCL_READABLE);
  //
  // (_not_ ...((void *)(&handle)).  This causes the "int handle" to be
  // converted to a void*, which then gets converted back to an int on the
  // other end.  I'm a little skittish about doing this on a machines where
  // void* and int are different sizes.
  //   So, I decided it is probably safer to just open the fool file twice.
  // -mjd, 30-Aug-1997.

  Tcl_RegisterChannel(interp, mychannel);
  Tcl_RestoreInterpState(interp, saved);
  const char *mychannelName=Tcl_GetChannelName(mychannel);

  // Check that this is not an empty file (special case)
  char empty_check;
  if(Tcl_Read(mychannel,&empty_check,1) != 1) {
    if(errmsg==nullptr) {
      ClassMessage(STDDOC,"File \"%s\" is empty or unreadable",new_file);
    } else {
      *errmsg = "File \"";
      *errmsg += new_file;
      *errmsg += "\" is empty or unreadable";
    }
    if(fptr!=nullptr)      fclose(fptr);
    if(mychannel!=nullptr) Tcl_UnregisterChannel(interp, mychannel);
    return nullptr;
  }

  // Determine file type
  Vf_FileInputID *id_ptr;
  try {
    for(id_ptr=child_list.GetFirst(); id_ptr!=nullptr;
        id_ptr=child_list.GetNext()) {
      rewind(fptr);  Tcl_Seek(mychannel,0,SEEK_SET);  // Rewind both streams
      if((id_ptr->pIsType)(new_file,fptr,mychannel,mychannelName)) break;
    }
  } catch(...) {
    id_ptr = nullptr;
  }

  if(id_ptr==nullptr) {
    if(errmsg==nullptr) {
      ClassMessage(STDDOC,"File \"%s\" is of unknown type",new_file);
    } else {
      *errmsg = "File \"";
      *errmsg += new_file;
      *errmsg += "\" is of unknown type";
    }
    if(fptr!=nullptr)      fclose(fptr);
    if(mychannel!=nullptr) Tcl_UnregisterChannel(interp, mychannel);
    return nullptr;
  }

  rewind(fptr);  Tcl_Seek(mychannel,0,SEEK_SET);  // Rewind both streams

  return (id_ptr->pMakeNew)(new_file,fptr,mychannel,mychannelName);
  // Note: It is the responsibility of the VFFI destructor to
  //       fclose fptr and unregister mychannel.
#undef MEMBERNAME
}

//////////////////////////////////////////////////////////////////////
// Ovf File Format specs
const ClassDoc Vf_OvfFileFormatSpecs::class_doc("Vf_OvfFileFormatSpecs",
              "Michael J. Donahue (michael.donahue@nist.gov)",
              "1.0.1","5-Oct-1997");

// 4- & 8-byte real data block check values
const OC_REAL4 Vf_OvfFileFormatSpecs::CheckValue4=OC_REAL4(1234567.);
const OC_REAL8 Vf_OvfFileFormatSpecs::CheckValue8=OC_REAL8(123456789012345.);

Vf_OvfFileVersion Vf_OvfFileFormatSpecs::GetFileVersion(const char *test)
{ // Returns version, or invalid if test isn't a valid version string

  Vf_OvfFileVersion result = Vf_OvfFileVersion::vf_ovf_invalid;

  char *buf=new char[strlen(test)+1];

  // Strip spaces and convert to lowercase
  char *cptr1=buf;
  const char *cptr2=test;
  while(*cptr2!='\0') {
    if(!isspace(*cptr2)) *(cptr1++) = (char)tolower(*cptr2);
    cptr2++;
  }
  *cptr1='\0';

  // For v2.0 files, the reduced id string should be exactly
  // "#oommfovf2.0".
  const char* idstring20="#oommfovf2.0";
  if(strcmp(buf,idstring20)==0) {
    result = Vf_OvfFileVersion::vf_ovf_20;
  } else {
    // Older OVF files, prior to verson 2.0
    // The first part of the string should match "#oommf"
    const char* idstring="#oommf";
    if(strncmp(buf,idstring,strlen(idstring))==0) {
      // Next check that version is 0.0a0 or >0.98.  The version
      // number is at the end of the string, with the form
      // "v#.##" or "v0.0a0".  (v0.0a0 was written into ovf file
      // headers by mmsolve, and v0.99 by mmDisp prior to
      // 15-July-1999.)
      char *cptr=strrchr(buf,'v');
      if(cptr!=nullptr) {
        cptr++;
        if(strcmp(cptr,"0.0a0")==0) {
          result=Vf_OvfFileVersion::vf_ovf_10;
        } else {
          double version=Nb_Atof(cptr);
          if(version>0.98) result=Vf_OvfFileVersion::vf_ovf_10;
        }
      }
    }
  }

  delete[] buf;
  return result;
}

// Binary I/O routines that perform byteswapping as needed.
// Return 0 on success, !=0 on error.
OC_INT4m Vf_OvfFileFormatSpecs::ReadBinary(FILE *infile,OC_REAL4 *buf,
                                         OC_INDEX count)
{
  assert(count>=0);
  if(fread((char *)buf,sizeof(OC_REAL4),size_t(count),infile)
                                   != static_cast<size_t>(count))
    return 1;
#if (OC_BYTEORDER == 4321)  // Flip bytes from MSB to LSB on input
  Oc_SwapBuf(buf,sizeof(OC_REAL4),count);
#endif
  return 0;
}

OC_INT4m Vf_OvfFileFormatSpecs::ReadBinary(FILE *infile,OC_REAL8 *buf,
                                        OC_INDEX count)
{
  assert(count>=0);
  if(fread((char *)buf,sizeof(OC_REAL8),size_t(count),infile)
                                   != static_cast<size_t>(count))
    return 1;
#if (OC_BYTEORDER == 4321)  // Flip bytes from MSB to LSB on input
  Oc_SwapBuf(buf,sizeof(OC_REAL8),count);
#endif
  return 0;
}

OC_INT4m Vf_OvfFileFormatSpecs::ReadBinaryFromLSB(FILE *infile,OC_REAL4 *buf,
                                         OC_INDEX count)
{
  assert(count>=0);
  if(fread((char *)buf,sizeof(OC_REAL4),size_t(count),infile)
                                   != static_cast<size_t>(count))
    return 1;
#if (OC_BYTEORDER == 1234)  // Flip bytes from LSB to MSB on input
  Oc_SwapBuf(buf,sizeof(OC_REAL4),count);
#endif
  return 0;
}

OC_INT4m Vf_OvfFileFormatSpecs::ReadBinaryFromLSB(FILE *infile,OC_REAL8 *buf,
                                        OC_INDEX count)
{
  assert(count>=0);
  if(fread((char *)buf,sizeof(OC_REAL8),size_t(count),infile)
                                   != static_cast<size_t>(count))
    return 1;
#if (OC_BYTEORDER == 1234)  // Flip bytes from LSB to MSB on input
  Oc_SwapBuf(buf,sizeof(OC_REAL8),count);
#endif
  return 0;
}

OC_INT4m Vf_OvfFileFormatSpecs::WriteBinary(FILE *outfile,OC_REAL4 *buf,
                                         OC_INDEX count)
{
  assert(count>=0);
  char *cptr=(char *)buf;
#if (OC_BYTEORDER == 4321)  // Flip bytes from LSB to MSB on output
  Oc_SwapBuf(cptr,sizeof(OC_REAL4),count);
#endif
  if(fwrite(cptr,sizeof(OC_REAL4),size_t(count),outfile)
                             != static_cast<size_t>(count))
    return 1;
  return 0;
}

OC_INT4m Vf_OvfFileFormatSpecs::WriteBinary(FILE *outfile,OC_REAL8 *buf,
                                         OC_INDEX count)
{
  assert(count>=0);
  char *cptr=(char *)buf;
#if (OC_BYTEORDER == 4321)  // Flip bytes from LSB to MSB on output
  Oc_SwapBuf(cptr,sizeof(OC_REAL8),count);
#endif
  if(fwrite(cptr,sizeof(OC_REAL8),size_t(count),outfile)
                             != static_cast<size_t>(count))
    return 1;
  return 0;
}

OC_INT4m Vf_OvfFileFormatSpecs::WriteBinary(Tcl_Channel channel,OC_REAL4 *buf,
                                         OC_INDEX count)
{
  char *cptr=(char *)buf;
#if (OC_BYTEORDER == 4321)  // Flip bytes from LSB to MSB on output
  Oc_SwapBuf(cptr,sizeof(OC_REAL4),count);
#endif
  OC_INDEX byte_count = OC_INDEX(sizeof(OC_REAL4))*count;
  if(Nb_WriteChannel(channel,cptr,byte_count) != byte_count) return 1;
  return 0;
}

OC_INT4m Vf_OvfFileFormatSpecs::WriteBinary(Tcl_Channel channel,OC_REAL8 *buf,
                                         OC_INDEX count)
{
  char *cptr=(char *)buf;
#if (OC_BYTEORDER == 4321)  // Flip bytes from LSB to MSB on output
  Oc_SwapBuf(cptr,sizeof(OC_REAL8),count);
#endif
  OC_INDEX byte_count = OC_INDEX(sizeof(OC_REAL8))*count;
  if(Nb_WriteChannel(channel,cptr,byte_count) != byte_count) return 1;
  return 0;
}


//////////////////////////////////////////////////////////////////////
// Vf_OvfSegmentHeader
//
const ClassDoc Vf_OvfSegmentHeader::class_doc("Vf_OvfSegmentHeader",
              "Michael J. Donahue (michael.donahue@nist.gov)",
              "1.0.0","24-Mar-1997");

Vf_OvfSegmentHeader::Vf_OvfSegmentHeader()
  : xbase(0), ybase(0), zbase(0), xstepsize(0), ystepsize(0), zstepsize(0),
    xnodes(0), ynodes(0), znodes(0), pointcount(0),
    xmin(0), ymin(0), zmin(0), xmax(0), ymax(0), zmax(0),
    valuemultiplier(1),valuerangemaxmag(0),valuerangeminmag(0),
    valuedim(3) // Default setting for OVF pre-2.0
{
#define MEMBERNAME "Vf_OvfSegmentHeader"
  SetBools(0);
  meshtype = Vf_OvfSegmentHeadMeshType::vf_oshmt_rectangular;  // Default
  /// setting, for backwards compatibility with some old OVF versions
  /// that did not require a meshtype record.
#undef MEMBERNAME
}

void Vf_OvfSegmentHeader::SetBools(OC_BOOL newval)
{ // Sets all OC_BOOL's to newval
#define MEMBERNAME "SetBools"
  title_bool=desc_bool=
    meshunit_bool=xbase_bool=ybase_bool=zbase_bool=
    xstepsize_bool=ystepsize_bool=zstepsize_bool=
    xnodes_bool=ynodes_bool=znodes_bool=
    xmin_bool=ymin_bool=zmin_bool=
    xmax_bool=ymax_bool=zmax_bool=
    valueunit_bool=valuemultiplier_bool=
    valuerangemaxmag_bool=valuerangeminmag_bool=
    meshtype_bool=pointcount_bool=bdryline_bool=
    valuedim_bool=valueunits_list_bool=valuelabels_list_bool=newval;
#undef MEMBERNAME
}

OC_BOOL Vf_OvfSegmentHeader::ValidSet() const
{ // Returns 1 iff a complete and valid set of the OC_BOOLS are set,
  //  and the associated values match some sanity checks
#define MEMBERNAME "ValidSet"
  // Currently 2 + 2 cases: rectangular & irregular grids,
  // and OVF versions 1.0 or 2.0.
  // For v1.0 files, the only fields optional for all files are
  //   desc & bdryline.  For backwards compatibility, meshtype
  //   is also not required, in which case it defaults to a
  //   regular rectangular grid.  The valuedim, valueunits_list,
  //   and valuelabels_list fields are not allowed.
  // For v2.0 files, the only always optional field is desc.
  //   Unallowed fields are: valuemultiplier, boundary,
  //   ValueRangeMaxMag, and ValueRangeMinMag.  Fields valuedim
  //   valueunits_list, and valuelabel_list are required
  //   (and also meshtype).
  //   NB: In v2.0 files, the record label for the valueunits_list
  //   is "valueunits"; the "valueunit" label of v1.0 is not
  //   allowed in v2.0 files.
  // For both versions, fields xstepsize, ystepsize, and zstepsize
  //   are required for rectangular grids, and optional for
  //   irregular grids.

  // The following fields are required for all ovf files
  OC_BOOL set_code = title_bool && meshunit_bool
    && xmin_bool && ymin_bool && zmin_bool
    && xmax_bool && ymax_bool && zmax_bool
    && fileversion_bool;
  if(!set_code) return set_code;

  // Check fields by file version
  if(fileversion==Vf_OvfFileVersion::vf_ovf_20) {
    // OVF version 2.0
    set_code = set_code && (valuedim>0)
      && valueunits_list_bool && valuelabels_list_bool
      && meshtype_bool && (!valueunit_bool) && (!valuemultiplier_bool)
      && (!valuerangemaxmag_bool) && (!valuerangeminmag_bool);
  } else if(fileversion==Vf_OvfFileVersion::vf_ovf_10) {
    // OVF version 1.0
    if(!meshtype_bool) {
      if(meshtype != Vf_OvfSegmentHeadMeshType::vf_oshmt_rectangular) {
        // Check default setting
        ClassMessage(STDDOC,"Coding error: meshtype default not set");
        set_code=0;
      }
    }
    set_code = set_code && valueunit_bool && valuemultiplier_bool
      && valuerangemaxmag_bool && valuerangeminmag_bool
      && (!valuedim_bool) && (!valueunits_list_bool)
      && (!valuelabels_list_bool);
  } else {
    ClassMessage(STDDOC,"Unknown file version: %d\n",(int)fileversion);
    set_code=0;
  }
  if(!set_code) return set_code;

  // Check fields by mesh type
  if(meshtype==Vf_OvfSegmentHeadMeshType::vf_oshmt_rectangular) {
    set_code = set_code && xbase_bool && ybase_bool && zbase_bool
       && xstepsize_bool && ystepsize_bool && zstepsize_bool
       && xnodes_bool && ynodes_bool && znodes_bool;
    set_code = set_code && (!pointcount_bool);
  }
  else if(meshtype==Vf_OvfSegmentHeadMeshType::vf_oshmt_irregular) {
    set_code = set_code && pointcount_bool;
    set_code = set_code && (!xbase_bool) && (!ybase_bool) && (!zbase_bool)
       && (!xnodes_bool) && (!ynodes_bool) && (!znodes_bool);
  }
  else {
    ClassMessage(STDDOC,"Unknown mesh type: %d\n",(int)meshtype);
    set_code=0;
  }

  // Sanity checks
  if(pointcount_bool && pointcount<1) set_code = 0;
  if(xnodes_bool && xnodes<1)     set_code = 0;
  if(ynodes_bool && ynodes<1)     set_code = 0;
  if(znodes_bool && znodes<1)     set_code = 0;
  if(valuedim_bool && valuedim<1) set_code = 0;
  if(valueunits_list_bool) {
    if(!valuedim_bool) {
      set_code = 0;
    } else {
      const OC_INDEX listlen = valueunits_list.GetSize();
      assert(listlen == OC_INDEX(OC_INT4(listlen))); // Overflow check
      if(static_cast<size_t>(listlen) != valuedim && listlen != 1) {
        set_code = 0;
      }
    }
  }
  if(valuelabels_list_bool &&
     (!valuedim_bool || valuelabels_list.GetUSize() != valuedim)) {
    set_code = 0;
  }

  return set_code;
#undef MEMBERNAME
}

void Vf_OvfSegmentHeader::SetFieldValue(const Nb_DString &field,
                                     const Nb_DString &value)
{ // Note 1: The import field should be set into lowercase before calling
  //   this routine.  This routine will duplicate and lowercase value
  //   as needed.
  // Note 2: The fileversion field is *not* set by this routine,
  //   but should be extracted from the very first line of the
  //   file.  In particular, fileversion must be set prior to
  //   calling this routine.
#define MEMBERNAME "Vf_OvfSetFieldValue"

  if(!fileversion_bool || fileversion == Vf_OvfFileVersion::vf_ovf_invalid) {
    ClassMessage(STDDOC,"Programming error: fileversion not set");
  }

  if(field.Length()==0) return;  // Blank line
  if(strcmp((const char *)field,"title")==0) {
    title=value;    title_bool=1;
  }
  else if(strcmp((const char *)field,"desc")==0) {
    if(desc_bool==0) { desc=value; desc_bool=1; }
    else { desc.Append("\n"); desc.Append(value); } // Separate multiple
    /// Desc input records with newlines.
  }
  else if(strcmp((const char *)field,"meshunit")==0) {
    meshunit=value;    meshunit_bool=1;
  }
  else if(strcmp((const char *)field,"meshtype")==0) {
    Nb_DString value_lower(value);
    value_lower.Trim();
    value_lower.ToLower();
    if(strcmp((const char *)value_lower,"rectangular")==0) {
      meshtype=Vf_OvfSegmentHeadMeshType::vf_oshmt_rectangular;
      meshtype_bool=1;
    }
    else if(strcmp((const char *)value_lower,"irregular")==0) {
      meshtype=Vf_OvfSegmentHeadMeshType::vf_oshmt_irregular;
      meshtype_bool=1;
    }
    else {
      ClassMessage(STDDOC,"Unknown ovf mesh type value: %s (skipping)",
                   (const char *)value);
    }
  }
  else if(strcmp((const char *)field,"xbase")==0) {
    xbase=Nb_Atof((const char *)value); xbase_bool=1;
  }
  else if(strcmp((const char *)field,"ybase")==0) {
    ybase=Nb_Atof((const char *)value); ybase_bool=1;
  }
  else if(strcmp((const char *)field,"zbase")==0) {
    zbase=Nb_Atof((const char *)value); zbase_bool=1;
  }
  else if(strcmp((const char *)field,"xstepsize")==0) {
    xstepsize=Nb_Atof((const char *)value); xstepsize_bool=1;
  }
  else if(strcmp((const char *)field,"ystepsize")==0) {
    ystepsize=Nb_Atof((const char *)value); ystepsize_bool=1;
  }
  else if(strcmp((const char *)field,"zstepsize")==0) {
    zstepsize=Nb_Atof((const char *)value); zstepsize_bool=1;
  }
  else if(strcmp((const char *)field,"xnodes")==0) {
    xnodes=atoi((const char *)value); xnodes_bool=1;
  }
  else if(strcmp((const char *)field,"ynodes")==0) {
    ynodes=atoi((const char *)value); ynodes_bool=1;
  }
  else if(strcmp((const char *)field,"znodes")==0) {
    znodes=atoi((const char *)value); znodes_bool=1;
  }
  else if(strcmp((const char *)field,"pointcount")==0) {
    pointcount=atoi((const char *)value); pointcount_bool=1;
  }
  else if(strcmp((const char *)field,"xmin")==0) {
    xmin=Nb_Atof((const char *)value); xmin_bool=1;
  }
  else if(strcmp((const char *)field,"ymin")==0) {
    ymin=Nb_Atof((const char *)value); ymin_bool=1;
  }
  else if(strcmp((const char *)field,"zmin")==0) {
    zmin=Nb_Atof((const char *)value); zmin_bool=1;
  }
  else if(strcmp((const char *)field,"xmax")==0) {
    xmax=Nb_Atof((const char *)value); xmax_bool=1;
  }
  else if(strcmp((const char *)field,"ymax")==0) {
    ymax=Nb_Atof((const char *)value); ymax_bool=1;
  }
  else if(strcmp((const char *)field,"zmax")==0) {
    zmax=Nb_Atof((const char *)value); zmax_bool=1;
  }
  else if(strcmp((const char *)field,"boundary")==0) {
    char *work=new char[static_cast<size_t>(value.Length())+1];
    strcpy(work,(const char *)value);
    Nb_Vec3<OC_REAL8> point;
    char *nexttoken = work;
    char *cptr=Nb_StrSep(&nexttoken," \t");
    while(cptr!=nullptr && *cptr!='#') {
      // Load points into boundary list
      point.x=OC_REAL8(Nb_Atof(cptr));
      cptr=Nb_StrSep(&nexttoken," \t");
      if(cptr==nullptr || *cptr=='#') {
        ClassMessage(STDDOC,"Incomplete boundary point (skipping)");
        break;
      }
      point.y=OC_REAL8(Nb_Atof(cptr));
      cptr=Nb_StrSep(&nexttoken," \t");
      if(cptr==nullptr || *cptr=='#') {
        ClassMessage(STDDOC,"Incomplete boundary point (skipping)");
        break;
      }
      point.z=OC_REAL8(Nb_Atof(cptr));
      bdryline.Append(point);
      cptr=Nb_StrSep(&nexttoken," \t");
    }
    bdryline_bool=1;
    delete[] work;
  }
  else if(fileversion==Vf_OvfFileVersion::vf_ovf_10
          && strcmp((const char *)field,"valueunit")==0) {
    valueunit=value;   valueunit_bool=1;
  }
  else if(strcmp((const char *)field,"valuemultiplier")==0) {
    valuemultiplier=Nb_Atof((const char *)value); valuemultiplier_bool=1;
  }
  else if(strcmp((const char *)field,"valuerangemaxmag")==0) {
    valuerangemaxmag=Nb_Atof((const char *)value); valuerangemaxmag_bool=1;
  }
  else if(strcmp((const char *)field,"valuerangeminmag")==0) {
    valuerangeminmag=Nb_Atof((const char *)value); valuerangeminmag_bool=1;
  }
  else if(fileversion==Vf_OvfFileVersion::vf_ovf_20
          && strcmp((const char *)field,"valueunits")==0) {
    valueunits_list.TclSplit(value);
    valueunits_list_bool=1;
  }
  else if(strcmp((const char *)field,"valuedim")==0) {
    valuedim=atoi((const char *)value);
    valuedim_bool=1;
  }
  else if(strcmp((const char *)field,"valuelabels")==0) {
    valuelabels_list.TclSplit(value);
    valuelabels_list_bool=1;
  }
  else {
    ClassMessage(STDDOC,"Unknown ovf segment header field: %s (skipping)",
                  (const char *)field);
  }
#undef MEMBERNAME
}


///////////////////////////////////////////////////////////////////////////
// Vf_OvfFileInput Class

const ClassDoc Vf_OvfFileInput::class_doc("Vf_OvfFileInput",
              "Michael J. Donahue (michael.donahue@nist.gov)",
              "1.0.1","25-Jul-1997");

const char* Vf_OvfFileInput::file_type="OOMMF (.ovf) Input File";

const Vf_FileInputID Vf_OvfFileInput::id(Vf_OvfFileInput::file_type,
                                         Vf_OvfFileInput::IsType,
                                         Vf_OvfFileInput::MakeNew,
                                         Vf_FileInput::RegisterChild);

Vf_OvfFileInput::Vf_OvfFileInput(const char *new_filename,
                                 FILE *new_infile,
                                 Tcl_Channel new_channel,
                                 const char *new_channelName)
  : Vf_FileInput(new_filename,new_infile,new_channel,new_channelName)
{
#define MEMBERNAME "Vf_OvfFileInput"
  // Read file header here (i.e., determine # of segments)
#undef MEMBERNAME
}

Vf_FileInput* Vf_OvfFileInput::MakeNew(const char *new_filename,
                                            FILE *new_infile,
                                            Tcl_Channel new_channel,
                                            const char *new_channelName)
{
  return new Vf_OvfFileInput(new_filename,new_infile,
                          new_channel,new_channelName);
}

OC_BOOL Vf_OvfFileInput::IsType(const char *,
                          FILE *test_fptr,
                          Tcl_Channel,
                          const char *)
{
#define MEMBERNAME "IsType"
  char buf[SCRATCH_BUF_SIZE];
  buf[0]='\0'; // Safety
  if(!fgets(buf,sizeof(buf),test_fptr)) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_OvfFileInput","IsType",
                          "Error reading input."));
  }

  // Do string comparison
  return (Vf_OvfFileFormatSpecs::GetFileVersion(buf)
          != Vf_OvfFileVersion::vf_ovf_invalid);
#undef MEMBERNAME
}

OC_INT4m Vf_OvfFileInput::ReadLine(Nb_DString &buf)
{ // Reads one text line from infile and sticks it into buf
  // Returns 0 on success, 1 on EOF or other error
  // NOTE: This routine is not terribly efficient (lots of
  //  unnecessary calls to string allocation/deallocation),
  //  and should probably only be used on ovf file headers
  // (*not* data sections).
#define MEMBERNAME "ReadLine"
  static char readbuf[SCRATCH_BUF_SIZE];
  char *cptr;
  buf="";  // Clear buf;
  do {
    readbuf[SCRATCH_BUF_SIZE-2]='\0';  // Used for line-too-long check
    cptr=fgets(readbuf,SCRATCH_BUF_SIZE,infile);
    if(cptr==nullptr) return 1; // Error
    if(readbuf[SCRATCH_BUF_SIZE-2]!='\0') {
      // Line longer than buffer.  Try to detect binary input
      for(OC_INDEX i=0;i<SCRATCH_BUF_SIZE;i++) {
        if(readbuf[i]>0x7E) {
          buf=""; // Clear buf
          return 1;
        }
      }
    }
    buf.Append(readbuf,SCRATCH_BUF_SIZE);
  } while(readbuf[SCRATCH_BUF_SIZE-2]!='\0'
        && readbuf[SCRATCH_BUF_SIZE-2]!='\n');
  return 0;
#undef MEMBERNAME
}

OC_INT4m Vf_OvfFileInput::ParseContentLine(const Nb_DString &buf,
                                     Nb_DString &field,Nb_DString &value)
{ //   Breaks buf (import) down into field & value substrings (exports),
  // with field put into canonical form (strips whitespace & underscores,
  // and converts to lowercase).
  //   Return 0 on success, 1 on error.  The "field" value will be
  // a null string ('\0') if buf is an empty or comment line.
#define MEMBERNAME "ParseContentLine"
  field="";  value="";  // Default return values

  // Copy buf into workspace, trimming leading & trailing whitespace
  Nb_DString workstr(buf);
  workstr.Trim();
  char *work=&(workstr[0]); // This is cheating!  We can't use workstr
  // again from below this point, since if we do *work may become invalid.
  // It has the advantage, though, that the memory allocated by workstr
  // is automatically freed upon function exit.

  // Tokenize workspace
  char *fieldstart=strchr(work,'#');
  if(fieldstart==nullptr) return 0;  // Possibly illegal line, but assume blank
  fieldstart++;
  if(*fieldstart=='#') return 0;  // Comment line; treat as blank
  char *valuestart=strchr(fieldstart,':');
  if(valuestart==nullptr) return 0;  // Possibly illegal line, but assume blank
  *valuestart='\0'; valuestart++;

  // Collapse field string (remove all non alpha-numeric characters) and
  // convert to lowercase.
  char *cptr1,*cptr2;
  cptr1=cptr2=fieldstart;
  while(*cptr2!='\0') {
    if(isalnum(*cptr2)) *(cptr1++) = (char)tolower(*cptr2);
    cptr2++;
  }
  *cptr1='\0';
  field=fieldstart;

  // Skip leading whitespace in value string
  while(*valuestart!='\0' && isspace(*valuestart)) valuestart++;

  // If field is 'desc', then return as is.
  if(strncmp("desc",fieldstart,strlen("desc"))==0) {
    value=valuestart;
    return 0;
  }

  // Otherwise strip trailing comment (if any).
  cptr1=valuestart;
  while((cptr1=strchr(cptr1,'#'))!=nullptr) if(*(++cptr1)=='#') break;
  if(cptr1!=nullptr) *(cptr1-1)='\0';

  // Strip trailing whitespace
  cptr1=strchr(valuestart,'\0');
  while(cptr1>valuestart && isspace(*(--cptr1))) (*cptr1)='\0';

  // If field is "begin" or "end", then convert value to lowercase
  // and strip whitespace
  if(strcmp(field,"begin")==0 || strcmp(field,"end")==0) {
    cptr1=cptr2=valuestart;
    while(*cptr2!='\0') {
      if(isalnum(*cptr2)) *(cptr1++) = (char)tolower(*cptr2);
      cptr2++;
    }
    *cptr1='\0';
  }

  value=valuestart;
  return 0;
#undef MEMBERNAME
}

// Read "Nin" ASCII floating point values from infile, skipping any
// leading whitespace and eating the first whitespace character after
// the last value.  Store up to 3 values in the export "data", in the
// order .x, .y, .z.  If Nin<3, then latter components filled with
// zeros.  If Nin>3, then excess values are simply dropped.
//
// Returns 0 on success, 1 on file read error, 2 if input is a nan or
// inf.
//
int Vf_OvfFileInput::ReadTextVec3f
(size_t Nin, Nb_Vec3<OC_REAL8> &data)
{
#define MEMBERNAME "ReadTextVec3f"
  static char buf[SCRATCH_BUF_SIZE];
  int ch=0;
  size_t elt=0;  // Next element to fill; 0->x, 1->y, 2->z
  OC_REAL8 value;
  data.x = data.y = data.z = 0.0;
  while(elt<Nin) {
    // Skip leading white space and comments
    while(1) {
      ch=fgetc(infile);
      if(ch==EOF) return 1;  // Premature end-of-file
      // Check for comment.
      if(ch=='#') {
        ch=fgetc(infile);
        if(ch==EOF) return 1;  // Premature end-of-file
        if(ch=='#') {
          // Comment; read to end of line
          while((ch=fgetc(infile))!='\n') {
            if(ch==EOF) return 1;  // Premature end-of-file
          }
        } else {
          // Blank line; read to end of line
          while ((ch=fgetc(infile))!='\n') {
            if(ch==EOF) return 1;  // Premature end-of-file
            if(!isspace(ch)) {
              ClassMessage(STDDOC,"Field-value pair inside data block,"
                           " or premature end of data in file %s.",
                           (const char *)filename);
              return 1;
            }
          }
        }
        continue;
      }
      // Non-comment white-space check
      if(isspace(ch)) continue;
      // Otherwise, should be data.
      break;
    }

    // Fill buffer with data up to next white space character
    size_t bufindex=0;
    do {
      if(ch=='d' || ch=='D') ch='e';  // Convert FORTRAN 'd' exponent
      buf[bufindex++]=(char)ch;       // designator to C 'e' designator
      ch=fgetc(infile);
      if(ch==EOF) return 1;  // Premature end-of-file
    } while(!isspace(ch) && bufindex<SCRATCH_BUF_SIZE-1);
    if(bufindex>=SCRATCH_BUF_SIZE-1) {
      // Single data elt too big to fit in buffer?!
      ClassMessage(STDDOC,"Bad data in file %s;"
                    " Single value >%d characters long",
                    (const char *)filename,SCRATCH_BUF_SIZE);
      return 1;
    }
    buf[bufindex]='\0';

    // Convert to floating point and store
    char* endptr;
    value=OC_REAL8(Nb_Strtod(buf,&endptr));
    if( (endptr-buf) != static_cast<std::ptrdiff_t>(bufindex) ) {
      ClassMessage(STDDOC,"Non-numeric data ->%s<- in data block of file %s",
                    buf,(const char *)filename);
      return 1;
    }

    if(!Nb_IsFinite(value)) return 2;

    switch(elt) {
      case 0: data.x=value; break;
      case 1: data.y=value; break;
      case 2: data.z=value; break;
      default: break;  // Drop excess values
    }

    elt++;
  }

  return 0;
#undef MEMBERNAME
}

// Read "Nin" floating point values from infile, using "datastyle"
// format.  Store up to 3 values in the export "data", in the order
// .x, .y, .z.  If Nin<3, then latter components are filled with
// zeros.  If Nin>3, then excess values are simply dropped.
//
// Returns 0 on success, 1 on file read error, 2 if input is a nan or
// inf.
//
int Vf_OvfFileInput::ReadVec3f
(Vf_OvfDataStyle datastyle,
 size_t Nin,
 Nb_Vec3<OC_REAL8> &data,
 OC_REAL8m* badvalue)
{
#define MEMBERNAME "ReadVec3f"
  if(datastyle == Vf_OvfDataStyle::vf_oascii) return ReadTextVec3f(Nin,data);
  if(datastyle == Vf_OvfDataStyle::vf_obin4)      {  // 4-byte binary type
    OC_REAL4 databuf[3];
    size_t count = 3;
    if(Nin<count) {
      count = Nin;
      databuf[0] = databuf[1] = databuf[2] = 0.0;
    }
    if(Vf_OvfFileFormatSpecs::ReadBinary(infile,databuf,OC_INDEX(count))!=0) {
      return 1;
    }
    if(count<Nin) {
      // Skip extra values in input file.
      if(fseek(infile,
               static_cast<long>((Nin-count)*sizeof(OC_REAL4)),
               SEEK_CUR)!=0) {
        return 1; // Presumably EOF
      }
    }
    data.x=static_cast<OC_REAL8>(databuf[0]);
    data.y=static_cast<OC_REAL8>(databuf[1]);
    data.z=static_cast<OC_REAL8>(databuf[2]);
    if(!Nb_IsFinite(databuf[0])) {
      if(badvalue!=nullptr) *badvalue=data.x;
      return 2;
    }
    if(!Nb_IsFinite(databuf[1])) {
      if(badvalue!=nullptr) *badvalue=data.y;
      return 2;
    }
    if(!Nb_IsFinite(databuf[2])) {
      if(badvalue!=nullptr) *badvalue=data.z;
      return 2;
    }
  } else if(datastyle == Vf_OvfDataStyle::vf_obin8) {  // 8-byte binary type
    OC_REAL8 databuf[3];
    size_t count = 3;
    if(Nin<count) {
      count = Nin;
      databuf[0] = databuf[1] = databuf[2] = 0.0;
    }
    if(Vf_OvfFileFormatSpecs::ReadBinary(infile,databuf,OC_INDEX(count))!=0) {
      return 1;
    }
    if(count<Nin) {
      // Skip extra values in input file.
      if(fseek(infile,
               static_cast<long>((Nin-count)*sizeof(OC_REAL8)),
               SEEK_CUR)!=0) {
        return 1; // Presumably EOF
      }
    }
    data.x=databuf[0];    data.y=databuf[1];    data.z=databuf[2];
    if(!Nb_IsFinite(databuf[0])) {
      if(badvalue!=nullptr) *badvalue=databuf[0];
      return 2;
    }
    if(!Nb_IsFinite(databuf[1])) {
      if(badvalue!=nullptr) *badvalue=databuf[1];
      return 2;
    }
    if(!Nb_IsFinite(databuf[2])) {
      if(badvalue!=nullptr) *badvalue=databuf[2];
      return 2;
    }
  }
  return 0;
#undef MEMBERNAME
}

int Vf_OvfFileInput::ReadVec3fFromLSB
(Vf_OvfDataStyle datastyle,
 size_t Nin,
 Nb_Vec3<OC_REAL8> &data,
 OC_REAL8m* badvalue)
{
#define MEMBERNAME "ReadVec3fFromLSB"
  if(datastyle == Vf_OvfDataStyle::vf_oascii) return ReadTextVec3f(Nin,data);
  if(datastyle == Vf_OvfDataStyle::vf_obin4)      {  // 4-byte binary type
    OC_REAL4 databuf[3];
    size_t count = 3;
    if(Nin<count) {
      count = Nin;
      databuf[0] = databuf[1] = databuf[2] = 0.0;
    }
    if(Vf_OvfFileFormatSpecs::ReadBinaryFromLSB(infile,databuf,
                                                OC_INDEX(count))!=0) {
      return 1;
    }
    if(count<Nin) {
      // Skip extra values in input file.
      if(fseek(infile,
               static_cast<long>((Nin-count)*sizeof(OC_REAL4)),
               SEEK_CUR)!=0) {
        return 1; // Presumably EOF
      }
    }
    data.x=static_cast<OC_REAL8>(databuf[0]);
    data.y=static_cast<OC_REAL8>(databuf[1]);
    data.z=static_cast<OC_REAL8>(databuf[2]);
    if(!Nb_IsFinite(databuf[0])) {
      if(badvalue!=nullptr) *badvalue=data.x;
      return 2;
    }
    if(!Nb_IsFinite(databuf[1])) {
      if(badvalue!=nullptr) *badvalue=data.y;
      return 2;
    }
    if(!Nb_IsFinite(databuf[2])) {
      if(badvalue!=nullptr) *badvalue=data.z;
      return 2;
    }
  } else if(datastyle == Vf_OvfDataStyle::vf_obin8) {  // 8-byte binary type
    OC_REAL8 databuf[3];
    size_t count = 3;
    if(Nin<count) {
      count = Nin;
      databuf[0] = databuf[1] = databuf[2] = 0.0;
    }
    if(Vf_OvfFileFormatSpecs::ReadBinaryFromLSB(infile,databuf,
                                                OC_INDEX(count))!=0) {
      return 1;
    }
    if(count<Nin) {
      // Skip extra values in input file.
      if(fseek(infile,
               static_cast<long>((Nin-count)*sizeof(OC_REAL8)),
               SEEK_CUR)!=0) {
        return 1; // Presumably EOF
      }
    }
    data.x=databuf[0];    data.y=databuf[1];    data.z=databuf[2];
    if(!Nb_IsFinite(databuf[0])) {
      if(badvalue!=nullptr) *badvalue=databuf[0];
      return 2;
    }
    if(!Nb_IsFinite(databuf[1])) {
      if(badvalue!=nullptr) *badvalue=databuf[1];
      return 2;
    }
    if(!Nb_IsFinite(databuf[2])) {
      if(badvalue!=nullptr) *badvalue=databuf[2];
      return 2;
    }
  }
  return 0;
#undef MEMBERNAME
}


// Read a vector of ASCII floating point values from infile, skipping any
// leading whitespace and eating the first whitespace character after
// the last value. The length of the vector is set by the .size() of the
// data i/o buffer, which must be set before entry.
//
// Returns 0 on success, 1 on file read error, 2 if input is a nan or
// inf.
//
int Vf_OvfFileInput::ReadTextVecN(std::vector<OC_REAL8> &data)
{
#define MEMBERNAME "ReadTextVecN"
  static char buf[SCRATCH_BUF_SIZE];
  const size_t Nin = data.size();

  int ch=0;
  int return_value = 0;
  size_t elt=0;  // Next element to fill
  while(elt<Nin) {
    // Skip leading white space and comments
    while(1) {
      ch=fgetc(infile);
      if(ch==EOF) return 1;  // Premature end-of-file
      // Check for comment.
      if(ch=='#') {
        ch=fgetc(infile);
        if(ch==EOF) return 1;  // Premature end-of-file
        if(ch=='#') {
          // Comment; read to end of line
          while((ch=fgetc(infile))!='\n') {
            if(ch==EOF) return 1;  // Premature end-of-file
          }
        } else {
          // Blank line; read to end of line
          while ((ch=fgetc(infile))!='\n') {
            if(ch==EOF) return 1;  // Premature end-of-file
            if(!isspace(ch)) {
              ClassMessage(STDDOC,"Field-value pair inside data block,"
                           " or premature end of data in file %s.",
                           (const char *)filename);
              return 1;
            }
          }
        }
        continue;
      }
      // Non-comment white-space check
      if(isspace(ch)) continue;
      // Otherwise, should be data.
      break;
    }

    // Fill buffer with data up to next white space character
    size_t bufindex=0;
    do {
      if(ch=='d' || ch=='D') ch='e';  // Convert FORTRAN 'd' exponent
      buf[bufindex++]=(char)ch;       // designator to C 'e' designator
      ch=fgetc(infile);
      if(ch==EOF) return 1;  // Premature end-of-file
    } while(!isspace(ch) && bufindex<SCRATCH_BUF_SIZE-1);
    if(bufindex>=SCRATCH_BUF_SIZE-1) {
      // Single data elt too big to fit in buffer?!
      ClassMessage(STDDOC,"Bad data in file %s;"
                    " Single value >%d characters long",
                    (const char *)filename,SCRATCH_BUF_SIZE);
      return 1;
    }
    buf[bufindex]='\0';

    // Convert to floating point and store
    char* endptr;
    const OC_REAL8m value=OC_REAL8(Nb_Strtod(buf,&endptr));
    if( (endptr-buf) != static_cast<std::ptrdiff_t>(bufindex) ) {
      ClassMessage(STDDOC,"Non-numeric data ->%s<- in data block of file %s",
                    buf,(const char *)filename);
      return 1;
    }

    if(return_value == 0 && !Nb_IsFinite(value)) {
      return_value = 2;
    }

    data[elt++] = value;
  }

  return return_value;
#undef MEMBERNAME
}

// Reads N floating point values from infile, using "datastyle"
// format, storing the result in export data, which must be
// presized to length N.
//
// Returns 0 on success, 1 on file read error, 2 if input includes a NaN
// or Inf.
int Vf_OvfFileInput::ReadVecN
(Vf_OvfDataStyle datastyle,
 Vf_OvfFileVersion fileversion,
 std::vector<OC_REAL8> &data)
{
#define MEMBERNAME "ReadVecN"
  const size_t Nin = data.size();
  if(datastyle == Vf_OvfDataStyle::vf_oascii) return ReadTextVecN(data);
  if(datastyle == Vf_OvfDataStyle::vf_obin4)      {  // 4-byte binary type
    // Kludge: Fill back end of OC_REAL8 array with shorter OC_REAL4
    // values, and then move values forward, converting on the fly.
    OC_REAL4* databuf = reinterpret_cast<OC_REAL4*>(data.data()+Nin) - Nin;
    if(fileversion == Vf_OvfFileVersion::vf_ovf_20) {
      if(Vf_OvfFileFormatSpecs::ReadBinaryFromLSB(infile,databuf,Nin)!=0) {
        return 1;
      }
    } else {
      if(Vf_OvfFileFormatSpecs::ReadBinary(infile,databuf,Nin)!=0) {
        return 1;
      }
    }
    for(size_t i=0;i<Nin;++i) {
      data[i]=static_cast<OC_REAL8>(databuf[i]);
    }
  } else if(datastyle == Vf_OvfDataStyle::vf_obin8) {  // 8-byte binary type
    if(fileversion == Vf_OvfFileVersion::vf_ovf_20) {
      if(Vf_OvfFileFormatSpecs::ReadBinaryFromLSB(infile,data.data(),Nin)!=0) {
        return 1;
      }
    } else {
      if(Vf_OvfFileFormatSpecs::ReadBinary(infile,data.data(),Nin)!=0) {
        return 1;
      }
    }
  }
  for(size_t i=0;i<Nin;++i) {
    if(!Nb_IsFinite(data[i])) { return 2; }
  }
  return 0;
#undef MEMBERNAME
}


// TODO: Change return type to std::unique_ptr
// TODO: Template Vf_Ovf* to support higher precision data
Vf_Mesh<OC_REAL8> *Vf_OvfFileInput::NewMesh(int* baddata_status)
{ // Returns a *Vf_EmptyMesh on error (not nullptr).  Either way, the
  // client is responsible for destroying (via delete) the returned
  // mesh. If baddata_status is non-null, then non-finite floating point
  // data (i.e., NaN or infinity) is not treated as an error, and
  // *baddata_status is filled with either 0 or 1 to report the absence
  // or presence of such, respectively.

#define MEMBERNAME "NewMesh"
  Nb_DString buf,field,value;
  Vf_OvfDataStyle datastyle=Vf_OvfDataStyle::vf_oascii;
  const char *datastylestring=nullptr;

  if(baddata_status!=0) {
    *baddata_status = 0;  // Assume data is good until shown otherwise.
  }

  Vf_OvfSegmentHeader ovfseghead;
  ovfseghead.SetBools(0);  // Safety

  // Extract file version from first line
  if(ReadLine(buf)!=0) {
    ClassMessage(STDDOC,"Premature EOF in file %s "
                 "(file type line missing)",
                 (const char *)filename);
    return new Vf_EmptyMesh<OC_REAL8>();
  }
  ovfseghead.fileversion = Vf_OvfFileFormatSpecs::GetFileVersion(buf);
  if(ovfseghead.fileversion == Vf_OvfFileVersion::vf_ovf_20) {
    ovfseghead.fileversion_bool = 1;
  } else if(ovfseghead.fileversion == Vf_OvfFileVersion::vf_ovf_10) {
    ovfseghead.fileversion_bool = 1;
  } else {
    ClassMessage(STDDOC,"Invalid file type identifier \"%s\" in file %s",
                 buf.GetStr(),filename.GetStr());
    return new Vf_EmptyMesh<OC_REAL8>();
  }

  // Skip remainder of preamble
  while(1) {
    if(ReadLine(buf)!=0) {
      ClassMessage(STDDOC,"Premature EOF in file %s "
                    "(no segment header found)",
                    (const char *)filename);
      return new Vf_EmptyMesh<OC_REAL8>();
    }
    ParseContentLine(buf,field,value);
    if(strcmp(field,"begin")==0  && strcmp(value,"header")==0) break;
  }

  // Read head and store results into Vf_OvfSegmentHeader struct
  ovfseghead.SetFieldValue("meshtype","rectangular");
  /// Set default meshtype to rectangular, for older ovf files w/o
  /// the meshtype field.
  while(1) {
    if(ReadLine(buf)!=0) {
      ClassMessage(STDDOC,"Premature EOF in file %s "
                    "(missing segment header end mark)",
                    (const char *)filename);
      return new Vf_EmptyMesh<OC_REAL8>();
    }
    ParseContentLine(buf,field,value);
    if(strcmp(field,"end")==0 && strcmp(value,"header")==0) break;
    if(field.Length()>0) ovfseghead.SetFieldValue(field,value);
  }
  if(!ovfseghead.ValidSet()) {
      ClassMessage(STDDOC,
        "Incomplete or invalid segment header in file %s; Skipping",
        (const char *)filename);
      return new Vf_EmptyMesh<OC_REAL8>();
  }

#ifdef OLD_CODE
  // Is this needed???
  if(!ovfseghead.desc_bool)
    ovfseghead.SetFieldValue("desc","");  // Description field is optional
#endif

  // Skip ahead in file to data section
  while(1) {
    if(ReadLine(buf)!=0) {
      ClassMessage(STDDOC,"Premature EOF in file %s (no data section found)",
                    (const char *)filename);
      return new Vf_EmptyMesh<OC_REAL8>();
    }
    ParseContentLine(buf,field,value);
    if(strcmp(field,"begin")==0) {
      if(strcmp(value,"datatext")==0) {
        // ASCII data
        datastyle=Vf_OvfDataStyle::vf_oascii;
        datastylestring="datatext";
        break;
      }
      if(strcmp(value,"databinary4")==0) {
        // 4-byte binary
        datastyle=Vf_OvfDataStyle::vf_obin4;
        datastylestring="databinary4";
        break;
      }
      if(strcmp(value,"databinary8")==0) {
        // 8-byte binary
        datastyle=Vf_OvfDataStyle::vf_obin8;
        datastylestring="databinary8";
        break;
      }
    }
  }

  // Setup total_range bounding box to include the boundary list
  // and the ?min-$max corners.  (Regular grids additionally
  // expand to include all data points.  See "Rectangular grid"
  // initialization section below.)
  Nb_BoundingBox<OC_REAL8> total_range;
  Nb_Vec3<OC_REAL8> corner1(OC_REAL8(ovfseghead.xmin),
                      OC_REAL8(ovfseghead.ymin),OC_REAL8(ovfseghead.zmin));
  Nb_Vec3<OC_REAL8> corner2(OC_REAL8(ovfseghead.xmax),
                      OC_REAL8(ovfseghead.ymax),OC_REAL8(ovfseghead.zmax));
  total_range.SortAndSet(corner1,corner2);

  if(ovfseghead.bdryline_bool) {
    for(Nb_Vec3<OC_REAL8> *vptr=ovfseghead.bdryline.GetFirst();vptr!=nullptr;
        vptr=ovfseghead.bdryline.GetNext()) {
      total_range.ExpandWith(*vptr);
    }
  }

  // Determine data normalization value.
  // NOTE: Unless it is really necessary, it seems it is better
  // to not renormalize the data, as that introduces rounding
  // error in the last bit.  So, we disable the renormalization
  // by setting norm to 1.0, but leave the code in place for
  // now in case we find something gets broken. -mjd, 15-Mar-2007
#if 0
  double norm=1.0;
  if(ovfseghead.fileversion == Vf_OvfFileVersion::vf_ovf_10) {
    // valuerangemaxmag not supported in OVF 2.0
    norm=ovfseghead.valuerangemaxmag;
    if(norm>OC_SQRT_REAL8_EPSILON) norm=1./norm;
  }
#else
  constexpr double norm = 1.0;
#endif

  // OVF 2.0 files should set ovfseghead.valuedim. Older
  // versions the value dimension is always 3.
  const size_t filevaldim
    = (ovfseghead.valuedim_bool ? (size_t)ovfseghead.valuedim : 3);

  // Value units, labels, and multiplier. In OVF 2.0, value units is a
  // list and value multiplier is not supported. Also, value labels in
  // OVF 2.0 are not supported in OVF 1.0. So, workaround as best one
  // can.
  std::vector<std::string> valueunits_vec;
  if(ovfseghead.valueunits_list_bool) {
    for(auto id_ptr=ovfseghead.valueunits_list.GetFirst();
        id_ptr!=nullptr;
        id_ptr=ovfseghead.valueunits_list.GetNext()) {
      valueunits_vec.push_back(std::string(id_ptr->GetStr()));
    }
    // valueunits_vec.size() is suppose to have length filevaldim.  We
    // might want to throw a warning or error if not, but for now just
    // paper over it.
    valueunits_vec.resize(filevaldim,std::string(""));
  } else if(ovfseghead.valueunit_bool) {
    std::string valunit = ovfseghead.valueunit.GetStr();
    for(size_t i=0; i<filevaldim; ++i) {
      valueunits_vec.push_back(valunit);
    }
  } else {
    for(size_t i=0; i<filevaldim; ++i) {
      valueunits_vec.push_back("");
    }
  }

  std::vector<std::string> valuelabels_vec;
  if(ovfseghead.valuelabels_list_bool) {
    for(auto id_ptr=ovfseghead.valuelabels_list.GetFirst();
        id_ptr!=nullptr;
        id_ptr=ovfseghead.valuelabels_list.GetNext()) {
      valuelabels_vec.push_back(std::string(id_ptr->GetStr()));
    }
    // As with valueunits_vec, if valuelabels_list is set
    // it should have filevaldim elements.
  }
  valuelabels_vec.resize(filevaldim,std::string(""));

  OC_REAL8 valmult = 1.0;
  if(ovfseghead.valuemultiplier_bool) {
    valmult = ovfseghead.valuemultiplier;
  }
  // valmult /= norm;
  static_assert(norm == 1.0, "Value normalization code disabled" );

  // Initialize mesh
  std::unique_ptr< Vf_Mesh<OC_REAL8> > mesh;

  if(ovfseghead.meshtype!=Vf_OvfSegmentHeadMeshType::vf_oshmt_irregular) {
    // Rectangular grid
    Nb_Vec3<OC_REAL8> basept
      (OC_REAL8(ovfseghead.xbase),
       OC_REAL8(ovfseghead.ybase),
       OC_REAL8(ovfseghead.zbase));
    Nb_Vec3<OC_REAL8> lastpt
      (OC_REAL8((ovfseghead.xnodes-1)*ovfseghead.xstepsize),
       OC_REAL8((ovfseghead.ynodes-1)*ovfseghead.ystepsize),
       OC_REAL8((ovfseghead.znodes-1)*ovfseghead.zstepsize));
    lastpt+=basept;
    total_range.ExpandWith(basept); // Expand to include all datapoints.
    total_range.ExpandWith(lastpt);
    Nb_BoundingBox<OC_REAL8> data_range; data_range.SortAndSet(basept,lastpt);

    Nb_Vec3<OC_REAL8> gridstep(OC_REAL8(ovfseghead.xstepsize),
                               OC_REAL8(ovfseghead.ystepsize),
                               OC_REAL8(ovfseghead.zstepsize));

    Nb_List< Nb_Vec3<OC_REAL8> > *bdryptr=nullptr;
    if(ovfseghead.bdryline_bool) {
      bdryptr= &ovfseghead.bdryline;
    }

    mesh = std::make_unique< Vf_GridVec<OC_REAL8> >
      (filevaldim,
       (const char *)filename,
       (const char *)ovfseghead.title,
       (const char *)ovfseghead.desc,
       (const char *)ovfseghead.meshunit,
       valueunits_vec, valuelabels_vec, valmult,
       ovfseghead.xnodes, ovfseghead.ynodes, ovfseghead.znodes,
       basept, gridstep,
       data_range, total_range,bdryptr);

  } else {
    // Irregular grid
    mesh = std::make_unique< Vf_GeneralMesh<OC_REAL8> >
      (filevaldim,
       (const char *)filename,(const char *)ovfseghead.title,
       (const char *)ovfseghead.desc,
       (const char *)ovfseghead.meshunit,
       valueunits_vec,valuelabels_vec,valmult);

    // mesh_irreg is for temporary use only; ownership remains with mesh
    Vf_GeneralMesh<OC_REAL8>* mesh_irreg
      = dynamic_cast< Vf_GeneralMesh<OC_REAL8>* >(mesh.get());

    if(ovfseghead.bdryline_bool) {
      mesh_irreg->SetBoundaryList(ovfseghead.bdryline);
    }
    mesh_irreg->SetBoundaryRange(total_range);
    if(ovfseghead.xstepsize_bool) {
      // Set step hints
      Nb_Vec3<OC_REAL8> step;
      step.x=OC_REAL8(ovfseghead.xstepsize);
      if(!ovfseghead.ystepsize_bool) step.y=OC_REAL8(ovfseghead.xstepsize);
      else                           step.y=OC_REAL8(ovfseghead.ystepsize);
      if(!ovfseghead.zstepsize_bool) step.z=OC_REAL8(ovfseghead.xstepsize);
      else                           step.z=OC_REAL8(ovfseghead.zstepsize);
      mesh_irreg->SetStepHints(step);
    }
    // mesh_irreg goes out of scope; ownership remains with mesh
  }

  // If binary data, verify check value
  if(datastyle == Vf_OvfDataStyle::vf_obin4) {
    OC_REAL4 test=OC_REAL4(0.);
    if(ovfseghead.fileversion == Vf_OvfFileVersion::vf_ovf_20) {
      Vf_OvfFileFormatSpecs::ReadBinaryFromLSB(infile,&test,1);
    } else {
      Vf_OvfFileFormatSpecs::ReadBinary(infile,&test,1);
    }
    if(!Vf_OvfFileFormatSpecs::CheckValue(test)) {
      ClassMessage(STDDOC,
            "Invalid data block check value in file %s; Wrong byte order?",
                    (const char *)filename);
      return new Vf_EmptyMesh<OC_REAL8>();
    }
  }
  else if(datastyle == Vf_OvfDataStyle::vf_obin8) {
    OC_REAL8 test;
    // OVF 2.0 files write binary blocks in LSB (little endian) order.
    // The older formats use MSB (big endian).
    if(ovfseghead.fileversion == Vf_OvfFileVersion::vf_ovf_20) {
      Vf_OvfFileFormatSpecs::ReadBinaryFromLSB(infile,&test,1);
    } else {
      Vf_OvfFileFormatSpecs::ReadBinary(infile,&test,1);
    }
    if(!Vf_OvfFileFormatSpecs::CheckValue(test)) {
      ClassMessage(STDDOC,
            "Invalid data block check value in file %s; Wrong byte order?",
                    (const char *)filename);
      return new Vf_EmptyMesh<OC_REAL8>();
    }
  }

  // Read data
  // Note: Legacy code assumed Vf_Mesh values were always
  //       three dimensional, so watch carefully for value
  //       dimension assumptions and issues.
  if(ovfseghead.meshtype!=Vf_OvfSegmentHeadMeshType::vf_oshmt_irregular) {
    // Rectangular grid

    // mesh_rect is for temporary use only; ownership remains with mesh
    Vf_GridVec<OC_REAL8>* mesh_rect
      = dynamic_cast< Vf_GridVec<OC_REAL8>* >(mesh.get());

    OC_INDEX i,j,k;
    std::vector<OC_REAL8> data(filevaldim);
    for(k=0;k<ovfseghead.znodes;k++) {
      for(j=0;j<ovfseghead.ynodes;j++) {
        for(i=0;i<ovfseghead.xnodes;i++) {
          OC_INT4m float_error = 0;
          float_error = ReadVecN(datastyle,ovfseghead.fileversion,data);
          if(float_error != 0) {
            std::string warnmsg = "Error reading file "
              + filename.GetStdString() + " at index ("
              + std::to_string(i) + "," + std::to_string(j) + ","
              + std::to_string(k) + ")"
              + ", Error code " + std::to_string(float_error);
            ClassMessage(STDDOC,warnmsg.c_str());
            // mesh automatically deletes on return
            return new Vf_EmptyMesh<OC_REAL8>();
          }
          // NB: "norm" operation disabled. If normalization or other
          // arithmetic operations are needed, data might be changed
          // into a Vf_GridVec::GridVal type.
          static_assert(norm == 1.0, "Value normalization code disabled" );
          mesh_rect->SetNodeValue(i,j,k,data);
        }  // for-i
      } // for-j
    } // for-k

  } else {
    // Irregular grid

    // mesh_irreg is for temporary use only; ownership remains with mesh
    Vf_GeneralMesh<OC_REAL8>* mesh_irreg
      = dynamic_cast< Vf_GeneralMesh<OC_REAL8>* >(mesh.get());

    OC_INDEX i;
    std::vector<OC_REAL8> data(3+filevaldim);
    for(i=0;i<ovfseghead.pointcount;i++) {
      // Read one entry.  Note that location dimension is always 3
      OC_INT4m float_error = 0;
      float_error = ReadVecN(datastyle,ovfseghead.fileversion,data);
      if(float_error != 0) {
        std::string warnmsg = "Error reading file "
          + filename.GetStdString() + " at index " + std::to_string(i);
        ClassMessage(STDDOC,warnmsg.c_str());
        // mesh automatically deletes on return
        return new Vf_EmptyMesh<OC_REAL8>();
      }
      // NB: "norm" operation disabled. Adjust if needed.
      static_assert(norm == 1.0, "Value normalization code disabled" );
      mesh_irreg->AddPoint(data);
    }
    mesh_irreg->SortPoints();
  }

  // Skip over trailing whitespace
  char endmark[2];
  endmark[0]=endmark[1]='\0';
  while(1) {
    int ch=fgetc(infile);
    if(feof(infile)) {
      ClassMessage(STDDOC,"Premature EOF in file %s (no data end marker)",
                   (const char *)filename);
      // mesh automatically deletes on return
      return new Vf_EmptyMesh<OC_REAL8>();
    }
    if(ferror(infile)) {
      ClassMessage(STDDOC,
                   "Error detected in file %s (looking for data end marker)",
                   (const char *)filename);
      // mesh automatically deletes on return
      return new Vf_EmptyMesh<OC_REAL8>();
    }

    if(isspace(ch)) continue; // Skip blank

    // Raise error if we find a binary character
    if(ch<0x20 || ch>0x7e) {
      ClassMessage(STDDOC,"Error in file %s:"
                   " Binary data (%02X) detected past end of data block",
                   (const char *)filename,ch);
      // mesh automatically deletes on return
      return new Vf_EmptyMesh<OC_REAL8>();
    }

    // Otherwise, we have a non-space character.  Save in endmark
    // and break out.
    endmark[0]=(char)ch;
    break;
  }

  // Remainder of current line should be data block end statement
  Nb_DString tempbuf;
  if(ReadLine(tempbuf)!=0) {
    ClassMessage(STDDOC,"Premature EOF in file %s (no data end marker)",
                 (const char *)filename);
    // mesh automatically deletes on return
    return new Vf_EmptyMesh<OC_REAL8>();
  }
  buf=endmark;
  buf.Append(tempbuf);

  ParseContentLine(buf,field,value);
  if(strcmp(field,"end")!=0) {
    ClassMessage(STDDOC,"Error in file %s:"
                 " Data block too long, or end data marker missing.",
                 (const char *)filename);
    // mesh automatically deletes on return
    return new Vf_EmptyMesh<OC_REAL8>();
  }
  if(strcmp(value,datastylestring)!=0) {
    ClassMessage(STDDOC,"Data end marker wrong type in file %s "
                 "(->%s<- instead of ->%s<-)",
                 (const char *)filename,
                 (const char *)value,datastylestring);
    // mesh automatically deletes on return
    return new Vf_EmptyMesh<OC_REAL8>();
  }

  OC_BOOL hints_set = 0;
  if(ovfseghead.valuerangemaxmag_bool && ovfseghead.valuerangeminmag_bool
     && (ovfseghead.valuerangeminmag != 0.0 ||
         ovfseghead.valuerangemaxmag != 0.0)) {
    // Use hints.  Inside file, valuerange[max|min]mag are scaled
    // relative to the datablock.  In the mesh, the scaling is
    // with respect to the exterior view of the data as
    // "mesh_value*ValueMultiplier".
    OC_REAL8m hint_scale = ovfseghead.valuemultiplier;
    hints_set
      = mesh->SetMagHints(ovfseghead.valuerangeminmag*hint_scale,
                          ovfseghead.valuerangemaxmag*hint_scale);
  }
  if(!hints_set) {
    // Set hint values from data span
    OC_REAL8m minhint,maxhint;
    mesh->GetNonZeroValueMagSpan(minhint,maxhint);
    mesh->SetMagHints(minhint,maxhint);
  }

  // Skip to segment end
  while(1) {
    if(ReadLine(buf)!=0) {
      ClassMessage(STDDOC,"Premature EOF in file %s (no segment end marker)",
                    (const char *)filename);
      break;
    }
    ParseContentLine(buf,field,value);
    if(strcmp(field,"end")==0  && strcmp(value,"segment")==0) break;
  }

  // NOTE: *infile is closed by base destructor
  // (Moreover, there may be additional segments in this file.)

  // TODO: Change return to std::unique_ptr with ownership
  return mesh.release(); // Caller is responsible for deletion
#undef MEMBERNAME
}


void Vf_OvfFileInput::ReadHeader
(struct Vf_OvfSegmentHeader& ovfseghead) // export
{ // Reads from Vf_FileInput::infile, storing result
  // in ovfseghead. Leaves Vf_FileInput::infile pointing
  // just past the end of the segment header.
  //
  // This routine throws an Oc_Exception on error
#define MEMBERNAME "ReadHeader"
  Nb_DString buf,field,value;

  ovfseghead.SetBools(0);  // Safety

  // Extract file version from first line
  if(ReadLine(buf)!=0) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_OvfFileInput",MEMBERNAME,
                            std::string("Premature EOF in file ")
                            + filename.GetStdString()
                            + std::string(" (file type line missing)")));
  }
  ovfseghead.fileversion = Vf_OvfFileFormatSpecs::GetFileVersion(buf);
  if(ovfseghead.fileversion == Vf_OvfFileVersion::vf_ovf_20) {
    ovfseghead.fileversion_bool = 1;
  } else if(ovfseghead.fileversion == Vf_OvfFileVersion::vf_ovf_10) {
    ovfseghead.fileversion_bool = 1;
  } else {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_OvfFileInput",MEMBERNAME,
                          std::string("Invalid file type identifier \"")
                          + buf.GetStdString()
                          + std::string("\" in file ")
                          + filename.GetStdString()));
  }

  // Skip remainder of preamble
  while(1) {
    if(ReadLine(buf)!=0) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_OvfFileInput",MEMBERNAME,
                            std::string("Premature EOF in file ")
                            + filename.GetStdString()
                            + std::string(" (no segment header found)")));
    }
    ParseContentLine(buf,field,value);
    if(strcmp(field,"begin")==0  && strcmp(value,"header")==0) break;
  }

  // Read header and store results into Vf_OvfSegmentHeader struct
  ovfseghead.SetFieldValue("meshtype","rectangular");
  /// Set default meshtype to rectangular, for older ovf files w/o
  /// the meshtype field.
  while(1) {
    if(ReadLine(buf)!=0) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_OvfFileInput",MEMBERNAME,
                       std::string("Premature EOF in file ")
                       + filename.GetStdString()
                       + std::string(" (missing segment header end mark)")));
    }
    ParseContentLine(buf,field,value);
    if(strcmp(field,"end")==0 && strcmp(value,"header")==0) break;
    if(field.Length()>0) ovfseghead.SetFieldValue(field,value);
  }
  if(!ovfseghead.ValidSet()) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_OvfFileInput",MEMBERNAME,
                std::string("Incomplete or invalid segment header in file ")
                + filename.GetStdString()
                + std::string("; Skipping")));
  }
#undef MEMBERNAME
}

 void Vf_OvfFileInput::ReadData
(const struct Vf_OvfSegmentHeader& ovfseghead,
 const std::vector<int>& component_select,
 std::vector<OC_REAL8m>& data_block,
 bool& baddata_status)
{ // Fills data_layout with dimension info from the file header,
  // allocates the needed space in data_block, points the *data member
  // of data_layout to the allocated block, and then fills data_block
  // from the file. The baddata_status return is 0 if all the data are
  // finite floating point values, or 1 if any of the values are NaNs or
  // infinity. If the input grid is not rectangular, then the vector_dimension
  // field of data_layout is increased by three, and the first three components
  // of each entry are the (x,y,z) position values.
  //
  // This routine throws an Oc_Exception on error
#define MEMBERNAME "ReadData"
  Nb_DString buf,field,value;
  Vf_OvfDataStyle datastyle=Vf_OvfDataStyle::vf_oascii;
  const char *datastylestring=nullptr;

  const bool do_component_select = (component_select.size()>0 ? true : false );

  baddata_status = 0;  // Assume data are good until shown otherwise.

  // Skip ahead in file from end of segment header to data section
  while(1) {
    if(ReadLine(buf)!=0) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_OvfFileInput",MEMBERNAME,
                            std::string("Premature EOF in file ")
                            + filename.GetStdString()
                            + std::string(" (no data section found)")));
    }
    ParseContentLine(buf,field,value);
    if(strcmp(field,"begin")==0) {
      if(strcmp(value,"datatext")==0) {
        // ASCII data
        datastyle=Vf_OvfDataStyle::vf_oascii;
        datastylestring="datatext";
        break;
      }
      if(strcmp(value,"databinary4")==0) {
        // 4-byte binary
        datastyle=Vf_OvfDataStyle::vf_obin4;
        datastylestring="databinary4";
        break;
      }
      if(strcmp(value,"databinary8")==0) {
        // 8-byte binary
        datastyle=Vf_OvfDataStyle::vf_obin8;
        datastylestring="databinary8";
        break;
      }
    }
  }

#if 0 // valunit and valmult not used
  // Value units and multiplier.  In OVF 2.0, value units
  // is a list and value multiplier is not supported.  Also,
  // value labels in OVF 2.0 are not supported in OVF 1.0.
  // So, ignore valuelabels_list and kludge the others.
  const char* valunit = "";
  if(ovfseghead.valueunit_bool) {
    valunit = (const char *)ovfseghead.valueunit;
  } else if(ovfseghead.valueunits_list_bool) {
    // Vf_Mesh only supports one valueunits string,
    // so punt and just take the first one.
    Nb_List_Index< Nb_DString > key;
    valunit
      = ovfseghead.valueunits_list.GetFirst(key)->GetStr();
  }
  OC_REAL8 valmult = 1.0;
  if(ovfseghead.valuemultiplier_bool) {
    valmult = ovfseghead.valuemultiplier;
  }
#endif // valunit and valmult not used

  size_t filevaldim = 3;  // Default dimension of values in input file.
  if(ovfseghead.valuedim_bool) {
    filevaldim = ovfseghead.valuedim;
  }

  // If binary data, verify check value
  if(datastyle == Vf_OvfDataStyle::vf_obin4) {
    OC_REAL4 test=OC_REAL4(0.);
    if(ovfseghead.fileversion == Vf_OvfFileVersion::vf_ovf_20) {
      Vf_OvfFileFormatSpecs::ReadBinaryFromLSB(infile,&test,1);
    } else {
      Vf_OvfFileFormatSpecs::ReadBinary(infile,&test,1);
    }
    if(!Vf_OvfFileFormatSpecs::CheckValue(test)) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_OvfFileInput",MEMBERNAME,
                     std::string("Invalid data block check value in file ")
                     + filename.GetStdString()
                     + std::string("; Wrong byte order?")));
    }
  } else if(datastyle == Vf_OvfDataStyle::vf_obin8) {
    OC_REAL8 test;
    // OVF 2.0 files write binary blocks in LSB (little endian) order.
    // The older formats use MSB (big endian).
    if(ovfseghead.fileversion == Vf_OvfFileVersion::vf_ovf_20) {
      Vf_OvfFileFormatSpecs::ReadBinaryFromLSB(infile,&test,1);
    } else {
      Vf_OvfFileFormatSpecs::ReadBinary(infile,&test,1);
    }
    if(!Vf_OvfFileFormatSpecs::CheckValue(test)) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_OvfFileInput",MEMBERNAME,
                     std::string("Invalid data block check value in file ")
                     + filename.GetStdString()
                            + std::string("; Wrong byte order?")));
    }
  }

  // Allocate storage
  OC_INDEX file_record_length = 0;
  OC_INDEX point_count = 0;
  if(ovfseghead.meshtype != Vf_OvfSegmentHeadMeshType::vf_oshmt_irregular) {
    // Rectangular mesh
    file_record_length = filevaldim;
    point_count = ovfseghead.xnodes*ovfseghead.ynodes*ovfseghead.znodes;
  } else {
    // Irregular mesh. Expand data_block dimension by three
    // to allow space for the (x,y,z) position.
    file_record_length = 3 + filevaldim;
    point_count = ovfseghead.pointcount;
  }
  std::vector<OC_REAL8> record_buffer(file_record_length);
  const OC_INDEX output_record_length
    = (do_component_select ? component_select.size() : file_record_length);

  // Read and store data
  data_block.clear();
  data_block.reserve(point_count * output_record_length);
  for(OC_INDEX i=0;i<point_count;++i) {
    // Read one record
    int float_error
      = ReadVecN(datastyle,ovfseghead.fileversion,record_buffer);
    if(float_error == 1) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_OvfFileInput",
                            MEMBERNAME,
                            std::string("Premature EOF in file ")
                            + filename.GetStdString()
                            + std::string(" in data section")));
    } else { // float_error == 2
      baddata_status = 1;
    }
    // Append record_buffer to data_block
    if(do_component_select) {
      // Copy selected components from read buffer into output buffer,
      // in specified order.
      for(auto icomp : component_select) {
        data_block.push_back(record_buffer[icomp]);
      }
    } else {
      // Copy full read buffer into output buffer, maintaining order
      // from file.
      data_block.insert(data_block.end(),
                        record_buffer.begin(), record_buffer.end());
    }
  }

  // Skip over trailing whitespace
  char endmark[2];
  endmark[0]=endmark[1]='\0';
  while(1) {
    int ch=fgetc(infile);
    if(feof(infile)) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_OvfFileInput",
                            MEMBERNAME,
                            std::string("Premature EOF in file ")
                            + filename.GetStdString()
                            + std::string(" (no data end marker)")));
    }
    if(ferror(infile)) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_OvfFileInput",
                            MEMBERNAME,
                            std::string("Premature EOF in file ")
                            + filename.GetStdString()
                            + std::string(" (looking for data end marker)")));
    }

    if(isspace(ch)) continue; // Skip blank

    // Raise error if we find a binary character
    if(ch<0x20 || ch>0x7e) {
      const unsigned char uc = static_cast<unsigned char>(ch & 0xFF);
      const char* hexbits = "0123456789abcdef";
      OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_OvfFileInput",
                  MEMBERNAME,
                  std::string("Error in file ")
                  + filename.GetStdString()
                  + std::string(": Binary data (0x")
                  + std::string(1,hexbits[uc>>4])
                  + std::string(1,hexbits[uc & 0x0F])
                  + std::string(") detected past end of data block")));
    }

    // Otherwise, we have a non-space character.  Save in endmark
    // and break out.
    endmark[0]=(char)ch;
    break;
  }

  // Remainder of current line should be data block end statement
  Nb_DString tempbuf;
  if(ReadLine(tempbuf)!=0) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_OvfFileInput",
                            MEMBERNAME,
                            std::string("Premature EOF in file ")
                            + filename.GetStdString()
                            + std::string(" (no data end marker)")));
  }
  buf=endmark;
  buf.Append(tempbuf);

  ParseContentLine(buf,field,value);
  if(strcmp(field,"end")!=0) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_OvfFileInput",
                          MEMBERNAME,
                          std::string("Error in file ")
                          + filename.GetStdString()
                          + std::string(": Data block too long,"
                                        " or end data marker missing.")));
  }
  if(strcmp(value,datastylestring)!=0) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_OvfFileInput",
                          MEMBERNAME,
                          std::string("Data end marker wrong type in file ")
                          + filename.GetStdString()
                          + std::string("(->")
                          + filename.GetStdString()
                          + std::string("<- instead of ->")
                          + std::string(datastylestring)
                          + std::string("<-)")));
  }

  // Skip to segment end
  while(1) {
    if(ReadLine(buf)!=0) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_OvfFileInput",
                            MEMBERNAME,
                            std::string("Premature EOF in file ")
                            + filename.GetStdString()
                            + std::string(" (no segment end marker)")));
    }
    ParseContentLine(buf,field,value);
    if(strcmp(field,"end")==0  && strcmp(value,"segment")==0) break;
  }
  // NOTE: *infile is closed by base destructor
  // (Moreover, there may be additional segments in this file.)
#undef MEMBERNAME
}

// Version of ReadData w/o component selection
void Vf_OvfFileInput::ReadData
(const struct Vf_OvfSegmentHeader& ovfseghead,
 std::vector<OC_REAL8m>& data_block,
 bool& baddata_status) {
  std::vector<int> dummy; // No component selection
  ReadData(ovfseghead,dummy,data_block,baddata_status);
}


///////////////////////////////////////////////////////////////////////////
// Vf_OvfFileOutput Class

const ClassDoc Vf_OvfFileOutput::class_doc("Vf_OvfFileOutput",
              "Michael J. Donahue (michael.donahue@nist.gov)",
              "1.0.1","5-Oct-1997");

OC_INT4m Vf_OvfFileOutput::WriteMesh(Vf_Mesh<OC_REAL8> *mesh,
                                     Tcl_Channel channel,
                                     Vf_OvfDataStyle datastyle,
                                     OC_BOOL force_irreg,
                                     const char *title,
                                     const char *desc)
{ // Returns -1 if mesh type not supported,
  //          0 on success,
  //         >0 on other error.
  // If force_irreg is set, the output will be in the Ovf irregular
  // grid file format (location & value) even if input data lies
  // on a rectangular grid.

  std::stringstream ss;
  enum { mt_rect, mt_irreg } meshtype=mt_rect;
  OC_INDEX xdim=0,ydim=0,zdim=0,pointcount=0;
  Nb_BoundingBox<OC_REAL8> range;
  Nb_List< Nb_Vec3<OC_REAL8> > bdryline;

  // Downcast mesh
  Vf_GridVec<OC_REAL8> *mesh_rect=nullptr;
  Vf_GeneralMesh<OC_REAL8>* mesh_irreg=nullptr;
  mesh_rect = dynamic_cast< Vf_GridVec<OC_REAL8>* >(mesh);
  if(mesh_rect != nullptr) {
    meshtype=mt_rect;
  } else {
    mesh_irreg = dynamic_cast< Vf_GeneralMesh<OC_REAL8>* >(mesh);
    if(mesh_irreg != nullptr) {
      meshtype=mt_irreg;
    } else {
      return -1; // Unsupported mesh type
    }
  }

  try {
    switch(meshtype) {
    case mt_rect:
      pointcount=mesh_rect->GetSize();
      if(force_irreg) {
        ss << "# OOMMF: irregular mesh v1.0\n";
      } else {
        ss << "# OOMMF: rectangular mesh v1.0\n";
      }
      break;
    case mt_irreg:
    default:  // Safety
      pointcount=mesh_irreg->GetSize();
      ss << "# OOMMF: irregular mesh v1.0\n";
      break;
    }

    // Write header
    ss << "# Segment count: 1\n"
       << "# Begin: Segment\n"
       << "# Begin: Header\n";
    if(title==nullptr) {
      ss << "# Title: " << mesh->GetTitle() << "\n";
    } else {
      ss << "# Title: " << title << "\n";
    }
    if(desc==nullptr) desc=mesh->GetDescription();
    if(desc==nullptr || desc[0]=='\0') {
      ss << "# Desc: Ovf file created by class << class_doc.classname"
         << "v" << class_doc.revision
         << " ("<< class_doc.revdate << ")\n";
    } else {
      // Print out description, breaking at newlines as necessary.
      constexpr int desc_size_limit = 10000;
      /// Safety: Arbitrary limit to description field size. Adjust as
      /// necessary.
      int desc_size = 0;
      ss << "# Desc: ";
      const char* cptr = desc;
      do {
        if(*cptr == '\n') {
          ss << "\n# Desc: ";
        } else {
          ss << *cptr;
        }
      } while(*(++cptr) != '\0' && ++desc_size < desc_size_limit);
      ss << std::endl;
    }

    ss << std::setprecision(17)
       << std::defaultfloat;
    if(meshtype==mt_rect && !force_irreg) {
      Nb_Vec3<OC_REAL8> basept=mesh_rect->GetBasePoint();
      Nb_Vec3<OC_REAL8> gridstep=mesh_rect->GetGridStep();
      mesh_rect->GetSpatialDimensions(xdim,ydim,zdim);
      ss << "# meshtype: rectangular\n";
      const char *mu=mesh->GetMeshUnit();
      if(mu!=nullptr && mu[0]!='\0') {
        ss << "# meshunit: " << mu;
      } else {
        ss << "# meshunit: unknown";
      }
      ss << "\n# xbase: " << basept.x
         << "\n# ybase: " << basept.y
         << "\n# zbase: " << basept.z
         << "\n# xstepsize: " << gridstep.x
         << "\n# ystepsize: " << gridstep.y
         << "\n# zstepsize: " << gridstep.z
         << "\n# xnodes: " << xdim
         << "\n# ynodes: " << ydim
         << "\n# znodes: " << zdim;
    } else {
      Nb_Vec3<OC_REAL8> stephints;
      if(meshtype==mt_irreg)   stephints=mesh_irreg->GetStepHints();
      else if(meshtype==mt_rect) stephints=mesh_rect->GetGridStep();
      ss << "# meshtype: irregular\n";
      const char *mu=mesh->GetMeshUnit();
      if(mu!=nullptr && mu[0]!='\0') {
        ss << "# meshunit: " << mu;
      } else {
        ss << "# meshunit: unknown";
      }
      ss << "\n# pointcount: " << pointcount
         << "\n# xstepsize: " << stephints.x
         << "\n# ystepsize: " << stephints.y
         << "\n# zstepsize: " << stephints.z;
    }

    mesh->GetRange(range);
    mesh->GetBoundaryList(bdryline);

    Nb_Vec3<OC_REAL8> minpt,maxpt;
    range.GetExtremes(minpt,maxpt);
    ss << "\n# xmin: " << minpt.x
       << "\n# ymin: " << minpt.y
       << "\n# zmin: " << minpt.z
       << "\n# xmax: " << maxpt.x
       << "\n# ymax: " << maxpt.y
       << "\n# zmax: " << maxpt.z;

    if(!mesh->IsBoundaryFromData()) {
      ss << "\n# boundary: ";
      for(Nb_Vec3<OC_REAL8> *v=bdryline.GetFirst();
          v!=nullptr;v=bdryline.GetNext()) {
        ss << " " << v->x << " " << v->y << " " << v->z;
      }
    }

    // Note: OVF 1.x files allow only a single valueunit value
    std::vector<std::string> valueunits = mesh->GetValueUnits();
    const char* vu = (valueunits.size()>0 ? valueunits[0].c_str() : "");
    ss << "\n# valueunit: " << vu
       << "\n# valuemultiplier: " << mesh->GetValueMultiplier();

    OC_REAL8m minmaghint,maxmaghint;
    mesh->GetMagHints(minmaghint,maxmaghint);
    OC_REAL8m magscaling = mesh->GetValueMultiplier();
    if(magscaling>=1. || maxmaghint<DBL_MAX*magscaling) {
      ss << "\n# ValueRangeMinMag: " << minmaghint/magscaling
         << "\n# ValueRangeMaxMag: " << maxmaghint/magscaling;
    } else {
      ss << "\n# ValueRangeMinMag: " << 1e-8
         << "\n# ValueRangeMaxMag: " << 1.;
    }

    ss << "\n# End: Header\n";
    Tcl_WriteChars(channel,ss.str().c_str(),
                   static_cast<int>(ss.str().size()));
    ss.str(""); // Clear buffer

  } catch(...) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_OvfFileOutput","WriteMesh",
                          "Error writing OVF file header; disk full?"));
  }

  try {
    // Write data header
    if(datastyle==Vf_OvfDataStyle::vf_obin4) {
      OC_REAL4 check;
      Vf_OvfFileFormatSpecs::GetCheckValue(check);
      Tcl_WriteChars(channel, "# Begin: Data Binary 4\n", -1);
      if(Vf_OvfFileFormatSpecs::WriteBinary(channel,&check,1)) {
        throw 1; // Dummy throw; real exception thrown in catch(...) block.
      }
    } else if(datastyle==Vf_OvfDataStyle::vf_obin8) {
      OC_REAL8 check;
      Vf_OvfFileFormatSpecs::GetCheckValue(check);
      Tcl_WriteChars(channel, "# Begin: Data Binary 8\n", -1);
      if(Vf_OvfFileFormatSpecs::WriteBinary(channel,&check,1)) {
        throw 1; // Dummy throw; real exception thrown in catch(...) block.
      }
    } else if(datastyle==Vf_OvfDataStyle::vf_oascii) {
      Tcl_WriteChars(channel, "# Begin: Data Text\n", -1);
    }

    // Write data
    ss << std::showpoint; // Older versions of OOMMF used "%# .17g"
    /// as the data block format spec in OVF 1. Stream settings
    /// std::defaultfloat plus std::setprecision(17) mimic "%.17g", and
    /// std::showpoint keeps trailing zeros like "%#.17g", but there
    /// doesn't appear to be a stream equivalent for inserting a leading
    /// space on positive values (i.e., the space in "%# .17g"). So the
    /// output from older versions of OOMMF will be slightly different.
    if(meshtype==mt_rect && !force_irreg) {
      // Regular mesh
      OC_INDEX i,j,k;
      for(k=0;k<zdim;k++) for(j=0;j<ydim;j++) for(i=0;i<xdim;i++) {
        // Note: Arbitrary ValDim support provided by FetchThree(),
        // which expands or truncates as necessary to produce
        // exactly three values from the import mesh. (Note that the
        // OVF 1.x formats support 3-dimensional values only.)
        Nb_Vec3<OC_REAL8> v  = mesh_rect->FetchThree(i,j,k);
        if(datastyle==Vf_OvfDataStyle::vf_obin4) {
          OC_REAL4 buf[3];
          buf[0]=static_cast<OC_REAL4>(v.x);
          buf[1]=static_cast<OC_REAL4>(v.y);
          buf[2]=static_cast<OC_REAL4>(v.z);
          if(Vf_OvfFileFormatSpecs::WriteBinary(channel,buf,3)) {
            throw 1; // Dummy throw
          }
        } else if(datastyle==Vf_OvfDataStyle::vf_obin8) {
          std::array<OC_REAL8,3> vtmp = v.CopyArray();
          if(Vf_OvfFileFormatSpecs::WriteBinary(channel,vtmp.data(),3)) {
            throw 1; // Dummy throw
          }
        } else if(datastyle==Vf_OvfDataStyle::vf_oascii) {
          ss << v.x << " " << v.y << " " << v.z << "\n";
          Tcl_WriteChars(channel,ss.str().c_str(),
                         static_cast<int>(ss.str().size()));
          ss.str("");
        }
      }
    } else {
      // Irregular mesh
      Nb_LocatedVector<OC_REAL8> lv;
      std::unique_ptr<Vf_Mesh_Index> key;
      for(OC_INDEX index_code=mesh->GetFirstPt(key,lv);index_code;
          index_code=mesh->GetNextPt(key,lv)) {
        // Note: The Get{First,Last}Pt interface provides arbitrary
        // ValDim support by expanding or truncating the mesh values to
        // exactly 3 dimensions. (OVF 1.x formats support 3-dimensional
        // values only.)
        if(datastyle==Vf_OvfDataStyle::vf_obin4) {
          OC_REAL4 buf[6];
          buf[0] = OC_REAL4(lv.location.x);
          buf[1] = OC_REAL4(lv.location.y);
          buf[2] = OC_REAL4(lv.location.z);
          buf[3] = OC_REAL4(lv.value.x);
          buf[4] = OC_REAL4(lv.value.y);
          buf[5] = OC_REAL4(lv.value.z);
          if(Vf_OvfFileFormatSpecs::WriteBinary(channel,buf,6)) {
            throw 1; // Dummy throw
          }
        } else if(datastyle==Vf_OvfDataStyle::vf_obin8) {
          OC_REAL8 buf[6];
          buf[0] = lv.location.x;
          buf[1] = lv.location.y;
          buf[2] = lv.location.z;
          buf[3] = lv.value.x;
          buf[4] = lv.value.y;
          buf[5] = lv.value.z;
          if(Vf_OvfFileFormatSpecs::WriteBinary(channel,buf,6)) {
            throw 1; // Dummy throw
          }
        } else if(datastyle==Vf_OvfDataStyle::vf_oascii) {
          ss << lv.location.x << " "
                 << lv.location.y << " "
                 << lv.location.z << " "
                 << lv.value.x << " "
                 << lv.value.y << " "
                 << lv.value.z << "\n";
          Tcl_WriteChars(channel,ss.str().c_str(),
                         static_cast<int>(ss.str().size()));
          ss.str("");
        }
      }
    }

    // Write trailer
    if(datastyle==Vf_OvfDataStyle::vf_obin4) {
      Tcl_WriteChars(channel, "\n# End: Data Binary 4\n", -1);
    } else if(datastyle==Vf_OvfDataStyle::vf_obin8)  {
      Tcl_WriteChars(channel, "\n# End: Data Binary 8\n", -1);
    } else if(datastyle==Vf_OvfDataStyle::vf_oascii) {
      Tcl_WriteChars(channel, "# End: Data Text\n", -1);
    }
    Tcl_WriteChars(channel, "# End: Segment\n", -1);
  } catch(Oc_Exception& err) {
    Oc_AutoBuf caught_msg; err.ConstructMessage(caught_msg);
    Oc_AutoBuf rethrow_msg = "Error writing OVF file data block: ";
    rethrow_msg += caught_msg;
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_OvfFileOutput","WriteMesh",
                          rethrow_msg));
  } catch(...) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_OvfFileOutput","WriteMesh",
                          "Error writing OVF file data block; disk full?"));
  }

  return 0;
}

///////////////////////////////////////////////////////////////////////////
// Vf_VioFileOutput Class

const ClassDoc Vf_VioFileOutput::class_doc("Vf_VioFileOutput",
              "Michael J. Donahue (michael.donahue@nist.gov)",
              "1.0.0","25-Feb-1998");

OC_INT4m Vf_VioFileOutput::WriteMesh(const Vf_Mesh<OC_REAL8> *mesh,
                                     Tcl_Channel channel,const char *desc)
{ // Returns -1 if mesh type not supported,
  //          0 on success,
  //         >0 on other error.
#define MEMBERNAME "WriteMesh"

  OC_INDEX i,j,xdim,ydim,zdim;

  // Downcast mesh
  const Vf_GridVec<OC_REAL8>* mesh_rect
    = dynamic_cast< const Vf_GridVec<OC_REAL8>* >(mesh);
  if(mesh_rect == nullptr) {
    return -1; // Unsupported mesh type
  }

  mesh_rect->GetSpatialDimensions(xdim,ydim,zdim);
  if(zdim!=1) {
    ClassMessage(STDDOC,
                 "Error: Vio format is 2D spatial only");
    return -1; // Unsupported mesh type (Vio is 2D spatial only)
  }

  // Write header
  struct VioFileHeader {
    OC_BYTE    Magic[8];
    OC_REAL8   EndianTest;
    OC_INT4    Nx,Ny,Nz,dimen,dataoffset;
    OC_BYTE    Reserved[36];
    OC_BYTE    Note[448];
  };

  VioFileHeader fh;
  fh.Magic[0]='\0';    // Safety
  fh.Reserved[0]='\0'; // Safety
  fh.Note[0]='\0';     // Safety
  strncpy((char *)fh.Magic,"VecFil\x02",sizeof(fh.Magic));
  fh.EndianTest = 1.234;

  // Overflow check
  const OC_INT4 CHECKMAX = (~OC_UINT4(0))>>1;
  if(xdim>CHECKMAX || ydim>CHECKMAX || zdim>CHECKMAX) {
    ClassMessage(STDDOC,
                 "Overflow: Spatial dimension doesn't fit into OC_INT4");
    return -1;
  }

  fh.Nx=static_cast<OC_INT4>(xdim);
  fh.Nz=static_cast<OC_INT4>(ydim);
  fh.Ny=static_cast<OC_INT4>(zdim);  // Note swap of y & z
  fh.dimen=3;
  fh.dataoffset=sizeof(fh);

  for(i=0;static_cast<size_t>(i)<sizeof(fh.Reserved);i++) fh.Reserved[i]='\0';
  for(i=0;static_cast<size_t>(i)<sizeof(fh.Note);i++)     fh.Note[i]='\0';
  if(desc!=nullptr) strncpy((char *)fh.Note,desc,sizeof(fh.Note)-1);

  if(Nb_WriteChannel(channel,(char *)(&fh),OC_INDEX(sizeof(fh))) != sizeof(fh))
    return 1;

  // Write data
  // NB: Vio is 2D spatial and 3D value. Note the value coordinate
  //     change.
  OC_REAL8 arr[3];
  constexpr OC_INDEX bytecount = 3 * sizeof(OC_REAL8);
  for(i=0;i<xdim;i++) for(j=0;j<ydim;j++) {
    Nb_Vec3<OC_REAL8> v =  mesh_rect->FetchThree(i,j,0);
    arr[0]=v.x; arr[1]=-v.z; arr[2]=v.y;  // Change coord system
    if(Nb_WriteChannel(channel, (char *)arr, bytecount) != bytecount)
      return 1;
  }

  return 0;
#undef MEMBERNAME
}

///////////////////////////////////////////////////////////////////////////
// Vf_VioFileInput Class

const ClassDoc Vf_VioFileInput::class_doc("Vf_VioFileInput",
              "Michael J. Donahue (michael.donahue@nist.gov)",
              "1.0.0","19-Mar-1997");

const char* Vf_VioFileInput::file_type="VIO (.vio) Input File";

const Vf_FileInputID Vf_VioFileInput::id(Vf_VioFileInput::file_type,
                                         Vf_VioFileInput::IsType,
                                         Vf_VioFileInput::MakeNew,
                                         Vf_FileInput::RegisterChild);

Vf_VioFileInput::Vf_VioFileInput(const char *new_filename,
                                 FILE *new_infile,
                                 Tcl_Channel new_channel,
                                 const char *new_channelName)
  : Vf_FileInput(new_filename,new_infile,new_channel,new_channelName)
{
#define MEMBERNAME "Vf_VioFileInput"
  // Read header here
#undef MEMBERNAME
}

Vf_FileInput* Vf_VioFileInput::MakeNew(const char *new_filename,
                                       FILE *new_infile,
                                       Tcl_Channel new_channel,
                                       const char *new_channelName)
{
  return new Vf_VioFileInput(new_filename,new_infile,
                             new_channel,new_channelName);
}

OC_BOOL Vf_VioFileInput::IsType(const char *,
                             FILE *test_fptr,
                             Tcl_Channel,
                             const char *)
{
#define MEMBERNAME "IsType"
  const char *VecFileMagic02 = "VecFil\x02";
  char buf[8];
  if(fread(buf,1,8,test_fptr)==8
     && memcmp(VecFileMagic02,buf,8)==0) return 1;  // Match!
  return 0;
#undef MEMBERNAME
}

Vf_Mesh<OC_REAL8> *Vf_VioFileInput::NewMesh(int* baddata_status)
{
#define MEMBERNAME "NewMesh"

  // Non-finite floating point status check not supported
  if(baddata_status!=0) {
    *baddata_status = -1;
  }

  Vf_Mesh<OC_REAL8> *newmesh=NewRectGrid();
  if(newmesh==nullptr) newmesh=new Vf_EmptyMesh<OC_REAL8>();
  return newmesh;
#undef MEMBERNAME
}

Vf_GridVec<OC_REAL8> *Vf_VioFileInput::NewRectGrid()
{
#define MEMBERNAME "NewRectGrid"
  Vf_VioFile viofile;

  // NB: Value dimension for Vio files is always 3
  constexpr size_t filevaldim = 3;

  // Open file and get grid dimensions
  if(viofile.SetFilePtr(infile)!=0) return nullptr;
  OC_INDEX xsize,ysize,zsize;
  viofile.GetDimensions(xsize,ysize,zsize);
  // Set bounding box and boundary list
  // Note: Vio files sample at cell centers
  Nb_BoundingBox<OC_REAL8> data_range,total_range;
  data_range.Set(Nb_Vec3<OC_REAL8>(OC_REAL8(0.),OC_REAL8(0.),OC_REAL8(0.)),
                 Nb_Vec3<OC_REAL8>(OC_REAL8(xsize-1.),
                                   OC_REAL8(ysize-1.),OC_REAL8(zsize-1.)));
  total_range.Set(Nb_Vec3<OC_REAL8>(OC_REAL8(-0.5),
                                    OC_REAL8(-0.5),OC_REAL8(-0.5)),
                  Nb_Vec3<OC_REAL8>(OC_REAL8(xsize-0.5),
                                    OC_REAL8(ysize-0.5),OC_REAL8(zsize-0.5)));

  // Initialize mesh
  std::vector<std::string> dummy(filevaldim,"");
  std::unique_ptr< Vf_GridVec<OC_REAL8> > mesh =
    std::make_unique< Vf_GridVec<OC_REAL8> >
    (filevaldim,filename,filename,"vio file",
     nullptr,dummy,dummy,1.0,xsize,ysize,zsize,
     Nb_Vec3<OC_REAL8>(OC_REAL8(0.),
                       OC_REAL8(0.),OC_REAL8(0.)),
     Nb_Vec3<OC_REAL8>(OC_REAL8(1.),
                       OC_REAL8(1.),OC_REAL8(1.)),
     data_range,total_range,nullptr);

  // Fill grid
  if(viofile.FillArray(*mesh)!=0) {
    return nullptr; // mesh auto-destructs on return
  }

  // Set hint values from data span
  OC_REAL8m minhint,maxhint;
  mesh->GetValueMagSpan(minhint,maxhint);
  mesh->SetMagHints(minhint,maxhint);

  // NOTE: *infile is closed by base destructor

  return mesh.release();
#undef MEMBERNAME
}

///////////////////////////////////////////////////////////////////////////
// Vf_SvfFileInput Class

const ClassDoc Vf_SvfFileInput::class_doc("Vf_SvfFileInput",
              "Michael J. Donahue (michael.donahue@nist.gov)",
              "1.0.0","30-Aug-1997");

const char* Vf_SvfFileInput::file_type="Svf (.svf) Input File";

const Vf_FileInputID Vf_SvfFileInput::id(Vf_SvfFileInput::file_type,
                                         Vf_SvfFileInput::IsType,
                                         Vf_SvfFileInput::MakeNew,
                                         Vf_FileInput::RegisterChild);

Vf_SvfFileInput::Vf_SvfFileInput(const char *new_filename,
                                 FILE *new_infile,
                                 Tcl_Channel new_channel,
                                 const char *new_channelName)
  : Vf_FileInput(new_filename,new_infile,
                 new_channel,new_channelName)
{
#define MEMBERNAME "Vf_SvfFileInput"
#undef MEMBERNAME
}

Vf_SvfFileInput::~Vf_SvfFileInput()
{
#define MEMBERNAME "~Vf_SvfFileInput"
#undef MEMBERNAME
}

Vf_FileInput* Vf_SvfFileInput::MakeNew(const char *new_filename,
                                       FILE *new_infile,
                                       Tcl_Channel new_channel,
                                       const char *new_channelName)
{
#define MEMBERNAME "MakeNew"
  return new Vf_SvfFileInput(new_filename,new_infile,
                          new_channel,new_channelName);
#undef MEMBERNAME
}

OC_BOOL Vf_SvfFileInput::IsType(const char * test_filename,
                          FILE *,
                          Tcl_Channel,
                          const char *test_channelName)
{
#define MEMBERNAME "IsType"
  const char* CheckProcName="Vf_SvfIsType";
  const size_t cmdlen = strlen(CheckProcName)+strlen(test_filename)
                      + strlen(test_channelName)+3+16; // 16 for safety
  char *cmd=new char[cmdlen];
  snprintf(cmd,cmdlen,"%s [list %s] [list %s]",
          CheckProcName,test_filename,test_channelName);
  Tcl_Interp* interp=Oc_GlobalInterpreter();
  if(interp==nullptr) {
    throw(Oc_Exception(-1,STDDOC,"Tcl interpretor not initialized"));
  }
  Tcl_InterpState saved = Tcl_SaveInterpState(interp, TCL_OK);
  int return_code=Tcl_Eval(interp,cmd);
  if(return_code!=TCL_OK) NonFatalError(STDDOC,"Error in Tcl proc %s: %s",
                                        cmd,Tcl_GetStringResult(interp));
  delete[] cmd;
  int rescode = atoi(Tcl_GetStringResult(interp));
  Tcl_RestoreInterpState(interp, saved);
  if(rescode != 0) return 1;
  return 0;
#undef MEMBERNAME
}

Vf_Mesh<OC_REAL8> *Vf_SvfFileInput::NewMesh(int* baddata_status)
{
#define MEMBERNAME "NewMesh"

  // NB: Value dimension for Svf files is always 3
  constexpr size_t filevaldim = 3;

  // Non-finite floating point status check not supported
  if(baddata_status!=0) {
    *baddata_status = -1;
  }

  // Initialize mesh, using filename as default title.
  std::vector<std::string> dummy(filevaldim,"");
  mesh=new Vf_GeneralMesh<OC_REAL8>(filevaldim,filename,filename,
                                      "svf file",nullptr,dummy,dummy,1.0);
  mesh->ResetMesh();

  Tcl_Interp* interp=Oc_GlobalInterpreter();
  if(interp==nullptr) {
    throw(Oc_Exception(-1,STDDOC,"Tcl interpretor not initialized"));
  }

  // If needed, register Vf_SvfFileInputTA with interpreter.
  Tcl_CmdInfo info;
  Tcl_InterpState saved = Tcl_SaveInterpState(interp, TCL_OK);
  if(!Tcl_GetCommandInfo(interp, "Vf_SvfFileInputTA",&info)) {
    // Command not registered
    Oc_RegisterCommand(interp,"Vf_SvfFileInputTA",
                       Vf_SvfFileInputTA);
  }

  // Call Tcl proc to read file and stick data into mesh
  const char* ReadProcName="Vf_SvfRead";

  char *ascii_this=new char[Omf_AsciiPtr::GetAsciiSize()];
  Omf_AsciiPtr::PtrToAscii(this,ascii_this);
  /// ascii_this is an Ascii-ified
  size_t cmdlen=strlen(ReadProcName)+strlen(channelName)
                     +strlen(ascii_this)+3+16;  // 16 for safety
  char *cmd=new char[cmdlen];
  snprintf(cmd,cmdlen,"%s %s %s",ReadProcName,channelName,ascii_this);
  delete[] ascii_this;
  cmd[cmdlen-1]='\0';  // Safety
  int return_code=Tcl_Eval(interp,cmd);
  if(return_code!=TCL_OK) {
    NonFatalError(STDDOC,"Error in Tcl proc \"%s\": %s",
                  cmd,Tcl_GetStringResult(interp));
    Tcl_RestoreInterpState(interp, saved);
    delete[] cmd;
    delete mesh;
    return new Vf_EmptyMesh<OC_REAL8>();
  }
  Tcl_RestoreInterpState(interp, saved);

  if(mesh->GetSize()<1) {
    ClassMessage(STDDOC,"No valid data in file %s",
                  (const char *)filename);
    delete[] cmd;
    delete mesh;
    return new Vf_EmptyMesh<OC_REAL8>();

  }
  delete[] cmd;

  // With respect to boundary specification, SVF files currently
  // (6-2001) only support Boundary-XY, which leaves the z-coordinate
  // unspecified.  So check to see if a boundary has been set, and if
  // so adjust its z-value to be in the middle of the data range.
  if(!mesh->IsBoundaryFromData()) {
    Nb_BoundingBox<OC_REAL8> datarange;
    mesh->GetDataRange(datarange);
    Nb_Vec3<OC_REAL8> minpt,maxpt;
    datarange.GetExtremes(minpt,maxpt);
    OC_REAL8m zmid=(minpt.z+maxpt.z)/2.0;

    Nb_List< Nb_Vec3<OC_REAL8> > bdry;
    mesh->GetBoundaryList(bdry);

    Nb_Vec3<OC_REAL8> *vptr;
    Nb_List_Index< Nb_Vec3<OC_REAL8> > key;
    for(vptr=bdry.GetFirst(key);vptr!=nullptr;vptr=bdry.GetNext(key)) {
      vptr->z=zmid;
    }

    mesh->SetBoundaryList(bdry);
  }

  // Do post-import mesh processing
  mesh->SortPoints();

  // Set hint values from data span
  OC_REAL8m minhint,maxhint;
  mesh->GetValueMagSpan(minhint,maxhint);
  mesh->SetMagHints(minhint,maxhint);

  // All done!
  return (Vf_Mesh<OC_REAL8>*)mesh;
#undef MEMBERNAME
}

// Routine registered with Tcl interpreter for accessing
// Vf_SvfFileInput functions from Tcl scripts.
int Vf_SvfFileInputTA(ClientData,Tcl_Interp *interp,
                       int argc,const char** argv)
{
  static char buf[SCRATCH_BUF_SIZE];
  Tcl_ResetResult(interp);
  if(argc<3) {
    snprintf(buf,sizeof(buf),
             "Vf_SvfFileInputTA must be called with"
             " at least 2 arguments: <subcommand> <sfi_id> [parameters]"
             " (%d arguments passed)",argc-1);
    Tcl_AppendResult(interp,buf,(char *)nullptr);
    return TCL_ERROR;
  }

  Vf_SvfFileInput *sfip=(Vf_SvfFileInput *)Omf_AsciiPtr::AsciiToPtr(argv[2]);
  if(sfip==nullptr || strcmp(sfip->class_doc.classname,"Vf_SvfFileInput")!=0) {
    snprintf(buf,sizeof(buf),
             "Sfip (%s -> %p) invalid ptr handle",argv[2],sfip);
    Tcl_AppendResult(interp,buf,(char *)nullptr);
    return TCL_ERROR;
  }

  // Switch based on sub-command parameter.  Each if-block fills
  // the result as appropriate, and returns TCL_OK from
  // inside the block.  The fall through case at the bottom
  // handles undefined sub-commands (and returns TCL_ERROR).

  if(strcmp(argv[1],"processline")==0) {          // Process line
    // The processline subcommand returns as the result a "1"
    // on a valid data line (and modifies the import string), a "0"
    // on a comment line (and leaves the import string unchanged),
    // and "-1" otherwise.  In the last case the import string will
    // most likely be altered, as in the valid data case.  At the
    // C level, TCL_OK is returned in all 3 cases.
    //  If line is a valid data line, then the input is passed into
    // the mesh, in the same manner as the addpoint subcommand.
    if(argc!=4) {
      snprintf(buf,sizeof(buf),
               "processline subcommand requires 2 parameters:"
              " mesh_id line; %d passed",argc-2);
      Tcl_AppendResult(interp,buf,(char *)nullptr);
      return TCL_ERROR;
    }

    // See if this is a data line or a comment
    Tcl_DString copy;
    Tcl_DStringInit(&copy);
    Tcl_DStringAppend(&copy, argv[3], -1);
    char* line_ptr=Tcl_DStringValue(&copy);
    char* data_ptr=line_ptr+strspn(line_ptr," \t");
    /// Skip leading whitespace
    if(*data_ptr=='#') { // Comment line
      Tcl_AppendResult(interp,"0",(char *)nullptr);
      return TCL_OK;
    }
    // Work under the assumption that this is a valid data line.
    OC_REAL8m data[6];
    int i=0;
    char* nexttoken=data_ptr;
    data_ptr=Nb_StrSep(&nexttoken," \t");
    while(i<6 && data_ptr!=nullptr && *data_ptr!='#') {
      data[i++]=Nb_Atof(data_ptr);
      data_ptr=Nb_StrSep(&nexttoken," \t");
    }
    Tcl_DStringFree(&copy);
    if(i<5) {
      // Bad data line
      Tcl_AppendResult(interp,"-1",(char *)nullptr);
      return TCL_OK;
    }

    // Apparently a valid line.  Copy the 5 or 6 values into a
    // LocatedVector and stick it into mesh.  These should be in the
    // order "x y z mx my mz", but some older files (version Svf-01)
    // may have only "x y mx my mz".
    std::vector<OC_REAL8> locval;
    if(i==5) {
      locval.push_back(data[0]);
      locval.push_back(data[1]);
      locval.push_back(0.0);
      locval.push_back(data[2]);
      locval.push_back(data[3]);
      locval.push_back(data[4]);
    } else {
      locval.push_back(data[0]);
      locval.push_back(data[1]);
      locval.push_back(data[2]);
      locval.push_back(data[3]);
      locval.push_back(data[4]);
      locval.push_back(data[5]);
    }
    sfip->mesh->AddPoint(locval);
    Tcl_AppendResult(interp,"1",(char *)nullptr);
    return TCL_OK;
  }
  else if(strcmp(argv[1],"addpoint")==0) {        // Add Point
    if(argc!=9) {
      snprintf(buf,sizeof(buf),
               "addpoint subcommand requires 7 parameters:"
               " mesh_id x y z mx my mz; %d passed",argc-2);
      Tcl_AppendResult(interp,buf,(char *)nullptr);
      return TCL_ERROR;
    }

    std::vector<OC_REAL8> locval {
      std::stod(argv[3]), std::stod(argv[4]), std::stod(argv[5]),
      std::stod(argv[6]), std::stod(argv[7]), std::stod(argv[8])
    };

    // Enter data into mesh
    sfip->mesh->AddPoint(locval);
    return TCL_OK;
  }
  else if(strcmp(argv[1],"getpointcount")==0) {   // Get Point Count
    if(argc!=3) {
      snprintf(buf,sizeof(buf),
               "getpointcount subcommand requires 1 parameter:"
               " mesh_id ; %d passed",argc-2);
      Tcl_AppendResult(interp,buf,(char *)nullptr);
      return TCL_ERROR;
    }
    // Query mesh
    snprintf(buf,sizeof(buf),
             "%ld",long(sfip->mesh->GetSize()));
    Tcl_AppendResult(interp,buf,(char *)nullptr);
    return TCL_OK;
  }
  else if(strcmp(argv[1],"setbdry")==0) {         // Set Boundary
    Nb_List< Nb_Vec3<OC_REAL8> > boundary_list;
    if(argc>=4) { // Non-blank list
      char *pointstr=Tcl_Concat(argc-3,argv+3);
      Nb_Vec3<OC_REAL8> v;  char* cptr;
      char* nexttoken=pointstr;
      cptr=Nb_StrSep(&nexttoken," \t\n\r\f");
      while(cptr!=nullptr) {
        v.x=OC_REAL8(Nb_Atof(cptr));
        cptr=Nb_StrSep(&nexttoken," \t\n\r\f");
        if(cptr!=nullptr) {
          v.y=OC_REAL8(Nb_Atof(cptr));
          v.z=OC_REAL8(0.0);
          boundary_list.Append(v); // Add point to list
        }
        else {
          Tcl_Free(pointstr);
          snprintf(buf,sizeof(buf),
                   "setbdry subcommand requires x y pairs;"
                  " %" OC_INDEX_MOD "d values passed.",
                  2*boundary_list.GetSize()+1);
          Tcl_AppendResult(interp,buf,(char *)nullptr);
          return TCL_ERROR;
        }
        cptr=Nb_StrSep(&nexttoken," \t\n\r\f");
      }
      Tcl_Free(pointstr);
    }
    sfip->mesh->SetBoundaryList(boundary_list);
    return TCL_OK;
  }
  else if(strcmp(argv[1],"stephints")==0) {       // Grid step hints
    if(argc<4 || argc>6) {
      snprintf(buf,sizeof(buf),
              "addpoint subcommand requires 2-4 parameters:"
              " mesh_id xstep [ystep [zstep]];  %d passed",argc-2);
      Tcl_AppendResult(interp,buf,(char *)nullptr);
      return TCL_ERROR;
    }
    Nb_List< Nb_Vec3<OC_REAL8> > step_list;
    char *pointstr=Tcl_Concat(argc-3,argv+3);
    Nb_Vec3<OC_REAL8> step(OC_REAL8(0.),OC_REAL8(0.),OC_REAL8(0.));
    char* cptr;
    char* nexttoken=pointstr;
    cptr=Nb_StrSep(&nexttoken," \t\n\r\f");
    if(cptr!=nullptr) {
      step.x=OC_REAL8(Nb_Atof(cptr));
      cptr=Nb_StrSep(&nexttoken," \t\n\r\f");
      if(cptr==nullptr) { step.y=step.z=step.x; }
      else {
        step.y=OC_REAL8(Nb_Atof(cptr));
        cptr=Nb_StrSep(&nexttoken," \t\n\r\f");
        if(cptr!=nullptr) {
          step.z=OC_REAL8(Nb_Atof(cptr));
        }
      }
    }
    Tcl_Free(pointstr);
    sfip->mesh->SetStepHints(step);
    return TCL_OK;
  }
  else if(strcmp(argv[1],"settitle")==0) {       // Set title
    if(argc!=4) {
      snprintf(buf,sizeof(buf),
              "settitle subcommand requires 2 parameters:"
              " mesh_id title;  %d passed",argc-2);
      Tcl_AppendResult(interp,buf,(char *)nullptr);
      return TCL_ERROR;
    }
    sfip->mesh->SetMeshTitle(argv[3]);
    return TCL_OK;
  }

  // If we reach here, we didn't get a valid command!
  snprintf(buf,sizeof(buf),
          "Illegal subcommand (%s); Should be"
          " \"processline\", \"addpoint\", \"getpointcount\","
          " \"setbdry\",  or \"stephints\"",
          argv[1]);
  Tcl_AppendResult(interp,buf,(char *)nullptr);
  return TCL_ERROR;
}

////////////////////////////////////////////////////////////////////////
// Classes for OVF 2.0

////////////////////////////////////////////////////////////////////////
// Vf_Ovf20FileHeader

OC_BOOL Vf_Ovf20FileHeader::IsValidGeom(std::string& errmsg) const
{
  errmsg.clear();
  if(!meshtype.IsSet()) errmsg += std::string(" No mesh type :");
  if(!meshunit.IsSet()) errmsg += std::string(" No mesh unit :");
  if(!xmin.IsSet())     errmsg += std::string(" xmin not set :");
  if(!ymin.IsSet())     errmsg += std::string(" ymin not set :");
  if(!zmin.IsSet())     errmsg += std::string(" zmin not set :");
  if(!xmax.IsSet())     errmsg += std::string(" xmax not set :");
  if(!ymax.IsSet())     errmsg += std::string(" ymax not set :");
  if(!zmax.IsSet())     errmsg += std::string(" zmax not set :");

  // Check mesh type specific fields
  if(meshtype.Value() == Vf_Ovf20_MeshType::vf_ovf20mesh_rectangular) {
    if(!xbase.IsSet())     errmsg += std::string(" xbase not set :");
    if(!ybase.IsSet())     errmsg += std::string(" ybase not set :");
    if(!zbase.IsSet())     errmsg += std::string(" zbase not set :");
    if(!xnodes.IsSet())    errmsg += std::string(" xnodes not set :");
    if(!ynodes.IsSet())    errmsg += std::string(" ynodes not set :");
    if(!znodes.IsSet())    errmsg += std::string(" znodes not set :");
    if(!xstepsize.IsSet()) errmsg += std::string(" xstepsize not set :");
    if(!ystepsize.IsSet()) errmsg += std::string(" ystepsize not set :");
    if(!zstepsize.IsSet()) errmsg += std::string(" zstepsize not set :");
    if(pointcount.IsSet()) {
      errmsg += std::string(" pointcount set for rectangular mesh :");
    }
  } else if(meshtype.Value() == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular) {
    if(xbase.IsSet())  errmsg+=std::string(" xbase set for irregular mesh :");
    if(ybase.IsSet())  errmsg+=std::string(" ybase set for irregular mesh :");
    if(zbase.IsSet())  errmsg+=std::string(" zbase set for irregular mesh :");
    if(xnodes.IsSet()) errmsg+=std::string(" xnodes set for irregular mesh :");
    if(ynodes.IsSet()) errmsg+=std::string(" ynodes set for irregular mesh :");
    if(znodes.IsSet()) errmsg+=std::string(" znodes set for irregular mesh :");
    if(!pointcount.IsSet()) errmsg+=std::string(" pointcount not set :");
  } else {
    errmsg += std::string("Invalid meshtype :");
  }

  // Sanity checks
  if(pointcount.IsSet() && pointcount.Value()<0) {
    errmsg += std::string(" pointcount < 0 :");
  }
  if(xnodes.IsSet() && xnodes.Value()<0) errmsg+=std::string(" xnodes < 0 :");
  if(ynodes.IsSet() && ynodes.Value()<0) errmsg+=std::string(" ynodes < 0 :");
  if(znodes.IsSet() && znodes.Value()<0) errmsg+=std::string(" znodes < 0 :");
  // Note: {x,y,z}stepsize are allowed to be positive, zero, or negative

  return errmsg.empty();
}

OC_BOOL Vf_Ovf20FileHeader::IsValid(std::string& errmsg) const
{
  errmsg.clear();
  // File version set?
  if(ovfversion == Vf_OvfFileVersion::vf_ovf_invalid) {
    errmsg += std::string("Bad version");
    return false;
  }

  // Check that fields required for all files are set
  if(!title.IsSet())       errmsg += std::string(" No title :");
  if(!valuedim.IsSet())    errmsg += std::string(" valuedim not set :");
  if(!valuelabels.IsSet()) errmsg += std::string(" valuelabels not set :");
  if(!valueunits.IsSet())  errmsg += std::string(" valueunits not set :");

  // Sanity checks
  if(valuedim.Value()<1) {
    errmsg += std::string(" valuedim<1 :");
  } else {
    if(valuelabels.Value().size() != 1 &&
       valuelabels.Value().size() != static_cast<size_t>(valuedim.Value())) {
      errmsg += " valuelabels length "
              + std::to_string(valuelabels.Value().size())
              + " doesn't match valuedim "
              + std::to_string(valuedim.Value()) +" :";
    }
    if(valueunits.Value().size()!=1 &&
       valueunits.Value().size() != static_cast<size_t>(valuedim.Value())) {
      errmsg += " valueunits length "
              + std::to_string(valueunits.Value().size())
              + " doesn't match valuedim "
              + std::to_string(valuedim.Value()) +" :";
    }
  }

  // Check geometry
  std::string tmperrmsg;
  IsValidGeom(tmperrmsg); // Note: IsValidGeom clears errmsg import
  errmsg += tmperrmsg;

  return errmsg.empty();
}

void Vf_Ovf20FileHeader::CollapseHeaderLine(char* line) const
{ // Strips spaces and convert to lowercase
  char* cptr1;
  const char* cptr2;
  cptr2 = cptr1 = line;
  while(*cptr2 != '\0') {
    if(!isspace(*cptr2)) *(cptr1++) = (char)tolower(*cptr2);
    ++cptr2;
  }
  *cptr1='\0';
}

int
Vf_Ovf20FileHeader::ParseHeaderLine
(char* line, // NB: This routine may modify line
 std::string& field,
 std::string& value) const
{ // Returns 0 on success, 1 on error.  If the line is a comment or
  // empty line, then field.size() will be 0.  "field" value is
  // converted to lowercase, and all non-alphanumeric characters are
  // removed.  Value string has outer whitespace removed.  As a
  // convenience, if field is "begin" or "end", then the value string
  // is converted to lowercase.
  //
  // Note 1: Import line is used as workspace, and will likely
  //    be modified by this routine.
  //
  // Note 2: This code is mostly cribbed from
  //    Vf_OvfFileInput::ParseContentLine
  //                     (const Nb_DString &buf,
  //                      Nb_DString &field,Nb_DString &value);
  //
  field="";  value="";  // Default return values

  // Tokenize workspace
  char *fieldstart=strchr(line,'#');
  if(fieldstart==nullptr) return 0;  // Possibly illegal line, but assume blank
  fieldstart++;
  if(*fieldstart=='#') return 0;  // Comment line; treat as blank
  char *valuestart=strchr(fieldstart,':');
  if(valuestart==nullptr) return 0;  // Possibly illegal line, but assume blank
  *valuestart='\0'; valuestart++;

  // Collapse field string (remove all non alpha-numeric characters) and
  // convert to lowercase.
  char *cptr1,*cptr2;
  cptr1=cptr2=fieldstart;
  while(*cptr2!='\0') {
    if(isalnum(*cptr2)) *(cptr1++) = (char)tolower(*cptr2);
    cptr2++;
  }
  *cptr1='\0';
  field=fieldstart;

  // Skip leading whitespace in value string
  while(*valuestart!='\0' && isspace(*valuestart)) valuestart++;

  // Strip trailing comment (if any).
  cptr1=valuestart;
  while((cptr1=strchr(cptr1,'#'))!=nullptr) if(*(++cptr1)=='#') break;
  if(cptr1!=nullptr) *(cptr1-1)='\0';

  // Strip trailing whitespace
  cptr1=strchr(valuestart,'\0');
  while(cptr1>valuestart && isspace(*(--cptr1))) (*cptr1)='\0';

  // If field is "begin" or "end", then convert value to lowercase
  // and strip whitespace
  if(field.compare("begin")==0 || field.compare("end")==0) {
    cptr1=cptr2=valuestart;
    while(*cptr2!='\0') {
      if(isalnum(*cptr2)) *(cptr1++) = (char)tolower(*cptr2);
      cptr2++;
    }
    *cptr1='\0';
  }

  value=valuestart;
  return 0;
}

void Vf_Ovf20FileHeader::ReadTextFloat
(Tcl_Channel inchan,
 OC_REAL8m& value,
 unsigned char& nextbyte)
{ // Reads one floating point value as text from inchan.  Returns the
  // read value in the export val, and returns the first succeeding byte
  // in nextbyte.  Leading whitespace and comments are silently skipped.
  // This routine is based on the older Vf_OvfFileInput::ReadTextVec3f
  // code.  An exception is thrown if a floating point value cannot be
  // read.

  static unsigned char buf[SCRATCH_BUF_SIZE];
  unsigned char ch;

  // Skip leading white space and comments
  while(1) {
    if(Tcl_Read(inchan,(char*)&ch,1)<1) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,
                            "Vf_Ovf20FileHeader","ReadTextFloat",
                            "Premature end-of-file or other read error."));
    }
    if(ch=='#') {
      // Comment; read to end of line
      do {
        if(Tcl_Read(inchan,(char*)&ch,1)<1) {
          OC_THROW(Oc_Exception(__FILE__,__LINE__,
                                "Vf_Ovf20FileHeader","ReadTextFloat",
                                "Premature end-of-file or other read error"
                                " while reading comment line."));
        }
      } while(ch!='\n');
      continue;
    }
    // Non-comment white-space check
    if(isspace(ch)) continue;
    // Otherwise, should be data.
    break;
  }

  // Fill buffer with data up to next white space character
  size_t bufindex=0;
  do {
    if(ch=='d' || ch=='D') ch='e';  // Convert FORTRAN 'd' exponent
    buf[bufindex++]=ch;             // designator to C 'e' designator
    if(Tcl_Read(inchan,(char*)&ch,1)<1) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,
                            "Vf_Ovf20FileHeader","ReadTextFloat",
                            "Premature end-of-file or other read error "
                            "while reading data value."));
    }
  } while(!isspace(ch) && bufindex<SCRATCH_BUF_SIZE-1);
  if(bufindex>=SCRATCH_BUF_SIZE-1) {
    // Single data elt too big to fit in buffer?!
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","ReadTextFloat",1024,
                          "Bad data in file; single floating point"
                          " value >%d characters long.",
                          SCRATCH_BUF_SIZE-1));
  }
  buf[bufindex]='\0';
  nextbyte = ch;

  // Convert to floating point and store
  unsigned char* endptr;
  value = Nb_Strtod(buf,&endptr);
  if( (endptr-buf) != static_cast<std::ptrdiff_t>(bufindex) ) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
             "Vf_Ovf20FileHeader","ReadTextFloat",1024+SCRATCH_BUF_SIZE,
             "Non-numeric data ->%s<- in data block of input file",
             buf));
  }

}

void Vf_Ovf20FileHeader::ReadHeader
(Tcl_Channel inchan)
{ // Fills header fields from file.  Throws an exception
  // if the file has improper structure, reaches EOF
  // before the "# End Header" marker, or if the resulting
  // header is not valid (as determined by IsValid()).
  Tcl_DString linebuf;
  Tcl_DStringInit(&linebuf);
  char* cptr;
  std::string field,value;
  std::string origline; // Copy of line as read, for error messages (if needed)

  //////////////////////////////////////////////////////////////////////
  // Read outer wrapper lines.

  // File ID line
  if(Tcl_Gets(inchan,&linebuf)<0) {
    Tcl_DStringFree(&linebuf);
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","ReadHeader",
                          "Empty or unreadable file."));
  }
  cptr = Tcl_DStringValue(&linebuf);
  CollapseHeaderLine(cptr);
  if(strcmp(cptr,"#oommfovf2.0")!=0) {
    Tcl_DStringFree(&linebuf);
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","ReadHeader",
                          "Bad identifier (first) line."));
  }
  ovfversion = Vf_OvfFileVersion::vf_ovf_20;

  // Segment count line
  do {
    Tcl_DStringSetLength(&linebuf,0);
    if(Tcl_Gets(inchan,&linebuf)<0) {
      Tcl_DStringFree(&linebuf);
      OC_THROW(Oc_Exception(__FILE__,__LINE__,
                            "Vf_Ovf20FileHeader","ReadHeader",
                            "Premature EOF reading header."));
    }
    cptr = Tcl_DStringValue(&linebuf);
    CollapseHeaderLine(cptr);
  } while(cptr[0]=='\0' ||
          (cptr[0]=='#' && (cptr[1]=='\0' || cptr[1]=='#')));
  /// Skip empty lines and comment lines
  if(strcmp(cptr,"#segmentcount:1")!=0) {
    Tcl_DStringFree(&linebuf);
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","ReadHeader",
                          "Bad Segment count line."));
  }

  // Begin: Segment
  do {
    Tcl_DStringSetLength(&linebuf,0);
    if(Tcl_Gets(inchan,&linebuf)<0) {
      Tcl_DStringFree(&linebuf);
      OC_THROW(Oc_Exception(__FILE__,__LINE__,
                            "Vf_Ovf20FileHeader","ReadHeader",
                            "Premature EOF reading header."));
    }
    ParseHeaderLine(Tcl_DStringValue(&linebuf),field,value);
  } while(field.size()==0); // Skip empty lines and comment lines
  if(field.compare("begin")!=0 || value.compare("segment")!=0) {
    Tcl_DStringFree(&linebuf);
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","ReadHeader",
                          "Bad Begin: Segment line."));
  }

  // Begin: Header
  do {
    Tcl_DStringSetLength(&linebuf,0);
    if(Tcl_Gets(inchan,&linebuf)<0) {
      Tcl_DStringFree(&linebuf);
      OC_THROW(Oc_Exception(__FILE__,__LINE__,
                            "Vf_Ovf20FileHeader","ReadHeader",
                            "Premature EOF reading header."));
    }
    ParseHeaderLine(Tcl_DStringValue(&linebuf),field,value);
  } while(field.size()==0); // Skip empty lines and comment lines
  if(field.compare("begin")!=0 || value.compare("header")!=0) {
    Tcl_DStringFree(&linebuf);
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","ReadHeader",
                          "Bad Begin: Header line."));
  }

  //////////////////////////////////////////////////////////////////////
  // Read field-value lines.
  while(1) {
    do {
      Tcl_DStringSetLength(&linebuf,0);
      if(Tcl_Gets(inchan,&linebuf)<0) {
        Tcl_DStringFree(&linebuf);
        OC_THROW(Oc_Exception(__FILE__,__LINE__,
                              "Vf_Ovf20FileHeader","ReadHeader",
                              "Premature EOF reading header."));
      }
      cptr = Tcl_DStringValue(&linebuf);
      origline = cptr;
      ParseHeaderLine(cptr,field,value);
    } while(field.size()==0); // Skip empty lines and comment lines

    if(field.compare("end")==0) {
      if(value.compare("header")==0) break;  // End: Header found
      std::string errmsg = "Invalid header line: ";
      errmsg += origline;
      Tcl_DStringFree(&linebuf);
      OC_THROW(Oc_Exception(__FILE__,__LINE__,
                            "Vf_Ovf20FileHeader","ReadHeader",
                            errmsg.c_str()));
    }

    // Otherwise, we have what appears to be a valid field-value line

    if(field.compare("desc")==0) {
      // Special case handling for "descriptor" lines
      std::string tmp;
      if(desc.IsSet()) {
        desc.WriteToString(tmp);
        desc.Clear();
        tmp += "\n";
      }
      tmp += value;
      desc.SetFromString(tmp.c_str());
      continue;
    }

    std::vector<Vf_Ovf20FieldWrap*>::iterator it;
    for(it = field_list.begin() ; it!= field_list.end() ; ++it) {
      if(field.compare((*it)->GetName())!= 0) continue;
      if((*it)->IsSet()) {
        std::string errmsg = std::string("Header field ")
          + field + std::string(" set more than once.");
        Tcl_DStringFree(&linebuf);
        OC_THROW(Oc_Exception(__FILE__,__LINE__,
                              "Vf_Ovf20FileHeader","ReadHeader",
                              errmsg.c_str()));
      }
      (*it)->SetFromString(value.c_str());
      break;
    }
    if( it == field_list.end() ) {
      std::string errmsg = std::string("Unrecognized header field: ")
        + field;
      Tcl_DStringFree(&linebuf);
      OC_THROW(Oc_Exception(__FILE__,__LINE__,
                            "Vf_Ovf20FileHeader","ReadHeader",
                            errmsg.c_str()));
    }
  }
  Tcl_DStringFree(&linebuf);

  //////////////////////////////////////////////////////////////////////
  // Header successfully read, up to "# End: Header" line.
  // Check for validity.
  if(!IsValid()) {
    std::string errmsg = "Invalid segment header.";
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","ReadHeader",
                          errmsg.c_str()));
  }
}

// Vf_Ovf20FileHeader::ReadData interleaves data from a channel into a
// collection of OC_REAL8m arrays, as indicated by the data_array
// parameter.  The data_array elements must have their data set to
// compatible values before calling --- call ReadHeader first to get
// the necessary info.
void
Vf_Ovf20FileHeader::ReadData
(Tcl_Channel inchan,
 const std::vector<Vf_Ovf20VecArray>& data_array,
 const Vf_Ovf20VecArray* node_locations) const
{
  // node_locations must be non-null for irregular grids

  // Check that data_array structure is consistent with file header
  const OC_INDEX data_array_count = static_cast<OC_INDEX>(data_array.size());
  const OC_INDEX data_array_length = data_array[0].array_length;
  if(data_array_count<1 || data_array_length<1) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","ReadData",
                          "No memory allocated to hold data."));
  }
  OC_INDEX data_array_dimension = 0;
  for(OC_INDEX i=0;i<data_array_count;++i) {
    data_array_dimension += data_array[i].vector_dimension;
    if(data_array_length != data_array[i].array_length) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,
                            "Vf_Ovf20FileHeader","ReadData",
                            "Inconsistent allocated data array lengths"));
    }
  }

  const OC_INDEX veclen = valuedim.Value();
  if(veclen != data_array_dimension) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
       "Vf_Ovf20FileHeader","ReadData",
       "Allocated data dimension doesn't match"
       " dimension specified in header"));
  }


  OC_INDEX nodecount = 0;
  const Vf_Ovf20_MeshType input_meshtype = meshtype.Value();
  if(input_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_rectangular) {
    nodecount = xnodes.Value() * ynodes.Value() * znodes.Value();
  } else if(input_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular) {
    nodecount = pointcount.Value();
  } else {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","ReadData",
                          "Unrecognized mesh type."));
  }
  if(nodecount != data_array_length) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
       "Vf_Ovf20FileHeader","ReadData",
       "Allocated data length doesn't match node count specified in header"));
  }

  if(!node_locations &&
     input_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","ReadData",
                          "No node_location storage specified."));
  }
  if(node_locations) {
    if(node_locations->vector_dimension != 3
       || node_locations->array_length != nodecount
       || node_locations->data == 0) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,
                            "Vf_Ovf20FileHeader","ReadData",
                            "Invalid node_location import."));
    }
  }

  // If node_location fill is requested (i.e., node_locations != nullptr),
  // and if the mesh type is regular, then fill node_location with
  // locations computed out of the header information --- otherwise,
  // node_location is filled farther below from file data.
  if(node_locations &&
     input_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_rectangular) {
    OC_INDEX istop = xnodes.Value();
    OC_INDEX jstop = ynodes.Value();
    OC_INDEX kstop = znodes.Value();
    const OC_REAL8m x0 = static_cast<OC_REAL8m>(xbase.Value());
    const OC_REAL8m y0 = static_cast<OC_REAL8m>(ybase.Value());
    const OC_REAL8m z0 = static_cast<OC_REAL8m>(zbase.Value());
    const OC_REAL8m xstep = static_cast<OC_REAL8m>(xstepsize.Value());
    const OC_REAL8m ystep = static_cast<OC_REAL8m>(ystepsize.Value());
    const OC_REAL8m zstep = static_cast<OC_REAL8m>(zstepsize.Value());
    OC_REAL8m* loc = node_locations->data;
    for(OC_INDEX k=0;k<kstop;++k) {
      const OC_REAL8m z = z0 + k*zstep;
      for(OC_INDEX j=0;j<jstop;++j) {
        const OC_REAL8m y = y0 + j*ystep;
        for(OC_INDEX i=0;i<istop;++i) {
          const OC_REAL8m x = x0 + i*xstep;
          loc[0] = x; loc[1] = y; loc[2] = z;
          loc += 3;
        }
      }
    }
  }

  // Read data header
  Vf_OvfDataStyle datastyle = Vf_OvfDataStyle::vf_oinvalid;
  Tcl_DString linebuf;
  std::string field,value;
  Tcl_DStringInit(&linebuf);
  do {
    Tcl_DStringSetLength(&linebuf,0);
    if(Tcl_Gets(inchan,&linebuf)<0) {
      Tcl_DStringFree(&linebuf);
      OC_THROW(Oc_Exception(__FILE__,__LINE__,
                            "Vf_Ovf20FileHeader","ReadData",
                            "Premature EOF reading data header."));
    }
    ParseHeaderLine(Tcl_DStringValue(&linebuf),field,value);
  } while(field.size()==0); // Skip empty lines and comment lines
  Tcl_DStringFree(&linebuf);
  if(field.compare("begin")!=0 || value.compare(0,4,"data")!=0) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","ReadData",
                          "Bad \"Begin: data\" line."));
  }
  if(value.compare("datatext")==0) {
    datastyle = Vf_OvfDataStyle::vf_oascii;
  } else if(value.compare("databinary4")==0) {
    datastyle = Vf_OvfDataStyle::vf_obin4;
  } else if(value.compare("databinary8")==0) {
    datastyle = Vf_OvfDataStyle::vf_obin8;
  } else {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
              "Vf_Ovf20FileHeader","ReadData",
              "Bad \"Begin: data\" line: invalid data style."));
  }


  // Read data
  if(datastyle == Vf_OvfDataStyle::vf_oascii) {
    // Text-style input /////////////////////////////////////////////
    unsigned char dummy;
    for(OC_INDEX node=0;node<nodecount;++node) {
      if(input_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular) {
        OC_REAL8m x,y,z;
        ReadTextFloat(inchan,x,dummy);
        ReadTextFloat(inchan,y,dummy);
        ReadTextFloat(inchan,z,dummy);
        node_locations->data[3*node]   = x;
        node_locations->data[3*node+1] = y;
        node_locations->data[3*node+2] = z;
      }
      for(OC_INDEX ida=0;ida<data_array_count;++ida) {
        const OC_INDEX ddim = data_array[ida].vector_dimension;
        OC_REAL8m* data = data_array[ida].data + node*ddim;
        for(OC_INDEX elt=0;elt<ddim;++elt) {
          ReadTextFloat(inchan,data[elt],dummy);
        }
      }
    }
  } else if(datastyle == Vf_OvfDataStyle::vf_obin4) {
    // 4-byte binary output (little endian order) ////////////////////
    OC_REAL4 check;
    if(Tcl_Read(inchan,(char*)&check,sizeof(check))
       < static_cast<int>(sizeof(check))) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,
                            "Vf_Ovf20FileHeader","ReadData",
                            "Premature end-of-file or other read error "
                            "while reading 4-byte data check value."));
    }
    // OVF 1.0 uses MSB order, 2.0 uses LSB order
#if (OC_BYTEORDER != 4321)  // Input is MSB
    if(ovfversion != Vf_OvfFileVersion::vf_ovf_10) Oc_Flip4(&check);
#else                       // Input is LSB
    if(ovfversion == Vf_OvfFileVersion::vf_ovf_10) Oc_Flip4(&check);
#endif
    if(!Vf_OvfFileFormatSpecs::CheckValue(check)) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,
                            "Vf_Ovf20FileHeader","ReadData",
                            "Invalid data block check value in input"
                            " file; Wrong byte order?"));
    }

    const OC_INDEX stride = 1024; // Number of nodes blocked together for input
    OC_INDEX record_count = stride;
    const OC_INDEX reclen = veclen
      + (input_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular ? 3 : 0);
    OC_INDEX inwords = reclen*stride;
    OC_INDEX inbytes = inwords*OC_INDEX(sizeof(OC_REAL4));

    Oc_AutoBuf workbuf; // Workspace.  Tweak to insure good alignment
    workbuf.SetLength(inbytes+sizeof(OC_REAL4)-1 + 10000);
    char* foo_align = workbuf.GetStr();
    int foo_offset = static_cast<int>
      (reinterpret_cast<std::uintptr_t>(foo_align) % sizeof(OC_REAL4));
    if(foo_offset>0) foo_align += sizeof(OC_REAL4) - foo_offset;
    OC_REAL4* const d4buf = reinterpret_cast<OC_REAL4*>(foo_align);

    for(OC_INDEX node=0;node<nodecount;node+=stride) {
      if(node+stride>nodecount) {
        record_count = nodecount-node;
        inwords = reclen * record_count;
        inbytes = inwords * OC_INDEX(sizeof(OC_REAL4));
      }
      if(inbytes>INT_MAX) {
        OC_THROW(Oc_Exception(__FILE__,__LINE__,
                              "Vf_Ovf20FileHeader","ReadData",
                              "Data (d4buf) read length request too big"
                              " for Tcl_Read."));
      }
      if(Tcl_Read(inchan,(char*)d4buf,static_cast<int>(inbytes))<inbytes) {
        OC_THROW(Oc_Exception(__FILE__,__LINE__,
                              "Vf_Ovf20FileHeader","ReadData",
                              "Premature end-of-file or other read error "
                              "while reading data block."));
      }
#if (OC_BYTEORDER != 4321)  // Input is MSB
      if(ovfversion
         != Vf_OvfFileVersion::vf_ovf_10) Oc_SwapWords4(d4buf,inwords);
#else                    // Input is LSB
      if(ovfversion
         == Vf_OvfFileVersion::vf_ovf_10) Oc_SwapWords4(d4buf,inwords);
#endif

      if(input_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular) {
        OC_REAL4* din = d4buf - 1;
        for(OC_INDEX j=0;j<record_count;++j) {
          node_locations->data[3*(node+j)]  =static_cast<OC_REAL8m>(*(++din));
          node_locations->data[3*(node+j)+1]=static_cast<OC_REAL8m>(*(++din));
          node_locations->data[3*(node+j)+2]=static_cast<OC_REAL8m>(*(++din));
          for(OC_INDEX ida=0;ida<data_array_count;++ida) {
            const OC_INDEX ddim = data_array[ida].vector_dimension;
            OC_REAL8m* da = data_array[ida].data + (node+j)*ddim;
            for(OC_INDEX elt=0;elt<ddim;++elt) {
              da[elt] = static_cast<OC_REAL8m>(*(++din));
            }
          }
        }
      } else {
        OC_REAL4* din = d4buf - 1;
        for(OC_INDEX j=0;j<record_count;++j) {
          for(OC_INDEX ida=0;ida<data_array_count;++ida) {
            const OC_INDEX ddim = data_array[ida].vector_dimension;
            OC_REAL8m* da = data_array[ida].data + (node+j)*ddim;
            for(OC_INDEX elt=0;elt<ddim;++elt) {
              da[elt] = static_cast<OC_REAL8m>(*(++din));
            }
          }
        }
      }
    }
  } else if(datastyle == Vf_OvfDataStyle::vf_obin8) {
    // 8-byte binary output (little endian order) ////////////////////
    // NOTE: An optimization is possible here for the case where
    // data_array_dimension == 1 and OC_REAL8m == OC_REAL8 --- the
    // data could be read directly into data_array[0] without using
    // using an intermediate buffer.  We don't mess with that now,
    // but may add it in the future.
    OC_REAL8 check;
    if(Tcl_Read(inchan,(char*)&check,sizeof(check))
       < static_cast<int>(sizeof(check))) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,
                            "Vf_Ovf20FileHeader","ReadData",
                            "Premature end-of-file or other read error "
                            "while reading 8-byte data check value."));
    }
    // OVF 1.0 uses MSB order, 2.0 uses LSB order
#if (OC_BYTEORDER != 4321)  // Input is MSB
    if(ovfversion != Vf_OvfFileVersion::vf_ovf_10) Oc_Flip8(&check);
#else                       // Input is LSB
    if(ovfversion == Vf_OvfFileVersion::vf_ovf_10) Oc_Flip8(&check);
#endif
    if(!Vf_OvfFileFormatSpecs::CheckValue(check)) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,
                            "Vf_Ovf20FileHeader","ReadData",
                            "Invalid data block check value in input"
                            " file; Wrong byte order?"));
    }

    const OC_INDEX stride = 1024; // Number of nodes blocked together for input
    OC_INDEX record_count = stride;
    const OC_INDEX reclen = veclen
      + (input_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular ? 3 : 0);
    OC_INDEX inwords = reclen*stride;
    OC_INDEX inbytes = inwords*OC_INDEX(sizeof(OC_REAL8));

    Oc_AutoBuf workbuf; // Workspace.  Tweak to insure good alignment
    workbuf.SetLength(inbytes+sizeof(OC_REAL8)-1 + 10000);
    char* foo_align = workbuf.GetStr();
    int foo_offset = static_cast<int>
      (reinterpret_cast<std::uintptr_t>(foo_align) % sizeof(OC_REAL8));
    if(foo_offset>0) foo_align += sizeof(OC_REAL8) - foo_offset;
    OC_REAL8* const d8buf = reinterpret_cast<OC_REAL8*>(foo_align);

    for(OC_INDEX node=0;node<nodecount;node+=stride) {
      if(node+stride>nodecount) {
        record_count = nodecount-node;
        inwords = reclen * record_count;
        inbytes = inwords * OC_INDEX(sizeof(OC_REAL8));
      }
      if(inbytes>INT_MAX) {
        OC_THROW(Oc_Exception(__FILE__,__LINE__,
                              "Vf_Ovf20FileHeader","ReadData",
                              "Data (d8buf) read length request too big"
                              " for Tcl_Read."));
      }
      if(Tcl_Read(inchan,(char*)d8buf,static_cast<int>(inbytes))<inbytes) {
        OC_THROW(Oc_Exception(__FILE__,__LINE__,
                              "Vf_Ovf20FileHeader","ReadData",
                              "Premature end-of-file or other read error "
                              "while reading data block."));
      }
#if (OC_BYTEORDER != 4321)  // Input is MSB
      if(ovfversion
         != Vf_OvfFileVersion::vf_ovf_10) Oc_SwapWords8(d8buf,inwords);
#else                    // Input is LSB
      if(ovfversion
         == Vf_OvfFileVersion::vf_ovf_10) Oc_SwapWords8(d8buf,inwords);
#endif

      if(input_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular) {
        OC_REAL8* din = d8buf - 1;
        for(OC_INDEX j=0;j<record_count;++j) {
          node_locations->data[3*(node+j)]  =static_cast<OC_REAL8m>(*(++din));
          node_locations->data[3*(node+j)+1]=static_cast<OC_REAL8m>(*(++din));
          node_locations->data[3*(node+j)+2]=static_cast<OC_REAL8m>(*(++din));
          for(OC_INDEX ida=0;ida<data_array_count;++ida) {
            const OC_INDEX ddim = data_array[ida].vector_dimension;
            OC_REAL8m* da = data_array[ida].data + (node+j)*ddim;
            for(OC_INDEX elt=0;elt<ddim;++elt) {
              da[elt] = static_cast<OC_REAL8m>(*(++din));
            }
          }
        }
      } else {
        OC_REAL8* din = d8buf - 1;
        for(OC_INDEX j=0;j<record_count;++j) {
          for(OC_INDEX ida=0;ida<data_array_count;++ida) {
            const OC_INDEX ddim = data_array[ida].vector_dimension;
            OC_REAL8m* da = data_array[ida].data + (node+j)*ddim;
            for(OC_INDEX elt=0;elt<ddim;++elt) {
              da[elt] = static_cast<OC_REAL8m>(*(++din));
            }
          }
        }
      }
    }
  }

  // Read data trailer
  Tcl_DStringInit(&linebuf);
  do {
    Tcl_DStringSetLength(&linebuf,0);
    if(Tcl_Gets(inchan,&linebuf)<0) {
      Tcl_DStringFree(&linebuf);
      OC_THROW(Oc_Exception(__FILE__,__LINE__,
                            "Vf_Ovf20FileHeader","ReadData",
                            "Premature EOF reading data trailer."));
    }
    ParseHeaderLine(Tcl_DStringValue(&linebuf),field,value);
  } while(field.size()==0); // Skip empty lines and comment lines
  Tcl_DStringFree(&linebuf);
  if(field.compare("end")!=0 || value.compare(0,4,"data")!=0) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","ReadData",
                          "Bad \"End: data\" line."));
  }

  // Read segment trailer
  Tcl_DStringInit(&linebuf);
  do {
    Tcl_DStringSetLength(&linebuf,0);
    if(Tcl_Gets(inchan,&linebuf)<0) {
      Tcl_DStringFree(&linebuf);
      OC_THROW(Oc_Exception(__FILE__,__LINE__,
                            "Vf_Ovf20FileHeader","ReadData",
                            "Premature EOF reading segment trailer."));
    }
    ParseHeaderLine(Tcl_DStringValue(&linebuf),field,value);
  } while(field.size()==0); // Skip empty lines and comment lines
  Tcl_DStringFree(&linebuf);
  if(field.compare("end")!=0 || value.compare("segment")!=0) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","ReadData",
                          "Bad \"End: segment\" line."));
  }
}


// The following Vf_Ovf20FileHeader::ReadData routine is a special
// case version of ReadData, where the destination buffer is a single
// array rather than a collection of several.
void
Vf_Ovf20FileHeader::ReadData
(Tcl_Channel inchan,
 const Vf_Ovf20VecArray& data_info,
 const Vf_Ovf20VecArray* node_locations) const
{
  std::vector<Vf_Ovf20VecArray> data_array;
  data_array.push_back(data_info);
  ReadData(inchan,data_array,node_locations);
}


void
Vf_Ovf20FileHeader::WriteHeader
(std::string& outstr) const
{
  std::stringstream ss;
  std::string errmsg;
  if(!IsValid(errmsg)) {
    errmsg = "Invalid header: " + errmsg;
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","WriteHeader",
                          errmsg));
  }

  if(ovfversion == Vf_OvfFileVersion::vf_ovf_invalid) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","WriteHeader",
                          "Invalid file version request"));
  }

  if(ovfversion != Vf_OvfFileVersion::vf_ovf_10 && ovfversion
     != Vf_OvfFileVersion::vf_ovf_20) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","WriteHeader",
                          "Unsupported file version request"));
  }

  if(ovfversion == Vf_OvfFileVersion::vf_ovf_10 && valuedim.Value() != 3) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
             "Vf_Ovf20FileHeader","WriteHeader",
             "OVF 1.0 format only supports output of 3-vectors"));
  }

  if(ovfversion == Vf_OvfFileVersion::vf_ovf_10) {
    if(meshtype.Value() == Vf_Ovf20_MeshType::vf_ovf20mesh_rectangular) {
      ss << "# OOMMF: rectangular mesh v1.0\n";
    } else {
      ss << "# OOMMF: irregular mesh v1.0\n";
    }
  } else {
    ss << "# OOMMF OVF 2.0\n";
  }

  ss << "#\n# Segment count: 1\n"
     << "#\n# Begin: Segment\n"
     << "# Begin: Header\n"
     << "#\n";

  // Dump segment header
  std::string valuebuf;
  for(std::vector<Vf_Ovf20FieldWrap*>::const_iterator it = field_list.begin();
      it!= field_list.end(); ++it) {
    if(!(*it)->IsSet()) continue;
    (*it)->WriteToString(valuebuf);
    if((*it)->GetNameString().compare("desc")==0) {
      // Special case handling for "descriptor" field:
      // newlines are changed to multiple Desc records.
      // Note special case handling of "desc" field label
      // in stringstream writes below.
      const char* record_leader = "# Desc: ";
      std::string::size_type offset=0;
      while((offset=valuebuf.find("\n",offset))!=std::string::npos) {
        if( offset+1 == valuebuf.size() ) {
          valuebuf.erase(offset);
          break;
        } else {
          valuebuf.insert(offset+1,record_leader);
          offset += strlen(record_leader) + 1;
        }
      }
    } else {
      // In all other fields, replace any embedded newlines
      // with spaces.
      std::string::size_type offset=0;
      while((offset=valuebuf.find("\n",offset))!=std::string::npos) {
        valuebuf[offset] = ' ';
      }
    }
    if(ovfversion == Vf_OvfFileVersion::vf_ovf_10) {
      if((*it)->GetNameString().compare("valuedim")==0 ||
         (*it)->GetNameString().compare("valuelabels")==0) {
        // These records don't exist in OVF 1.0
        continue;
      }
      if((*it)->GetNameString().compare("valueunits")==0) {
        const std::vector<std::string>& vu = valueunits.Value();
        ss << "# valueunit: " << vu[0] << "\n";
        continue;
      }
    }

    size_t namelen = strlen((*it)->GetName());
    size_t valuelen = valuebuf.size();
    size_t nbufsize = namelen + valuelen + 32;
    assert(OC_INDEX(nbufsize)>=0 && nbufsize == size_t(OC_INDEX(nbufsize)));
    if((*it)->GetNameString().compare("title")==0) {
      // Special case handling for "prettier" output that
      // helps backwards compatibility with broken parsers.
      ss << "# Title: " << valuebuf << "\n";
    } else if((*it)->GetNameString().compare("desc")==0) {
      // Special case handling for "prettier" output that
      // helps backwards compatibility with broken parsers.
      // Note that this should agree with the "record_leader"
      // value above for multiple-line desc records.
      ss << "# Desc: " << valuebuf << "\n";
    } else {
      // General case --- field names are written all lowercase
      ss << "# " << (*it)->GetName() << ": " << valuebuf << "\n";
    }
  }

  if(ovfversion == Vf_OvfFileVersion::vf_ovf_10) {
    // Include fields required in OVF 1.0 that don't exist in OVF 2.0
    // NOTE: Max/min values aren't available at this point in the code,
    //       and it goes against the spirit of the OVF 2.0 code to muddy
    //       its design trying to support obsolete features.  So instead,
    //       just dump dummy values for ValueRangeMin(Max)Mag, and live
    //       with the resulting incompatibility. -mjd, 25-Aug-2008
    ss << "# valuemultiplier: 1.0\n"
       << "# ValueRangeMinMag: 0.0\n"
       << "# ValueRangeMaxMag: 0.0\n";
  }

  ss << "#\n"
     << "# End: Header\n";

  outstr = ss.str();
}

void
Vf_Ovf20FileHeader::WriteHeader
(Tcl_Channel outchan) const
{
  std::string header_string;
  WriteHeader(header_string);
  Tcl_WriteChars(outchan, header_string.data(),
                 static_cast<int>(header_string.size()));
}

// Simple wrapper around version taking vector<Vf_Ovf20VecArray>&
// data_array.
void
Vf_Ovf20FileHeader::WriteData
(Tcl_Channel outchan,
 Vf_OvfDataStyle datastyle,
 const char* textfmt, // Only active if datastyle == Vf_OvfDataStyle::vf_oascii
 const Vf_Ovf20_MeshNodes* mesh, // Only needed for irregular grids.
 const Vf_Ovf20VecArrayConst& data_info,
 OC_BOOL bare) const
{ // Simple wrapper around version that takes a vector of
  // Vf_Ovf20VecArrayConst objects.
  std::vector<Vf_Ovf20VecArrayConst> data_array;
  data_array.push_back(data_info);
  WriteData(outchan,datastyle,textfmt,mesh,data_array,bare);
}

void
Vf_Ovf20FileHeader::WriteData
(Tcl_Channel outchan,
 Vf_OvfDataStyle datastyle,
 const char* textfmt, // Only active if datastyle == Vf_OvfDataStyle::vf_oascii
 const Vf_Ovf20_MeshNodes* mesh, // Only used with irregular grids.
 const std::vector<Vf_Ovf20VecArrayConst>& data_array,
 OC_BOOL bare) const
{
  // Check that data_array structure is consistent with file header
  const OC_INDEX data_array_count
    = static_cast<OC_INDEX>(data_array.size());
  const OC_INDEX data_array_length
    = static_cast<OC_INDEX>(data_array[0].array_length);
  if(data_array_count<1 || data_array_length<1) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","WriteData",
                          "No data."));
  }
  OC_INDEX data_array_dimension = 0;
  for(OC_INDEX i=0;i<data_array_count;++i) {
    data_array_dimension += data_array[i].vector_dimension;
    if(data_array_length != data_array[i].array_length) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,
                            "Vf_Ovf20FileHeader","WriteData",
                            "Inconsistent data array lengths"));
    }
  }

  const OC_INDEX veclen = valuedim.Value();
  if(veclen != data_array_dimension) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
       "Vf_Ovf20FileHeader","WriteData",
       "Data dimension doesn't match dimension specified in header"));
  }


  OC_INDEX nodecount = 0;
  const Vf_Ovf20_MeshType output_meshtype = meshtype.Value();
  if(output_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_rectangular) {
    nodecount = xnodes.Value() * ynodes.Value() * znodes.Value();
  } else if(output_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular) {
    nodecount = pointcount.Value();
  } else {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","WriteData",
                          "Unrecognized mesh type."));
  }
  if(nodecount != data_array_length) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
       "Vf_Ovf20FileHeader","WriteData",
       "Data length doesn't match node count specified in header"));
  }

  // Dump data
  if(!bare) Tcl_WriteChars(outchan,"#\n",-1);
  if(datastyle == Vf_OvfDataStyle::vf_oascii) {
    // Text-style output /////////////////////////////////////////////
    std::string outfmt;
    if(textfmt == nullptr || textfmt[0] == '\0') {
      outfmt = "%# .17g";  // Default format
    } else {
      outfmt = textfmt;
    }

    // Append trailing space to format to ensure at lease some whitespace between items.
    // This is stripped off the last element in each line.
    outfmt += " ";

    std::string location_fmt = outfmt + outfmt + outfmt;

    // Set up line buffer. C++ specs say snprintf returns the number of
    // characters that would have been written, not counting the
    // terminating null, given a sufficently large buffer. A negative
    // value indicates an error --- presumably some issue with the format
    // string. Amusingly, the length parameter to sprintf is size_t and
    // the return is int. You can't make this stuff up...
    //
    // Note: Using Tcl_AppendPrintfToObj() in place of Oc_Snprintf() is
    //       two to three times slower.
    std::vector<char> databuf(64);
    {
      int fmtsize = snprintf(databuf.data(),0,outfmt.c_str(),
                             -1*std::numeric_limits<double>::min());
                                      /// Note type double
      if(fmtsize<1) {
        std::string errmsg = "Bad format detected: \"" + outfmt + "\"";
        OC_THROW(Oc_Exception(__FILE__,__LINE__,
                              "Vf_Ovf20FileHeader","WriteData",errmsg));
      }
      size_t rowelts = 0;
      if(output_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular) {
        rowelts += 3;
      }
      for(const auto& da_elt : data_array) {
        rowelts += da_elt.vector_dimension;
      }
      databuf.resize(rowelts*static_cast<size_t>(fmtsize)+1+64);
      /// +1 for null byte, +64 for fun.
    }

    if(!bare) {
      Tcl_WriteChars(outchan,"# Begin: Data Text\n",-1);
    }
    for(OC_INDEX node=0;node<nodecount;++node) {
      OC_INDEX offset=0; // Oc_Snprintf return type is OC_INDEX
      if(output_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular) {
        OC_REAL8m x,y,z; // TODO: Support wider types
        mesh->GetCellCenter(static_cast<OC_INDEX>(node),x,y,z);
        offset = Oc_Snprintf(databuf.data(),databuf.size(),
                          location_fmt.c_str(),
                          static_cast<double>(x),
                          static_cast<double>(y),
                          static_cast<double>(z));
        /// TODO: Support wider output types
      }
      for(const auto& da_elt : data_array) {
        const OC_INDEX ddim = da_elt.vector_dimension;
        const OC_REAL8m* data = da_elt.data + node*ddim;
        for(OC_INDEX elt=0;elt<ddim;++elt) {
          offset += Oc_Snprintf(databuf.data()+offset,
                                databuf.size()-offset,
                                outfmt.c_str(),
                                static_cast<double>(data[elt]));
        }
      }
      if(static_cast<size_t>(offset)<databuf.size()) {
        if(offset>0) {
          databuf[offset-1] = '\n';
        }
        Tcl_WriteChars(outchan,databuf.data(),static_cast<int>(offset));
      }
    }
    if(!bare) {
      Tcl_WriteChars(outchan,"# End: Data Text\n",-1);
    }

  } else if(datastyle == Vf_OvfDataStyle::vf_obin4) {
    // 4-byte binary output (little endian order) ////////////////////
    if(!bare) {
      Tcl_WriteChars(outchan,"# Begin: Data Binary 4\n",-1);
      OC_REAL4 check;
      Vf_OvfFileFormatSpecs::GetCheckValue(check);

      // OVF 1.0 uses MSB order, 2.0 uses LSB order
#if (OC_BYTEORDER != 4321)  // Input is MSB
      if(ovfversion != Vf_OvfFileVersion::vf_ovf_10) Oc_Flip4(&check);
#else                    // Input is LSB
      if(ovfversion == Vf_OvfFileVersion::vf_ovf_10) Oc_Flip4(&check);
#endif
      if(Nb_WriteChannel(outchan,reinterpret_cast<const char*>(&check),
                         sizeof(check)) != sizeof(check)) {
        OC_THROW(Oc_Exception(__FILE__,__LINE__,
                              "Vf_Ovf20FileHeader","WriteData",
                              "Write error (device full?)"));
      }
    }

    const OC_INDEX stride = 1024; // Node count blocked together for output
    OC_INDEX record_count = stride;
    const OC_INDEX reclen = veclen
      + (output_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular ? 3 : 0);
    OC_INDEX outwords = reclen*stride;
    OC_INDEX outbytes = outwords*OC_INDEX(sizeof(OC_REAL4));

    Oc_AutoBuf workbuf; // Workspace.  Tweak to insure good alignment
    workbuf.SetLength(outbytes+sizeof(OC_REAL4)-1 + 10000);
    char* foo_align = workbuf.GetStr();
    int foo_offset = static_cast<int>
      (reinterpret_cast<std::uintptr_t>(foo_align) % sizeof(OC_REAL4));
    if(foo_offset>0) foo_align += sizeof(OC_REAL4) - foo_offset;
    OC_REAL4* const d4buf = reinterpret_cast<OC_REAL4*>(foo_align);
    for(OC_INDEX node=0;node<nodecount;node+=stride) {
      if(node+stride>nodecount) {
        record_count = nodecount-node;
        outwords = reclen * record_count;
        outbytes = outwords * OC_INDEX(sizeof(OC_REAL4));
      }
      if(output_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular) {
        OC_REAL4* dout = d4buf - 1;
        for(OC_INDEX j=0;j<record_count;++j) {
          OC_REAL8m x,y,z;
          mesh->GetCellCenter(static_cast<OC_INDEX>(node+j),x,y,z);
          *(++dout) = static_cast<OC_REAL4>(x);
          *(++dout) = static_cast<OC_REAL4>(y);
          *(++dout) = static_cast<OC_REAL4>(z);
          for(OC_INDEX ida=0;ida<data_array_count;++ida) {
            const OC_INDEX ddim = data_array[ida].vector_dimension;
            const OC_REAL8m* din = data_array[ida].data + (node+j)*ddim;
            for(OC_INDEX elt=0;elt<ddim;++elt) {
              *(++dout) = static_cast<OC_REAL4>(din[elt]);
            }
          }
        }
      } else {
        OC_REAL4* dout = d4buf - 1;
        for(OC_INDEX j=0;j<record_count;++j) {
          for(OC_INDEX ida=0;ida<data_array_count;++ida) {
            const OC_INDEX ddim = data_array[ida].vector_dimension;
            const OC_REAL8m* din = data_array[ida].data + (node+j)*ddim;
            for(OC_INDEX elt=0;elt<ddim;++elt) {
              *(++dout) = static_cast<OC_REAL4>(din[elt]);
            }
          }
        }
      }
#if (OC_BYTEORDER != 4321)  // Input is MSB
      if(ovfversion
         != Vf_OvfFileVersion::vf_ovf_10) Oc_SwapWords4(d4buf,outwords);
#else                    // Input is LSB
      if(ovfversion
         == Vf_OvfFileVersion::vf_ovf_10) Oc_SwapWords4(d4buf,outwords);
#endif
      if(Nb_WriteChannel(outchan,reinterpret_cast<char*>(d4buf),
                         outbytes)!= outbytes) {
        OC_THROW(Oc_Exception(__FILE__,__LINE__,
                              "Vf_Ovf20FileHeader","WriteData",
                              "Write error (device full?)"));
      }
    }

    if(!bare) {
      Tcl_WriteChars(outchan,"\n# End: Data Binary 4\n",-1);
    }

  } else if(datastyle == Vf_OvfDataStyle::vf_obin8) {
    // 8-byte binary output (little endian order) ////////////////////
    if(!bare) {
      Tcl_WriteChars(outchan,"# Begin: Data Binary 8\n",-1);
      OC_REAL8 check;
      Vf_OvfFileFormatSpecs::GetCheckValue(check);
#if (OC_BYTEORDER != 4321)  // Input is MSB
      if(ovfversion != Vf_OvfFileVersion::vf_ovf_10) Oc_Flip8(&check);
#else                    // Input is LSB
      if(ovfversion == Vf_OvfFileVersion::vf_ovf_10) Oc_Flip8(&check);
#endif

      if(Nb_WriteChannel(outchan,reinterpret_cast<const char*>(&check),
                         sizeof(check)) != sizeof(check)) {
        OC_THROW(Oc_Exception(__FILE__,__LINE__,
                              "Vf_Ovf20FileHeader","WriteData",
                              "Write error (device full?)"));
      }
    }

    const OC_INDEX stride = 1024; // Node count blocked together for output
    OC_INDEX record_count = stride;
    const OC_INDEX reclen = veclen
      + (output_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular ? 3 : 0);
    OC_INDEX outwords = reclen*stride;
    OC_INDEX outbytes = outwords*OC_INDEX(sizeof(OC_REAL8));

    Oc_AutoBuf workbuf; // Workspace.  Tweak to insure good alignment
    workbuf.SetLength(outbytes+sizeof(OC_REAL8)-1 + 10000);
    char* foo_align = workbuf.GetStr();
    int foo_offset = static_cast<int>
      (reinterpret_cast<std::uintptr_t>(foo_align) % sizeof(OC_REAL8));
    if(foo_offset>0) foo_align += sizeof(OC_REAL8) - foo_offset;
    OC_REAL8* const d8buf = reinterpret_cast<OC_REAL8*>(foo_align);

    for(OC_INDEX node=0;node<nodecount;node+=stride) {
      if(node+stride>nodecount) {
        record_count = nodecount-node;
        outwords = reclen * record_count;
        outbytes = outwords * OC_INDEX(sizeof(OC_REAL8));
      }
      if(output_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular) {
        OC_REAL8* dout = d8buf - 1;
        for(OC_INDEX j=0;j<record_count;++j) {
          OC_REAL8m x,y,z;
          mesh->GetCellCenter(static_cast<OC_INDEX>(node+j),x,y,z);
          *(++dout) = static_cast<OC_REAL8>(x);
          *(++dout) = static_cast<OC_REAL8>(y);
          *(++dout) = static_cast<OC_REAL8>(z);
          for(OC_INDEX ida=0;ida<data_array_count;++ida) {
            const OC_INDEX ddim = data_array[ida].vector_dimension;
            const OC_REAL8m* din = data_array[ida].data + (node+j)*ddim;
            for(OC_INDEX elt=0;elt<ddim;++elt) {
              *(++dout) = static_cast<OC_REAL8>(din[elt]);
            }
          }
        }
      } else {
        OC_REAL8* dout = d8buf - 1;
        for(OC_INDEX j=0;j<record_count;++j) {
          for(OC_INDEX ida=0;ida<data_array_count;++ida) {
            const OC_INDEX ddim = data_array[ida].vector_dimension;
            const OC_REAL8m* din = data_array[ida].data + (node+j)*ddim;
            for(OC_INDEX elt=0;elt<ddim;++elt) {
              *(++dout) = static_cast<OC_REAL8>(din[elt]);
            }
          }
        }
      }
#if (OC_BYTEORDER != 4321)  // Input is MSB
      if(ovfversion
         != Vf_OvfFileVersion::vf_ovf_10) Oc_SwapWords8(d8buf,outwords);
#else                    // Input is LSB
      if(ovfversion
         == Vf_OvfFileVersion::vf_ovf_10) Oc_SwapWords8(d8buf,outwords);
#endif
      if(Nb_WriteChannel(outchan,reinterpret_cast<char*>(d8buf),
                         outbytes)!= outbytes) {
        OC_THROW(Oc_Exception(__FILE__,__LINE__,
                              "Vf_Ovf20FileHeader","WriteData",
                              "Write error (device full?)"));
      }
    }
    if(!bare) {
      Tcl_WriteChars(outchan,"\n# End: Data Binary 8\n",-1);
    }
  }

  if(!bare) {
    Tcl_WriteChars(outchan,"# End: Segment\n",-1);
  }

}


void
Vf_Ovf20FileHeader::WriteNPY
(Tcl_Channel outchan,
 Vf_OvfDataStyle datastyle,
 const Vf_Ovf20VecArrayConst& data_info,
 const Vf_Ovf20_MeshNodes* mesh, // Only needed for irregular grids.
 const int textwidth, // Only active if datastyle == Vf_OvfDataStyle::vf_oascii
 const char* textfmt  // Only active if datastyle == Vf_OvfDataStyle::vf_oascii
) const
{ // Simple wrapper around version that takes a vector of
  // Vf_Ovf20VecArrayConst objects.
  std::vector<Vf_Ovf20VecArrayConst> data_array;
  data_array.push_back(data_info);
  WriteNPY(outchan,datastyle,data_array,mesh,textwidth,textfmt);
}

void
Vf_Ovf20FileHeader::WriteNPY
(Tcl_Channel outchan,
 Vf_OvfDataStyle datastyle,
 const std::vector<Vf_Ovf20VecArrayConst>& data_array,
 const Vf_Ovf20_MeshNodes* mesh, // Only needed for irregular grids.
 const int textwidth, // Only active if datastyle == Vf_OvfDataStyle::vf_oascii
 const char* textfmt  // Only active if datastyle == Vf_OvfDataStyle::vf_oascii
) const
{
  // Check that data_array structure is consistent with file header
  const OC_INDEX data_array_count
    = static_cast<OC_INDEX>(data_array.size());
  const OC_INDEX data_array_length
    = static_cast<OC_INDEX>(data_array[0].array_length);
  if(data_array_count<1 || data_array_length<1) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","WriteNPY",
                          "No data."));
  }
  OC_INDEX data_array_dimension = 0;
  for(OC_INDEX i=0;i<data_array_count;++i) {
    data_array_dimension += data_array[i].vector_dimension;
    if(data_array_length != data_array[i].array_length) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,
                            "Vf_Ovf20FileHeader","WriteNPY",
                            "Inconsistent data array lengths"));
    }
  }

  const OC_INDEX veclen = valuedim.Value();
  if(veclen != data_array_dimension) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
       "Vf_Ovf20FileHeader","WriteNPY",
       "Data dimension doesn't match dimension specified in header"));
  }


  OC_INDEX nodecount = 0;
  const Vf_Ovf20_MeshType output_meshtype = meshtype.Value();
  if(output_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_rectangular) {
    nodecount = xnodes.Value() * ynodes.Value() * znodes.Value();
  } else if(output_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular) {
    nodecount = pointcount.Value();
  } else {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","WriteNPY",
                          "Unrecognized mesh type."));
  }
  if(nodecount != data_array_length) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
       "Vf_Ovf20FileHeader","WriteNPY",
       "Data length doesn't match node count specified in header"));
  }

  // Write NPY header.
  //
  // For NPY version 1.0:
  // The first 6 bytes are the magic string "\x93NUMPY".
  // Bytes 7 and 8 (index 6 and 7) are the major and minor version
  //    numbers, e.g., "\x01\x00" for version 1.0.
  // Bytes at index 8 and 9 are a little-endian two-byte short reporting
  //    the length of the remaining header (aka HEADER_LEN). HEADER_LEN
  //    is padded upward as necessary so that the total header length is
  //    divisible by 64.
  // The remainder is a string consisting of an ASCII string that is a
  //    literal expression of a Python dictionary with the keys:
  //             descr  : dtype.descr
  //      fortran_order : bool
  //              shape : tuple of int
  // The dict string is terminated by a newline (not \x00) and spaces
  //    are appended as necessary to match the length recorded by
  //    HEADER_LEN. (In practice numpy.save() appears to put the spaces
  //    first and the newline at the end.)
  // The dtype.descr field is a string that can be used to construct an
  //    NumPy dtype. The simplest form is three concatenated fields
  //    consisting of and endian code, type character, and byte
  //    count. The endian code is one of '<', '>', or '=' denoting
  //    little-endian, big-endian, or hardware-native (default). There
  //    is a long list of type characters, but notable here are 'f' for
  //    floating-point, 'i' and 'u' for signed and unsigned integer,
  //    respectively, 'S' or 'a' for zero-terminated bytes, and 'U' for
  //    a Unicode string. My reference says 'S' and 'a' are "not
  //    recommended"; Python 3 uses unicode bytes. However, in NPY
  //    version 1.0 and 2.0 the dictionary string in the header is
  //    restricted to ASCII, so we should probably use 'S' unless we are
  //    writing a NPY 3.0 file. The byte count is base-ten ASCII,
  //    although note that only certain floating point lengths are
  //    supported by NumPy: 2, 4, and 8. The 'f16' type is supported if
  //    the build compiler long double type is wider than 8 bytes.
  //    Notably, f16 provides the x86 80-bit float.
  //
  // The NPY version 2.0 format allows the total size of the header to
  //    be up to 4 GiB, and so the HEADER_LEN field grows from 2 to 4
  //    little endian bytes.
  //
  // The NPY version 3.0 format replaces the ASCII string (which in
  //    practice was really latin1) with a utf-8 encoded string.
  std::string header;
  header.push_back('\x93');
  header += "NUMPY";
  header.push_back('\x01');  header.push_back('\x00');
  /// Currently support only NPY 1.0. NB: Don't try to use
  /// constructs like
  ///   header += "\x01\x00";
  /// because the RHS is treated as a null-terminated string.
  header.push_back('\x00');  header.push_back('\x00');
  /// Placeholder for HEADER_LEN
  if(datastyle == Vf_OvfDataStyle::vf_oascii) {
    if(textwidth<1) {
      OC_THROW(Oc_Exception(__FILE__,__LINE__,
                            "Vf_Ovf20FileHeader","WriteNPY",
                            "Invalid text width request"));
    }
    header += "{'descr': 'S" + std::to_string(textwidth) + "',";
  } else if(datastyle == Vf_OvfDataStyle::vf_obin4) {
    header += "{'descr': '<f4',";
  } else if(datastyle == Vf_OvfDataStyle::vf_obin8) {
    header += "{'descr': '<f8',";
  } else {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","WriteNPY",
                          "Unrecognized output format"));
  }
  // Note: Use C (not Fortran) order to avoid confusion
  header += " 'fortran_order': False, 'shape': ";

  if(output_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_rectangular) {
    header += "(" + std::to_string(znodes.Value())
      + "," + std::to_string(ynodes.Value())
      + "," + std::to_string(xnodes.Value())
      + "," + std::to_string(veclen)
      + ") }";
  } else if(output_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular) {
    header += "(" + std::to_string(nodecount)
      + "," + std::to_string(veclen + 3)
      + ") }";
  } else {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","WriteNPY",
                          "Unrecognized mesh type."));
  }

  // Pad with spaces to 64 byte boundary
  size_t header_size = header.size();
  size_t full_header_size = 64 * ((header_size + 1 + 63)/64);
  /// "+ 1" includes space for newline
  for(size_t i=header_size;i<full_header_size-1;++i) {
    header += " "; // space pad
  }
  header += "\n";

  // Back fill HEADER_LEN and write header
  size_t HEADER_LEN = full_header_size - 10; // Here '10' is the prologue
  assert(HEADER_LEN<65536);
  header[8] = static_cast<unsigned char>(HEADER_LEN % 0xFF);
  header[9] = static_cast<unsigned char>((HEADER_LEN>>8) % 0xFF);
  if(Nb_WriteChannel(outchan,header.data(),full_header_size)
     != OC_INDEX(full_header_size)) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_Ovf20FileHeader","WriteNPY",
                          "Write error (device full?)"));
  }

  // Dump data
  if(datastyle == Vf_OvfDataStyle::vf_oascii) {
    // Text-style output /////////////////////////////////////////////
    const OC_INDEX reclen = veclen
      + (output_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular ? 3 : 0);
    const OC_INDEX recbytes = reclen * textwidth;
    std::vector<char> workbuf(recbytes+1);
    std::vector<char> tmpbuf(textwidth+1);
    if(output_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular) {
      OC_REAL8m x,y,z;
      for(OC_INDEX node=0;node<nodecount;++node) {
        char* wptr = workbuf.data();
        mesh->GetCellCenter(node,x,y,z);
        snprintf(tmpbuf.data(),textwidth+1,textfmt,x);
        snprintf(wptr,textwidth+1,"%-*s",textwidth,
                 tmpbuf.data()); // Right pad with spaces
        wptr += textwidth;
        snprintf(tmpbuf.data(),textwidth+1,textfmt,y);
        snprintf(wptr,textwidth+1,"%-*s",textwidth,
                 tmpbuf.data()); // Right pad with spaces
        wptr += textwidth;
        snprintf(tmpbuf.data(),textwidth+1,textfmt,z);
        snprintf(wptr,textwidth+1,"%-*s",textwidth,
                 tmpbuf.data()); // Right pad with spaces
        wptr += textwidth;
        for(OC_INDEX ida=0;ida<data_array_count;++ida) {
          const OC_INDEX ddim = data_array[ida].vector_dimension;
          const OC_REAL8m* din = data_array[ida].data + node*ddim;
          for(OC_INDEX elt=0;elt<ddim;++elt) {
            snprintf(tmpbuf.data(),textwidth+1,textfmt,din[elt]);
            snprintf(wptr,textwidth+1,"%-*s",textwidth,
                     tmpbuf.data()); // Right pad with spaces
            wptr += textwidth;
          }
        }
        if(Nb_WriteChannel(outchan,workbuf.data(),recbytes)!= recbytes) {
          OC_THROW(Oc_Exception(__FILE__,__LINE__,
                                "Vf_Ovf20FileHeader","WriteNPY",
                                "Write error (device full?)"));
        }
      }
    } else { // Rectangular mesh output
      const OC_INDEX xc = xnodes.Value();
      const OC_INDEX yc = ynodes.Value();
      for(OC_INDEX k=0;k<znodes.Value();++k) { // Use C-order
        for(OC_INDEX j=0;j<ynodes.Value();++j) {
          for(OC_INDEX i=0;i<xnodes.Value();++i) {
            OC_INDEX node = k*yc*xc + j*xc + i;
            char* wptr = workbuf.data();
            for(OC_INDEX ida=0;ida<data_array_count;++ida) {
              const OC_INDEX ddim = data_array[ida].vector_dimension;
              const OC_REAL8m* din = data_array[ida].data + node*ddim;
              for(OC_INDEX elt=0;elt<ddim;++elt) {
                snprintf(tmpbuf.data(),textwidth+1,textfmt,din[elt]);
                snprintf(wptr,textwidth+1,"%-*s",textwidth,
                         tmpbuf.data()); // Right pad with spaces
                wptr += textwidth;
              }
            }
            if(Nb_WriteChannel(outchan,workbuf.data(),recbytes)!= recbytes) {
              OC_THROW(Oc_Exception(__FILE__,__LINE__,
                                    "Vf_Ovf20FileHeader","WriteNPY",
                                    "Write error (device full?)"));
            }
          } // for-i
        } // for-j
      } // for-k
    } // if(output_meshtype == ...)
  } else if(datastyle == Vf_OvfDataStyle::vf_obin4) {
    // 4-byte binary output (little endian order) ////////////////////
    const OC_INDEX reclen = veclen
      + (output_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular ? 3 : 0);
    const OC_INDEX recbytes = reclen * sizeof(OC_REAL4);
    std::vector<OC_REAL4> workbuf(reclen);
    if(output_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular) {
      OC_REAL8m x,y,z;
      for(OC_INDEX node=0;node<nodecount;++node) {
        mesh->GetCellCenter(node,x,y,z);
        workbuf[0]=static_cast<OC_REAL4>(x);
        workbuf[1]=static_cast<OC_REAL4>(y);
        workbuf[2]=static_cast<OC_REAL4>(z);
        OC_REAL4* wptr = workbuf.data()+2;
        for(OC_INDEX ida=0;ida<data_array_count;++ida) {
          const OC_INDEX ddim = data_array[ida].vector_dimension;
          const OC_REAL8m* din = data_array[ida].data + node*ddim;
          for(OC_INDEX elt=0;elt<ddim;++elt) {
            *(++wptr) = static_cast<OC_REAL4>(din[elt]);
          }
        }
#if (OC_BYTEORDER != 4321)  // Input is MSB
        Oc_SwapWords4(workbuf.data(),workbuf.size());
#endif
        if(Nb_WriteChannel(outchan,reinterpret_cast<char*>(workbuf.data()),
                           recbytes)!= recbytes) {
          OC_THROW(Oc_Exception(__FILE__,__LINE__,
                                "Vf_Ovf20FileHeader","WriteNPY",
                                "Write error (device full?)"));
        }
      }
    } else { // Rectangular mesh output
      const OC_INDEX xc = xnodes.Value();
      const OC_INDEX yc = ynodes.Value();
      for(OC_INDEX k=0;k<znodes.Value();++k) { // Use C-order
        for(OC_INDEX j=0;j<ynodes.Value();++j) {
          for(OC_INDEX i=0;i<xnodes.Value();++i) {
            OC_INDEX node = k*yc*xc + j*xc + i;
            OC_REAL4* wptr = workbuf.data();
            for(OC_INDEX ida=0;ida<data_array_count;++ida) {
              const OC_INDEX ddim = data_array[ida].vector_dimension;
              const OC_REAL8m* din = data_array[ida].data + node*ddim;
              for(OC_INDEX elt=0;elt<ddim;++elt) {
                *(wptr++) = static_cast<OC_REAL4>(din[elt]);
              }
            }
#if (OC_BYTEORDER != 4321)  // Input is MSB
            Oc_SwapWords4(workbuf.data(),workbuf.size());
#endif
            if(Nb_WriteChannel(outchan,reinterpret_cast<char*>(workbuf.data()),
                               recbytes)!= recbytes) {
              OC_THROW(Oc_Exception(__FILE__,__LINE__,
                                    "Vf_Ovf20FileHeader","WriteNPY",
                                    "Write error (device full?)"));
            }
          } // for-i
        } // for-j
      } // for-k
    } // if(output_meshtype == ...)
  } else if(datastyle == Vf_OvfDataStyle::vf_obin8) {
    // 8-byte binary output (little endian order) ////////////////////
    const OC_INDEX reclen = veclen
      + (output_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular ? 3 : 0);
    const OC_INDEX recbytes = reclen * sizeof(OC_REAL8);
    std::vector<OC_REAL8> workbuf(reclen);
    if(output_meshtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular) {
      OC_REAL8m x,y,z;
      for(OC_INDEX node=0;node<nodecount;++node) {
        mesh->GetCellCenter(node,x,y,z);
        workbuf[0]=x; workbuf[1]=y; workbuf[2]=z;
        OC_REAL8* wptr = workbuf.data()+2;
        for(OC_INDEX ida=0;ida<data_array_count;++ida) {
          const OC_INDEX ddim = data_array[ida].vector_dimension;
          const OC_REAL8m* din = data_array[ida].data + node*ddim;
          for(OC_INDEX elt=0;elt<ddim;++elt) {
            *(++wptr) = static_cast<OC_REAL8>(din[elt]);
          }
        }
#if (OC_BYTEORDER != 4321)  // Input is MSB
        Oc_SwapWords8(workbuf.data(),workbuf.size());
#endif
        if(Nb_WriteChannel(outchan,reinterpret_cast<char*>(workbuf.data()),
                           recbytes)!= recbytes) {
          OC_THROW(Oc_Exception(__FILE__,__LINE__,
                                "Vf_Ovf20FileHeader","WriteNPY",
                                "Write error (device full?)"));
        }
      }
    } else { // Rectangular mesh output
      const OC_INDEX xc = xnodes.Value();
      const OC_INDEX yc = ynodes.Value();
      for(OC_INDEX k=0;k<znodes.Value();++k) { // Use C-order
        for(OC_INDEX j=0;j<ynodes.Value();++j) {
          for(OC_INDEX i=0;i<xnodes.Value();++i) {
            OC_INDEX node = k*yc*xc + j*xc + i;
            OC_REAL8* wptr = workbuf.data();
            for(OC_INDEX ida=0;ida<data_array_count;++ida) {
              const OC_INDEX ddim = data_array[ida].vector_dimension;
              const OC_REAL8m* din = data_array[ida].data + node*ddim;
              for(OC_INDEX elt=0;elt<ddim;++elt) {
                *(wptr++) = static_cast<OC_REAL8>(din[elt]);
              }
            }
#if (OC_BYTEORDER != 4321)  // Input is MSB
            Oc_SwapWords8(workbuf.data(),workbuf.size());
#endif
            if(Nb_WriteChannel(outchan,reinterpret_cast<char*>(workbuf.data()),
                               recbytes)!= recbytes) {
              OC_THROW(Oc_Exception(__FILE__,__LINE__,
                                    "Vf_Ovf20FileHeader","WriteNPY",
                                    "Write error (device full?)"));
            }
          } // for-i
        } // for-j
      } // for-k
    } // if(output_meshtype == ...)
  } // if(datastyle == ...)
}

////////////////////////////////////////////////////////////////////////

// Vf_Ovf20_MeshNodes wrapper for Vf_Mesh.

Vf_Mesh_MeshNodes::Vf_Mesh_MeshNodes(const Vf_Mesh<OC_REAL8>* mesh)
  : type(Vf_Ovf20_MeshType::vf_ovf20mesh_irregular), size(0),
    dimens(0,0,0), basept(0.,0.,0.), cellsize(0.,0.,0.)
{
  const Vf_GridVec<OC_REAL8>* rectgrid
    = dynamic_cast<const Vf_GridVec<OC_REAL8>*>(mesh);
  if(rectgrid) {
    type = Vf_Ovf20_MeshType::vf_ovf20mesh_rectangular;
  }

  meshunit = std::string(mesh->GetMeshUnit());
  mesh->GetRange(meshrange);

  size = mesh->GetSize();

  if(!rectgrid) {
    Nb_Vec3<OC_REAL4> shortcellsize = mesh->GetApproximateCellDimensions();
    cellsize.x = shortcellsize.x;
    cellsize.y = shortcellsize.y;
    cellsize.z = shortcellsize.z;

    centers.SetSize(size);

    Nb_LocatedVector<OC_REAL8> lv;
    std::unique_ptr<Vf_Mesh_Index> key;
    OC_INDEX offset = 0;
    for(OC_INDEX index_code=mesh->GetFirstPt(key,lv);index_code;
        index_code=mesh->GetNextPt(key,lv)) {
      centers[offset] = lv.location;
      ++offset;
    }
  } else {
    OC_INDEX xdim,ydim,zdim;
    rectgrid->GetSpatialDimensions(xdim,ydim,zdim);
    dimens.x = xdim; dimens.y = ydim; dimens.z = zdim;
    basept = rectgrid->GetBasePoint();
    cellsize = rectgrid->GetGridStep();
  }
}

void
Vf_Mesh_MeshNodes::DumpGeometry
(Vf_Ovf20FileHeader& header,
 Vf_Ovf20_MeshType reqtype) const
{
  // Mesh type
  if(reqtype != type &&
     reqtype != Vf_Ovf20_MeshType::vf_ovf20mesh_irregular) {
    OC_THROW("Invalid output mesh type request;"
             " can't convert an irregular mesh to a rectangular mesh");
  }
  header.meshtype.Set(reqtype);

  // Mesh unit
  header.meshunit.Set(meshunit);

  // Mesh extents
  Nb_Vec3<OC_REAL8> mesh_minpt;
  Nb_Vec3<OC_REAL8> mesh_maxpt;
  meshrange.GetExtremes(mesh_minpt,mesh_maxpt);
  header.xmin.Set(mesh_minpt.x);
  header.ymin.Set(mesh_minpt.y);
  header.zmin.Set(mesh_minpt.z);
  header.xmax.Set(mesh_maxpt.x);
  header.ymax.Set(mesh_maxpt.y);
  header.zmax.Set(mesh_maxpt.z);

  header.xstepsize.Set(cellsize.x);
  header.ystepsize.Set(cellsize.y);
  header.zstepsize.Set(cellsize.z);

  if(reqtype == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular) {
    header.pointcount.Set(size);
  } else { // Rectangular grid
    header.xbase.Set(basept.x);
    header.ybase.Set(basept.y);
    header.zbase.Set(basept.z);
    header.xnodes.Set(dimens.x);
    header.ynodes.Set(dimens.y);
    header.znodes.Set(dimens.z);
  }
}

////////////////////////////////////////////////////////////////////////

////////////////////////////////////////////////////////////////////////
// OOMMF Integer Field format
// Ideally, this should be merged in some way with the OVF formats,
// but use the following as a first exploratory pass.

std::string Vf_Oif::ToLower(std::string str)
{ // Breaks on non-ASCII. Upgrade as needed.
  std::transform(str.begin(),str.end(),str.begin(),
                 [](unsigned char c){
                   return static_cast<unsigned char>(std::tolower(c));
                 });
  return str;
}

bool Vf_Oif::ProcessHeaderLine
(const std::string& line,
 std::string& label,
 std::string& value)
{
  std::smatch match;
  if(!std::regex_search(line,match,std::regex("^#([^:]+):(.*)"))) {
    return 0;
  }
  std::regex trim("(^\\s+)|(\\s+$)");
  std::regex compress("\\s+");
  label = ToLower(match[1]);
  label = std::regex_replace(label,trim,"");
  label = std::regex_replace(label,compress," ");
  value = match[2];
  value = std::regex_replace(value,trim,"");
  value = std::regex_replace(value,compress," ");
  return 1;
}


int Vf_Oif::ReadFile
(const char* filename,
 Vf_Oif::DataBlock& datablock)
{
  // Supported labels. Must be lowercase.
  // Notes: 1) Consider support for binary data blocks.
  //        2) OVF-style Begin/End Segment header lines
  //           are accepted but ignored.
  //        3) In some future version (2.x), may add support
  //           for multidimensional values, in which case the
  //           putative valuedim setting would defaults to 1
  //           for backwards compatibility.
  std::unordered_map<std::string,std::string> header = {
    {"meshtype", ""},
    {"xbase", ""},
    {"ybase", ""},
    {"zbase", ""},
    {"xstepsize", ""},
    {"ystepsize", ""},
    {"zstepsize", ""},
    {"xnodes", ""},
    {"ynodes", ""},
    {"znodes", ""},
    {"labels", ""}
  };

  // Open input file.
  //
  // NOTE: We need to open the file in binary mode, otherwise reading
  // the binary data block on Windows will terminate if a 0x1A (Ctrl-Z)
  // character is encountered. The only issue with reading in binary
  // mode is that on Windows lines are terminated with a carriage return
  // + newline (\r\n) pair, and in binary mode std::getline swallows the
  // newline but leaves the carriage return at the end of the returned
  // string. The documentation for the C++ default expression grammar
  // ECMAScript defines the "." atom thusly:
  //
  //   The Atom . matches and consumes any one character from the input
  //   string except for LineTerminator (U+000D, U+000A, U+2029, or
  //   U+2028)
  //
  // Newline is 0x0A and carriage return is 0x0D. (U+2028 and U+2029 are
  // the unicode "Line Separator" and "Paragraph Separator" characters,
  // respectively.) This means that the regexp ".*$" will not match ANY
  // string with a trailing \r. To work around this all regexps below
  // use "\r?$" to match end-of-line.
  //
  // My testing with the other standard regexp grammars (basic,
  // extended, awk, grep, and egrep) is mixed. With Visual C++ 20 "."
  // doesn't match carriage returns for any of the six. Conversely with
  // g++ 12, "." doesn't match carriage returns in ECMA, but it does in
  // the other five variants.
  //
  // The regexp code in this routine uses the default ECMA grammar,
  // because it is probably the most portable and best tested of the
  // six, but regardless one should test carefully because there are
  // significant differences in the regexp grammar between
  // compilers. For reference, I found this regexp sample at multiple
  // places online:
  //
  //   #include <iostream>
  //   #include <string>
  //   #include <regex>
  //
  //   int main()
  //   {
  //       std::string str = "zzxayyzz";
  //       std::regex re1(".*(a|xayy)"); // ECMA
  //       std::regex re2(".*(a|xayy)", std::regex::extended); // POSIX
  //
  //       std::cout << "Searching for .*(a|xayy) in zzxayyzz:\n";
  //       std::smatch m;
  //       std::regex_search(str, m, re1);
  //       std::cout << " ECMA (depth first search) match: " << m[0] << '\n';
  //       std::regex_search(str, m, re2);
  //       std::cout << " POSIX (leftmost longest)  match: " << m[0] << '\n';
  //   }
  //
  // This is intended to illustrate the difference between depth-first
  // search by ECMA and first+longest by POSIX; the output is suppose to
  // be:
  //
  //   Searching for .*(a|xayy) in zzxayyzz:
  //    ECMA (depth first search) match: zzxa
  //    POSIX (leftmost longest)  match: zzxayy
  //
  // However, in my testing Visual C++ gives
  //
  //    ECMA (depth first search) match: zzxayy
  //    POSIX (leftmost longest)  match: zzxayy
  //
  // and g++ produces
  //
  //    ECMA (depth first search) match: zzxa
  //    POSIX (leftmost longest)  match: zzxa
  //
  // FWIW, Tcl 8.6 agrees with Visual C++. Also, "." in Tcl matches
  // \r and \n.
  // YMMV.

  std::ifstream infile;
  infile.open(filename,std::ifstream::binary);
  if(!infile.good()) {
    std::string errmsg = "ERROR: Unable to open input file "
      + std::string(filename);
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_Oif","ReadFile",errmsg));
  }
  datablock.filename = filename;

  // Check magic
  std::smatch match;
  std::string line;
  std::getline(infile,line);
  if(!std::regex_search(line,match,
                        std::regex("^#\\s*OOMMF\\s+OIF\\s+(\\S+).*\r?$"))) {
    std::string errmsg
      = "ERROR: Input file " + std::string(filename)
      + " is not a valid OIF file.";
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_Oif","ReadFile",errmsg));
  }
  datablock.version = match[1];
  datablock.base_set = 0;
  datablock.stepsize_set = 0;
  datablock.labels.clear();
  datablock.data.clear();

  // Skip to header start. Ignore commend and segment records, if any.
  while(infile.good()) {
    line.clear();
    std::getline(infile,line);
    if(std::regex_search(line,std::regex("^#\\s*begin\\s*:\\s*header\\s*\r?$",
                                         std::regex_constants::icase))) {
      break;
    }
  }

  // Process Header
  line.clear();
  std::string buffer;
  bool continuation_line = 0;
  while(infile.good()) {
    buffer.clear();
    std::getline(infile,buffer);
    if(std::regex_search(buffer,std::regex("^(\\s*|#(\\s*|#.*))\r?$"))) {
      continue;  // Skip blank lines and comments
    }
    if(continuation_line) {
      // Strip leader
      if(std::regex_search(buffer,match,std::regex("^(#\\s*)"))) {
        buffer = match.suffix();
      }
    }
    // Does this line continue?
    if(buffer.back() == '\\') {
      continuation_line = 1;
      buffer.erase(buffer.end()-1);
    } else {
      continuation_line = 0;
    }
    line += buffer;
    if(!continuation_line) {
      std::string label;
      std::string value;
      if(ProcessHeaderLine(line,label,value)) {
        if(label == "end" && ToLower(value) == "header") {
          break;  // End of header
        }
        if(header.count(label) == 0) {
          std::string errmsg =
            "ERROR LINE: -->" + line + "<--\n"
            + "ERROR: Invalid header label: -->"
            + label + "<--, value: -->"
            + value + "<--";
          OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_Oif",
                                "ReadFile",errmsg));
        }
        header[label] = value;
      }
      line.erase();
    }
  }

  // Store header info in data struct
  if(header["xbase"].length()>0 && header["ybase"].length()>0
     && header["zbase"].length()>0) {
    datablock.xbase = std::stod(header["xbase"]);
    datablock.ybase = std::stod(header["ybase"]);
    datablock.zbase = std::stod(header["zbase"]);
    datablock.base_set = 1;
  }
  if(header["xstepsize"].length()>0 && header["ystepsize"].length()>0
     && header["zstepsize"].length()>0) {
    datablock.xstepsize = std::stod(header["xstepsize"]);
    datablock.ystepsize = std::stod(header["ystepsize"]);
    datablock.zstepsize = std::stod(header["zstepsize"]);
    datablock.stepsize_set = 1;
  }
  datablock.xnodes = std::stoi(header["xnodes"]);
  datablock.ynodes = std::stoi(header["ynodes"]);
  datablock.znodes = std::stoi(header["znodes"]);

  // Use Tcl_SplitList to convert label string into a list of strings.
  Nb_SplitList region_list;
  if(region_list.Split(header["labels"].c_str())!=TCL_OK) {
    // Input string not a valid Tcl list; Throw exception
    std::string errmsg = std::string("Format error in OIF header block---"
                           "\"labels\" string not a valid Tcl list: ");
    errmsg += header["labels"];
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_Oif","ReadFile",errmsg));
  }
  for(int i=0;i<region_list.Count();++i) {
    datablock.labels.push_back(region_list[i]);
  }

  // Skip to start of data block
  std::string teststr; // Match references into the test string, so
                      /// this must be declared outside the loop.
  while(infile.good()) {
    line.clear();
    std::getline(infile,line);
    // Testing has shown that the std::regex below can segfault if fed
    // binary data and/or very long strings. Perform some clean up before
    // hand off.
    bool bad_line = false;
    constexpr size_t max_header_line_length = 500; // Arbitrary?!
    if(line.size()>max_header_line_length) {
      bad_line = true;
      teststr = line.substr(0,max_header_line_length);
    } else {
      teststr = line;
    }
    size_t zeropos = teststr.find('\0');
    if(zeropos != std::string::npos) {
      bad_line = true;
      teststr = teststr.substr(0,zeropos);
    }

    // Does this look like a begin data line?
    if(!std::regex_search(teststr,match,
                         std::regex("^#\\s*begin\\s*(.)\\s*data\\s+",
                                    std::regex_constants::icase))) {
      continue; // Not a 'begin: data' line. Skip
    }

    // Looks like a data record. Examine more closely
    if(!bad_line && std::regex_search(teststr,match,
          std::regex("^#\\s*begin\\s*:\\s*data\\s+(\\S+)\\s*(\\d*)\\s*\r?$",
                     std::regex_constants::icase))) {
      // Good # Begin: data record found
      break;
    }

    // Otherwise the record looks like a mangled begin data record.
    // Try to identify the problem
    if(std::regex_search(teststr,match,
       std::regex("^#\\s*begin\\s*(.)\\s*data\\s+(\\S+)\\s*(\\d*)\\s*(.*)\r?$",
       std::regex_constants::icase))) {
      if(match[1].compare(":") != 0) {
        std::string errmsg
          = "ERROR: Invalid OIF file; Data block start record in input file "
          + std::string(filename) + " is missing ':' following \"Begin\"";
        OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_Oif","ReadFile",errmsg));
      }
      if(bad_line || match.str(match.size()-1).size()!= 0) {
        std::string errmsg
          = "ERROR: Invalid OIF file; Data block start record in input file "
          + std::string(filename) + " has trailing data before newline.";
        OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_Oif","ReadFile",errmsg));
      }
    }
    // Else report general data begin record error
    std::string errmsg
      = "ERROR: Invalid OIF file; Bad data block start record in input file "
      + std::string(filename);
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_Oif","ReadFile",errmsg));
  }
  if(!infile.good()) {
    std::string errmsg
      = "ERROR: No data block in input file " + std::string(filename);
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_Oif","ReadFile",errmsg));
  }

  // Read data depending on data block type
  DATA_TYPE maxval=0;
  const OC_INDEX itemcount
    = datablock.xnodes*datablock.ynodes*datablock.znodes;
  if(match[1] == "text") {
    while(infile.good()) {
      line.clear();
      std::getline(infile,line);
      if(std::regex_search(line,std::regex("^#\\s*end\\s*:\\s*data\\s+.*\r?$",
                                           std::regex_constants::icase))) {
        break;
      }
      DATA_TYPE val;
      std::stringstream ss(line);
      while(ss >> val) { // returns false if conversion fails
        if(val>maxval) maxval = val;
        datablock.data.push_back(val);
      }
    }
  } else if(match[1] == "binary") {
    // Binary data block check values. These are designed to test
    // byte order, accidental stripping of high bits, and channel
    // sensitivity to control codes (1A = Ctrl-Z, 1C is ASCII file
    // separator, and 04 is ASCII end of transmission). Also, FWIW,
    // the CHECK4 and CHECK8 values are non-negative values in the
    // corresponding signed integer type.
    const unsigned char CHECK1 = 0xFF;
    const uint16_t CHECK2 = 0xFF1A;
    const uint32_t CHECK4 = 0x04FF1A1C;
    const uint64_t CHECK8 = 0x07060504FF1C1A08;
    if(match[2] == "1") {
      unsigned char val;
      infile.read(reinterpret_cast<char*>(&val),sizeof(val));
      if(val != CHECK1) {
        std::string errmsg = "File byte order check failure in OIF file "
          + std::string(filename);
        OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_Oif","ReadFile",errmsg));
      }
      for(OC_INDEX i=0;i<itemcount && infile >> std::noskipws >> val; ++i) {
        datablock.data.push_back(val);
      }
    } else if(match[2] == "2") {
      uint16_t val;
      infile.read(reinterpret_cast<char*>(&val),sizeof(val));
#if OC_BYTEORDER == 1234
      Oc_Flip2(&val);
#elif OC_BYTEORDER != 4321
#     error Unsupported machine byte-order
#endif
      if(val != CHECK2) {
        std::string errmsg = "File byte order check failure in OIF file "
          + std::string(filename);
        OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_Oif","ReadFile",errmsg));
      }
      for(OC_INDEX i=0;i<itemcount && infile.good(); ++i) {
        infile.read(reinterpret_cast<char*>(&val),sizeof(val));
#if OC_BYTEORDER == 1234
        Oc_Flip2(&val);
#endif
        datablock.data.push_back(val);
      }
    } else if(match[2] == "4") {
      uint32_t val;
      infile.read(reinterpret_cast<char*>(&val),sizeof(val));
#if OC_BYTEORDER == 1234
      Oc_Flip4(&val);
#elif OC_BYTEORDER != 4321
#     error Unsupported machine byte-order
#endif
      if(val != CHECK4) {
        std::string errmsg = "File byte order check failure in OIF file "
          + std::string(filename);
        OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_Oif","ReadFile",errmsg));
      }
      for(OC_INDEX i=0;i<itemcount && infile.good(); ++i) {
        infile.read(reinterpret_cast<char*>(&val),sizeof(val));
#if OC_BYTEORDER == 1234
        Oc_Flip4(&val);
#endif
        datablock.data.push_back(val);
      }
    } else if(match[2] == "8") {
      uint64_t val;
      infile.read(reinterpret_cast<char*>(&val),sizeof(val));
#if OC_BYTEORDER == 1234
      Oc_Flip8(&val);
#elif OC_BYTEORDER != 4321
#     error Unsupported machine byte-order
#endif
      if(val != CHECK8) {
        std::string errmsg = "File byte order check failure in OIF file "
          + std::string(filename);
        OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_Oif","ReadFile",errmsg));
      }
      for(OC_INDEX i=0;i<itemcount && infile.good(); ++i) {
        infile.read(reinterpret_cast<char*>(&val),sizeof(val));
#if OC_BYTEORDER == 1234
        Oc_Flip8(&val);
#endif
        const Vf_Oif::DATA_TYPE tmpval = static_cast<Vf_Oif::DATA_TYPE>(val);
        assert(val == tmpval);
        datablock.data.push_back(tmpval);
      }
    } else {
      std::string errmsg = "ERROR reading OIF file" + std::string(filename)
        + ": ";
      if(match.str(2).size() == 0) {
        errmsg += std::string("Unspecified data binary block type");
      } else {
        errmsg += std::string("Invalid data binary block type: ")
          + match.str(2);
      }
      OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_Oif","ReadFile",errmsg));
    }
  } else {
    std::string errmsg = std::string("ERROR: Invalid data block type: ")
      + match.str(1);
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_Oif","ReadFile",errmsg));
  }
  // Note: No check for data block trailer
  infile.close();

  // Consistency checks
  if(datablock.data.size() != static_cast<size_t>(itemcount)) {
    std::string errmsg
      = "Datum read count " + std::to_string(datablock.data.size())
      + " does not match specified node dimensions "
      + std::to_string(datablock.xnodes) + " x "
      + std::to_string(datablock.ynodes) + " x "
      + std::to_string(datablock.znodes);
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_Oif","ReadFile",errmsg));
  }
  // Note: The labels record is optional, so it doesn't make sense
  //       to compare labels.size() vs. maxval;

  return maxval;
}

////////////////////////////////////////////////////////////////////////
