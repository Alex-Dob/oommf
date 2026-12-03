/* FILE: tclobjarray.cc          -*-Mode: c++-*-
 *
 * Wrapper for Tcl_Obj objects.  Inert if building against Tcl 8.0
 * or earlier.
 *
 * NOTICE: Please see the file ../../LICENSE
 *
 * Last modified on: $Date: 2011/07/07 05:04:59 $
 * Last modified by: $Author: donahue $
 */


#include <cstring>
#include "tclobjarray.h"

/* End includes */

////////////////////////////////////////////////////////////////////////
// Wrapper for Tcl_Obj**

#define NB_TCLOBJARRAY_ERRBUFSIZE 1024

void Nb_TclObjArray::Free()
{
  if(size>0) {
    for(OC_INDEX i=0;i<size;i++) {
      Tcl_DecrRefCount(arr[i]);
    }
    delete[] arr;
  }
  size=0;
  arr=NULL;
}

void Nb_TclObjArray::Alloc(OC_INDEX arrsize)
{
  if(arrsize<0) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Nb_TclObjArray","Alloc",
                          NB_TCLOBJARRAY_ERRBUFSIZE,
                          "Invalid arrsize=%d (must be non-negative)",
                          arrsize));
  }
  if(size>0) Free();
  if(arrsize==0) {
    size=0;
    arr=NULL;
  } else {
    arr = new Tcl_Obj*[arrsize];
    size=arrsize;
    for(OC_INDEX i=0;i<size;i++) {
      arr[i] = Tcl_NewObj();
      Tcl_IncrRefCount(arr[i]);
    }
  }
}

// Write interface routines.  These handle the 
// copy-on-write semantics of the Tcl referencing
// system.  We can included additional routines
// when needed.
void
Nb_TclObjArray::WriteString(OC_INDEX index,const char* cptr)
{
#ifndef NDEBUG
  if(index>=size || index<0) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Nb_TclObjArray",
                          "WriteString",NB_TCLOBJARRAY_ERRBUFSIZE+2000,
                          "Array out-of-bounds; index=%d, string=%.2000s",
                          index,cptr));
  }
#endif
  Tcl_Obj* obj = arr[index];
  if (Tcl_IsShared(obj)) {
    Tcl_Obj* tmp = obj;
    arr[index] = obj = Tcl_DuplicateObj(obj); // Create copy to write on
    Tcl_IncrRefCount(obj);
    Tcl_DecrRefCount(tmp);
  }
  Tcl_SetStringObj(obj,cptr, static_cast<Tcl_Size>(strlen(cptr)));
}

void
Nb_TclObjArray::WriteString(OC_INDEX index,const std::string& str)
{
  WriteString(index,str.c_str());
}

void
Nb_TclObjArray::WriteDouble(OC_INDEX index,double val)
{
#ifndef NDEBUG
  if(index>=size || index<0) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Nb_TclObjArray",
                          "WriteDouble",NB_TCLOBJARRAY_ERRBUFSIZE,
                          "Array out-of-bounds; index=%d, double=%g",
                          index,val));
  }
#endif
  Tcl_Obj* obj = arr[index];
  if (Tcl_IsShared(obj)) {
    Tcl_Obj* tmp = obj;
    arr[index] = obj = Tcl_DuplicateObj(obj); // Create copy to write on
    Tcl_IncrRefCount(obj);
    Tcl_DecrRefCount(tmp);
  }
  Tcl_SetDoubleObj(obj,val);
}

void
Nb_TclObjArray::WriteInt(OC_INDEX index,OC_INT4m val)
{
#ifndef NDEBUG
  if(index>=size || index<0) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Nb_TclObjArray",
                          "WriteInt",NB_TCLOBJARRAY_ERRBUFSIZE,
                          "Array out-of-bounds; index=%ld, int=%ld",
                          static_cast<long>(index),
                          static_cast<long>(val)));
  }
#endif
  Tcl_Obj* obj = arr[index];
  if (Tcl_IsShared(obj)) {
    Tcl_Obj* tmp = obj;
    arr[index] = obj = Tcl_DuplicateObj(obj); // Create copy to write on
    Tcl_IncrRefCount(obj);
    Tcl_DecrRefCount(tmp);
  }
  Tcl_SetIntObj(obj,val);
}

void
Nb_TclObjArray::WriteInt(OC_INDEX index,OC_INT8m val)
{
#ifndef NDEBUG
  if(index>=size || index<0) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Nb_TclObjArray",
                          "WriteLong",NB_TCLOBJARRAY_ERRBUFSIZE,
                          "Array out-of-bounds; index=%d, long=%ld",
                          index,val));
  }
#endif
  Tcl_Obj* obj = arr[index];
  if (Tcl_IsShared(obj)) {
    Tcl_Obj* tmp = obj;
    arr[index] = obj = Tcl_DuplicateObj(obj); // Create copy to write on
    Tcl_IncrRefCount(obj);
    Tcl_DecrRefCount(tmp);
  }
  Tcl_SetWideIntObj(obj,val);
}

void
Nb_TclObjArray::WriteList(OC_INDEX index,const Nb_TclObjArray& val)
{
#ifndef NDEBUG
  if(index>=size || index<0) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Nb_TclObjArray",
                          "WriteInt",NB_TCLOBJARRAY_ERRBUFSIZE,
                          "Array out-of-bounds; index=%ld, <list val>",
                          static_cast<long>(index)));
  }
#endif
  Tcl_Obj* obj = arr[index];
  if (Tcl_IsShared(obj)) {
    Tcl_Obj* tmp = obj;
    arr[index] = obj = Tcl_DuplicateObj(obj); // Create copy to write on
    Tcl_IncrRefCount(obj);
    Tcl_DecrRefCount(tmp);
  }
  Tcl_SetListObj(obj,static_cast<Tcl_Size>(val.size),val.arr);
}

void
Nb_TclObjArray::ReplaceObj(OC_INDEX index,NbTclObjPtr val)
{ // Increments refcount on val, decrements refcount on
  // current obj, and replaces current obj with val.
#ifndef NDEBUG
  if(index>=size || index<0) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Nb_TclObjArray",
                          "ReplaceObj",NB_TCLOBJARRAY_ERRBUFSIZE,
                          "Array out-of-bounds; index=%d, Tcl_Obj*=%p",
                          index,val));
  }
#endif
  Tcl_Obj* obj = arr[index];
  Tcl_IncrRefCount(val); // NB: Changing refcounts in this order
  Tcl_DecrRefCount(obj); //     allows obj == val.
  arr[index] = val;
}

std::string
Nb_TclObjArray::GetString(OC_INDEX index) const
{
#ifndef NDEBUG
  if(index>=size || index<0) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Nb_TclObjArray",
                          "GetString",NB_TCLOBJARRAY_ERRBUFSIZE,
                          "Array out-of-bounds; index=%d",
                          index));
  }
#endif
  return std::string(Tcl_GetString(arr[index]));
}
