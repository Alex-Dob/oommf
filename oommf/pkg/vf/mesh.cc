/* FILE: mesh.cc                -*-Mode: c++-*-
 *
 * Abstract mesh class and children
 *
 * Last modified on: $Date: 2016/02/24 20:34:19 $
 * Last modified by: $Author: donahue $
 */

#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>

#include <iterator>
#include <limits>
#include <string>
#include <vector>

#include "oc.h"
#include "nb.h"

#include "colorquantity.h"
#include "fileio.h"
#include "mesh.h"


/* End includes */     // This is an optional directive to build.tcl,
                       // that excludes the remainder of the file from
                       // '#include ".*"' dependency building


#define VF_MESH_ERRBUFSIZE 1024

namespace Vf {
  // Utility function for formatting a vector of character strings, such
  // as from mesh->GetValueUnits() or mesh->GetValueLabels().
  std::string TidyValues(std::vector<std::string> vals) {
    std::string result;
    if(vals.size() == 0) { return result; }
    // Remove any trailing empty strings

    // NB: std::vector::erase() takes an iterator as import, not a
    //     reverse_iterator. reverse_iterators have an iterator member,
    //     .base(), but it points not to *rit but rather one behind
    //     i.e., if rit -> element N, then rit.base() -> element N+1.
    //     (This is because pointers are allowed to point "one past the
    //     end" of a collection (i.e., rend()), but not "one before the
    //     beginning".) The standard idiom to convert a reverse iterator
    //     to an iterator is
    //
    //        std::next(rit).base()
    //
    //     However, in the case below rit points at the last element
    //     that we want to keep, so that rit.base() is actually already
    //     pointing to the first element we want to erase. Thus we don't
    //     need std::next(). (Moreover, std::next() will segfault if rit
    //     is pointing at begin(), since you can't iterate to before
    //     begin().)
    auto rit = std::find_if_not(vals.rbegin(), vals.rend(),
                       [](std::string str){return str.compare("")==0;});
    vals.erase(rit.base(),vals.end());
    if(vals.size() == 0) { return result; }

    // Are all entries identical?
    std::string first = vals[0];
    bool all_same = true;
    for(auto it = std::cbegin(vals)+1; it != std::cend(vals); ++it) {
      if(first.compare(*it)!=0) { // Differ
        all_same = false;  break;
      }
    }
    if(all_same) {
      return first;
    }
    // If not identical, create a comma separated string as the result
    result = first;
    for(auto it = std::cbegin(vals)+1; it != std::cend(vals); ++it) {
      result += ", " + *it;
    }
    return result;
  }
} // End namespace Vf


//////////////////////////////////////////////////////////////////////////
// Abstract Mesh class
template <typename T>
void Vf_Mesh<T>::SetFilename(const char* _Filename) {
  Filename = _Filename;
}
template <typename T>
void Vf_Mesh<T>::SetTitle(const char* _Title) {
  Title = _Title;
}
template <typename T>
void Vf_Mesh<T>::SetDescription(const char* _Description) {
  Description = _Description;
}
template <typename T>
void Vf_Mesh<T>::SetMeshUnit(const char* _MeshUnit) {
  MeshUnit = _MeshUnit;
}
template <typename T>
const char* Vf_Mesh<T>::GetName() const {
  return Filename.c_str();
}
template <typename T>
const char* Vf_Mesh<T>::GetTitle() const {
  return Title.c_str();
}
template <typename T>
const char* Vf_Mesh<T>::GetDescription() const {
  return Description.c_str();
}
template <typename T>
const char* Vf_Mesh<T>::GetMeshUnit() const {
  return MeshUnit.c_str();
}

template <typename T>
void Vf_Mesh<T>::FillDataBoundaryList
(Nb_List< Nb_Vec3<T> > &bdry) const
{ // Uses GetRange to produce a rectangular boundary
  // about the data.
  Nb_BoundingBox<T> range;
  GetRange(range);
  Nb_Vec3<T> minpt,maxpt;
  range.GetExtremes(minpt,maxpt);
  T zave=(minpt.z+maxpt.z)/2.0;
  minpt.z=maxpt.z=zave;
  bdry.SetFirst(minpt);
  bdry.Append(Nb_Vec3<T>(minpt.x,maxpt.y,zave));
  bdry.Append(maxpt);
  bdry.Append(Nb_Vec3<T>(maxpt.x,minpt.y,zave));
  bdry.Append(minpt);
}

template <typename T>
Vf::ShadeVec
Vf_Mesh<T>::GenericGetVecShade(const char* colorquantity,
                            OC_REAL8 coloroffset,OC_BOOL invert,
                            const Nb_Vec3<T>& v) const
{// NOTE: The input vector v is assumed to be pre-scaled, i.e., no
 //  DisplayValueScale or ValueMultiplier is applied inside this
 //  routine.  MagHints are used, however.

  Vf::ShadeVec shade; // Initializes to {0.5,0.5}

  T minsize=0.0,maxsize=1.0;
  if(MaxMagHint<1.0
     || GetDisplayValueScale()<std::numeric_limits<T>::max()/MaxMagHint) {
    maxsize = GetDisplayValueScale()*MaxMagHint;
  }
  if(MaxMagHint>MinMagHint) {
    minsize = maxsize*MinMagHint/MaxMagHint;
  }

  if(minsize>0.0 && fabs(v.x)<minsize
     && fabs(v.y)<minsize && fabs(v.z)<minsize) {
    // Overflow-protected min size check
    OC_REAL8m tmp,sum=0.0;
    tmp = v.x/minsize; sum += tmp*tmp;
    tmp = v.y/minsize; sum += tmp*tmp;
    tmp = v.z/minsize; sum += tmp*tmp;
    if(sum < 1.0 - 4 * OC_REAL4_EPSILON) {
      // OC_REAL4 is presumably already more precision
      // than is meaningful for shade.
      shade[0] = -1.0;
      return shade;
    }
  }
  Nb_Vec3<T> wv(static_cast<T>(v.x/maxsize),
                static_cast<T>(v.y/maxsize),
                static_cast<T>(v.z/maxsize));

  typename Vf_ColorQuantity<T>::ColorQuantityAttributes cqattrib
    = Vf_ColorQuantity<T>::GetAttributes(colorquantity);

  if(cqattrib.fcn) {
    (*(cqattrib.fcn))(wv,shade);
  } else if(strcmp("slice",colorquantity)==0) {
    // Slice color doesn't depend on vector components,
    // but rather position.  Technically, we should
    // probably return 0.5 or -1 here, but as a convenience
    // to calls from the coords display, we'll treat v here
    // as referring to the position, and furthermore expand
    // to maximum range
    if(v.z<0)      shade[0]=0.0;
    else if(v.z>0) shade[0]=1.0;
    else           shade[0]=0.5;
  } else if(strcmp("none",colorquantity)==0) {
    // For efficiency, "none" is handled by the mesh rather than the
    // generic interface, but it's suppose to return shade = 0.5, so
    // we can handle it here.
    shade[0]=0.5;
  } else {
    shade[0] = -1.0;
    return shade;  // Unsupported color quantity
  }

  // Make coloroffset and invert adjustments
  if(cqattrib.edge == Vf_ColorQuantity<T>::EdgeType::Periodic) {
    // Assume at this point that 0.0 <= shade[0] <= 1.0.
    if(coloroffset != 0.0) {
      // NB: If no coloroffset shift is requested, then don't change
      // shade[0] == 1.0 to 0.0.
      shade[0] += coloroffset;
      shade[0] -= floor(shade[0]);
    }
  } else { // Hard limit
    shade[0] += coloroffset;
    if(shade[0] > 1.0)      shade[0] = 1.0;
    else if(shade[0] < 0.0) shade[0] = 0.0;
  }
  if(invert) {
    shade[0] = 1.0f - shade[0];
    shade[1] = 1.0f - shade[1];
  }

  return shade;
}

template <typename T>
void Vf_Mesh<T>::GetZslice(T zlow,T zhigh,T& zslicelow,T& zslicehigh)
{ // Calls (virtual) islice-version of GetZslice, but converts
  // from integer back to mesh coordinates.  Useful for emulating
  // slice-based display in non-slice-based code.

  OC_INDEX islicelow,islicehigh,islicecount;
  GetZslice(zlow,zhigh,islicelow,islicehigh);
  islicecount=GetZsliceCount();

  T zstart,zstep;
  GetZsliceParameters(zstart,zstep);  // NB: zstep may be negative

  T zend = zstart + zstep*islicecount;

  if(islicecount<=1) {
    T slop = (fabs(zstart)+fabs(zend)) * std::numeric_limits<T>::epsilon();
    if(slop==0.0) slop =  std::numeric_limits<T>::epsilon();
    if(zstep>0.0) {
      zslicelow  = static_cast<T>(zstart - slop);
      zslicehigh = static_cast<T>(zend + slop);
    } else {
      zslicelow  = static_cast<T>(zend - slop);
      zslicehigh = static_cast<T>(zstart + slop);
    }
    return;
  }

  // Compute limits, shifted "down" by one half step
  T za = zstart + (islicelow-0.5)*zstep;
  T zb = zstart + (islicehigh-0.5)*zstep;

  // Shift range a little to guarantee inclusion of lower limit and
  // exclude upper limit (the islice interface return includes islicelow
  // but excludes islicehigh).  Strictly speaking, the shifting
  // shouldn't really be necessary because the preceding slice limit
  // code sets the edges midway between the actual cell sample levels.
  if(zstep>0.0) {
    zslicelow  = za - 1*std::numeric_limits<T>::epsilon()*zstep;
    zslicehigh = zb - 1*std::numeric_limits<T>::epsilon()*zstep;
  } else {
    zslicelow  = zb - 1*std::numeric_limits<T>::epsilon()*zstep;
    zslicehigh = za - 1*std::numeric_limits<T>::epsilon()*zstep;
  }
}

// Determine smallest and largest magnitude across all vectors in mesh.
// This does *not* include DisplayValueScale scaling, but does include
// ValueMultiplier.
template <typename T>
void Vf_Mesh<T>::GetValueMagSpan
(Nb_Vec3<T>& min_pos_export,
 std::vector<T>& min_val_export,
 T& min_mag_export,
 Nb_Vec3<T>& max_pos_export,
 std::vector<T>& max_val_export,
 T& max_mag_export) const
{
  if(ValDim<1) { return; }
  if(GetSize() == 0) {
    min_pos_export = max_pos_export = Nb_Vec3<T>(0.,0.,0.);
    min_val_export = max_val_export = std::vector<T>(ValDim,0.);
    return;
  }

  // To protect against under- and over-flow, a non-zero vector v
  // magnitude is represented by two values, a and b, where
  //
  //    a = max_i(abs(v_i)),  b = \sum_i (v_i/a)^2
  //
  // so |v| = a.sqrt(b). Note that 1 <= b <= ValDim, thus
  //
  //     a <= |v| <= sqrt(ValDim).a,
  //
  // which may be used to avoid computing b in some cases.

  const T sqrt_N = sqrt(ValDim);

  std::unique_ptr<Vf_Mesh_Index> key;
  Nb_Vec3<T>     pos, min_pos, max_pos;
  std::vector<T> val, min_val, max_val;

  T min_mag = std::numeric_limits<T>::max();
  T max_mag = -1;

  for(bool keychk = GetFirstPt(key,pos,val) ;
      keychk ;
      keychk = GetNextPt(key,pos,val)) {
    // Find max |val[i]|
    T a = 0;
    for(auto elt : val) {
      elt = std::abs(elt);
      if(elt>a) { a = elt; }
    }
    if(min_mag <= a && a*sqrt_N <= max_mag) {
      continue; // |val| is not new extremal
    }
    // Compute b
    T mag = 0;
    if(a>0) {
      T b = 0;
      for(auto elt : val) {
        elt /= a;
        b += elt*elt;
      }
      mag = a*sqrt(b);
    }
    if(mag < min_mag) { // New minimum
      min_mag = mag;  min_pos = pos;  min_val = val;
    }
    if(mag > max_mag) { // New maximum
      max_mag = mag;  max_pos = pos;  max_val = val;
    }
  }

  min_pos_export = min_pos;
  max_pos_export = max_pos;

  for(auto& elt : min_val) { elt *= ValueMultiplier; }
  min_val_export = min_val;
  min_mag_export = min_mag *= ValueMultiplier;

  for(auto& elt : max_val) { elt *= ValueMultiplier; }
  max_val_export = max_val;
  max_mag_export = max_mag *= ValueMultiplier;
}

template <typename T>
void Vf_Mesh<T>::GetValueMagSpan
(T& min_export,T& max_export) const
{
  Nb_Vec3<T> min_pos, max_pos;
  std::vector<T> min_val, max_val;
  GetValueMagSpan(min_pos,min_val,min_export,
                  max_pos,max_val,max_export);
}


// Determine smallest and largest magnitude across all vectors in mesh,
// excluding zero vectors. Otherwise, the same as GetValueMagSpan.
template <typename T>
void Vf_Mesh<T>::GetNonZeroValueMagSpan
(Nb_Vec3<T>& min_pos_export,
 std::vector<T>& min_val_export,
 T& min_mag_export,
 Nb_Vec3<T>& max_pos_export,
 std::vector<T>& max_val_export,
 T& max_mag_export) const
{
  if(ValDim<1) { return; }
  if(GetSize() == 0) {
    min_pos_export = max_pos_export = Nb_Vec3<T>(0.,0.,0.);
    min_val_export = max_val_export = std::vector<T>(ValDim,0.);
    return;
  }
  const T sqrt_N = sqrt(ValDim);

  std::unique_ptr<Vf_Mesh_Index> key;
  Nb_Vec3<T>     pos, min_pos, max_pos;
  std::vector<T> val, min_val, max_val;

  T min_mag = std::numeric_limits<T>::max();
  T max_mag = -1;

  for(bool keychk = GetFirstPt(key,pos,val);
      keychk;
      keychk = GetNextPt(key,pos,val)) {
    // Find max |val[i]|
    T a = 0;
    for(auto elt : val) {
      elt = std::abs(elt);
      if(elt>a) { a = elt; }
    }
    if(a == 0.0) {
      continue; // Zero vector
    }
    if(min_mag <= a && a*sqrt_N <= max_mag) {
      continue; // |val| is not new extremal
    }
    // Compute b
    T b = 0;
    for(auto elt : val) {
      elt /= a;
      b += elt*elt;
    }
    T mag = a*sqrt(b);
    if(mag < min_mag) { // New minimum
      min_mag = mag;  min_pos = pos;  min_val = val;
    }
    if(mag > max_mag) { // New maximum
      max_mag = mag;  max_pos = pos;  max_val = val;
    }
  }

  if(max_mag <= 0.0) {
    // All values are zero
    min_pos_export = max_pos_export = pos;
    min_val_export = max_val_export = val;
    min_mag_export = max_mag_export = 0.0;
    return;
  }

  min_pos_export = min_pos;
  max_pos_export = max_pos;

  for(auto& elt : min_val) { elt *= ValueMultiplier; }
  min_val_export = min_val;
  min_mag_export = min_mag *= ValueMultiplier;

  for(auto& elt : max_val) { elt *= ValueMultiplier; }
  max_val_export = max_val;
  max_mag_export = max_mag *= ValueMultiplier;
}

template <typename T>
void Vf_Mesh<T>::GetNonZeroValueMagSpan
(T& min_export,T& max_export) const
{
  Nb_Vec3<T> min_pos, max_pos;
  std::vector<T> min_val, max_val;
  GetNonZeroValueMagSpan(min_pos,min_val,min_export,
                         max_pos,max_val,max_export);
}

// Compute vector mean value.  Each node is weighted equally.  The
// value does *not* include DisplayValueScale scaling, but does
// include ValueMultiplier.
template <typename T>
void Vf_Mesh<T>::GetValueMean(std::vector<T>& meanvalue) const
{
  std::vector<T> sum(ValDim,0.0);
  if(GetSize()>0) {
    std::unique_ptr<Vf_Mesh_Index> key;
    Nb_Vec3<T> pos;  // Not used
    std::vector<T> val;
    for(bool keychk = GetFirstPt(key,pos,val);
        keychk; keychk = GetNextPt(key,pos,val)) {
      for(size_t i=0;i<ValDim;++i) { sum[i] += val[i]; }
    }
    const T mult = ValueMultiplier/GetSize();
    for(size_t i=0;i<ValDim;++i) { sum[i] *= mult; }
  }
  meanvalue = sum;
}

// Compute the Root mean square (RMS) of the norm of the node vectors.
// Each node is weighted equally.  The value does *not* include
// DisplayValueScale scaling, but does include ValueMultiplier.
// NOTE: This code includes NO over/underflow protection.
template <typename T>
T Vf_Mesh<T>::GetValueRMS() const
{
  if(ValDim<1 || GetSize()<1) return 0.0;
  T sumsq = 0.0;
  std::unique_ptr<Vf_Mesh_Index> key;
  Nb_Vec3<T> pos;  // Not used
  std::vector<T> val;
  for(bool keychk = GetFirstPt(key,pos,val);
      keychk; keychk = GetNextPt(key,pos,val)) {
    T vsq = val[0]*val[0];
    for(size_t j=1;j<ValDim;++j) {
      vsq += val[j]*val[j];
    }
    sumsq += vsq;
  }
  return std::abs(ValueMultiplier) * sqrt(sumsq/GetSize());
}

// Computes \sum_i (\sum_j |v_i_j|) / N, where 0 <= i < N=GetSize(),
// 0 <= j < ValDim.  Each node is weighted equally.  The value does
// *not* include DisplayValueScale scaling, but does include
// ValueMultiplier.
template <typename T>
T Vf_Mesh<T>::GetValueL1() const
{
  if(ValDim<1 || GetSize()<1) return 0.0;
  T sum = 0.0;
  std::unique_ptr<Vf_Mesh_Index> key;
  Nb_Vec3<T> pos;  // Not used
  std::vector<T> val;
  for(bool keychk = GetFirstPt(key,pos,val);
      keychk; keychk = GetNextPt(key,pos,val)) {
    T v = std::abs(val[0]);
    for(size_t j=1;j<ValDim;++j) {
      v += std::abs(val[j]);
    }
    sum += v;
  }
  return std::abs(ValueMultiplier) * (sum/GetSize());
}


// Subtract values of one mesh from the other.
template <typename T>
OC_BOOL Vf_Mesh<T>::SubtractMesh(const Vf_Mesh& other)
{
  if(GetSize() != other.GetSize() ||
     GetValueDimension() != other.GetValueDimension()) {
    return 1; // Meshes aren't compatible
  }
  const size_t valdim = GetValueDimension();
  const T scale = other.GetValueMultiplier()/GetValueMultiplier();
  std::unique_ptr<Vf_Mesh_Index> key1;
  std::unique_ptr<Vf_Mesh_Index> key2;
  Nb_Vec3<T> loc1, loc2;
  std::vector<T> val1, val2;
  if(GetFirstPt(key1,loc1,val1) && other.GetFirstPt(key2,loc2,val2)) {
    do {
      for(size_t i=0; i<valdim; ++i) {
        val1[i] -= scale*val2[i];
      }
      SetNodeValue(key1.get(),val1);
    } while(GetNextPt(key1,loc1,val1) && other.GetNextPt(key2,loc2,val2));
  }

  return 0;
}

// Compute pointwise vector (cross) product of two meshes, storing the
// results in the first mesh, i.e., *this ^= other.  If the value
// dimension != 3 for either *this or other, then truncates or zero pads
// as necessary to create 3-vectors, computes the cross product, and
// stores the smaller of 3 or *this value dimension in *this.
// NB: The meshes must have the same length, but the node locations are
//     otherwise ignored.
template <typename T>
OC_BOOL Vf_Mesh<T>::CrossProductMesh(const Vf_Mesh& other)
{
  if(GetSize() != other.GetSize()) {
    return 1; // Meshes aren't the same size
  }
  std::unique_ptr<Vf_Mesh_Index> key1;
  std::unique_ptr<Vf_Mesh_Index> key2;
  const T scale = other.GetValueMultiplier()/GetValueMultiplier();

  if(ValDim == 3 && other.ValDim == 3) {
    // Usual case
    Nb_LocatedVector<T> lv1,lv2;
    if(GetFirstPt(key1,lv1) && other.GetFirstPt(key2,lv2)) {
      do {
        lv1.value ^= (scale*lv2.value);
        SetNodeValue(key1.get(),lv1.value);
      } while(GetNextPt(key1,lv1) && other.GetNextPt(key2,lv2));
    }
  } else {
    // Wonky value dim != 3 case
    std::vector<T> val1, val2;
    Nb_Vec3<T> loc1, loc2;
    Nb_Vec3<T> t1, t2;
    if(GetFirstPt(key1,loc1,val1) && other.GetFirstPt(key2,loc2,val2)) {
      do {
        t1.x = (ValDim>0 ? val1[0] : 0.0); // Copy up to
        t1.y = (ValDim>1 ? val1[1] : 0.0); // three value
        t1.z = (ValDim>2 ? val1[2] : 0.0); // components.
        t2.x = (other.ValDim>0 ? val2[0] : 0.0);
        t2.y = (other.ValDim>1 ? val2[1] : 0.0);
        t2.z = (other.ValDim>2 ? val2[2] : 0.0);
        t1 ^= (scale*t2);
        if(ValDim>0) val1[0] = t1.x;
        if(ValDim>1) val1[1] = t1.y;
        if(ValDim>2) val1[2] = t1.z;
        SetNodeValue(key1.get(),val1);
      } while(GetNextPt(key1,loc1,val1) && other.GetNextPt(key2,loc2,val2));
    }
  }

  return 0;
}

//////////////////////////////////////////////////////////////////////////
// Helper function for Vf_Mesh child ::ColorQuantityTransforms(), which
// meets the needs for the standard color quantities.
static OC_BOOL ColorQuantityTransformHelper
(const Nb_DString flipstr,
 const Nb_DString& quantity_in,OC_REAL8 coloroffset_in,OC_BOOL invert_in,
 Nb_DString& quantity_out,OC_REAL8& coloroffset_out,OC_BOOL& invert_out)
{
  // Break flipstr into components. (Note: std::string.data() member
  // returns a const char*, so use std::vector<char> instead.)
  const char* parsestr=" \t\n:";
  std::vector<char> flipbuf(flipstr.GetStr(),
                            flipstr.GetStr() + flipstr.Length() + 1);
  char* nexttoken=flipbuf.data(); // Writeable, exception-safe buffer
  char *token1 = Nb_StrSep(&nexttoken,parsestr);
  char *token2 = Nb_StrSep(&nexttoken,parsestr);
  char *token3 = Nb_StrSep(&nexttoken,parsestr);
  if(token1[0]=='\0' || strlen(token1)>2 ||
     token2[0]=='\0' || strlen(token2)>2 ||
     token3[0]=='\0' || strlen(token3)>2) { // Partial check
    OC_THROW(Oc_Exception(__FILE__,__LINE__,NULL,
                          "ColorQuantityTransformHelper",
                          VF_MESH_ERRBUFSIZE+200,
                          "Bad flipstr parameter: %.200s",
                          flipstr.GetStr()));
  }

  // Transform
  quantity_out = quantity_in;
  coloroffset_out = coloroffset_in;
  invert_out = invert_in;
  if(strcmp(quantity_in.GetStr(),"x")==0) {
    quantity_out[0]=token1[strlen(token1)-1];
    if(token1[0]=='-') invert_out = !invert_out;
  } else if(strcmp(quantity_in.GetStr(),"y")==0) {
    quantity_out[0]=token2[strlen(token2)-1];
    if(token2[0]=='-') invert_out = !invert_out;
  } else if(strcmp(quantity_in.GetStr(),"z")==0) {
    quantity_out[0]=token3[strlen(token3)-1];
    if(token3[0]=='-') invert_out = !invert_out;
  } else if(strcmp(quantity_in.GetStr(),"xy-angle")==0) {
    char a1=token1[strlen(token1)-1];
    char a2=token2[strlen(token2)-1];
    if(a2=='x' || a1=='z') {
      char t=a1; a1=a2; a2=t;
      coloroffset_out-=0.25;
      invert_out = !invert_out;
    }
    quantity_out[0]=a1;  // Make sure coords are in
    quantity_out[1]=a2;  // canonical order.
    if(token1[0]=='-') coloroffset_out += 0.5;
    if(token2[0]=='-') invert_out = !invert_out;
    if(token3[0]=='-') invert_out = !invert_out;
  } else if(strcmp(quantity_in.GetStr(),"xz-angle")==0) {
    char a1=token1[strlen(token1)-1];
    char a2=token3[strlen(token3)-1];
    if(a2=='x' || a1=='z') {
      char t=a1; a1=a2; a2=t;
      coloroffset_out-=0.25;
      invert_out = !invert_out;
    }
    quantity_out[0]=a1;  // Make sure coords are in
    quantity_out[1]=a2;  // canonical order.
    if(token1[0]=='-') coloroffset_out += 0.5;
    if(token3[0]=='-') invert_out = !invert_out;
    if(token2[0]=='-') invert_out = !invert_out;
  } else if(strcmp(quantity_in.GetStr(),"yz-angle")==0) {
    char a1=token2[strlen(token2)-1];
    char a2=token3[strlen(token3)-1];
    if(a2=='x' || a1=='z') {
      char t=a1; a1=a2; a2=t;
      coloroffset_out-=0.25;
      invert_out = !invert_out;
    }
    quantity_out[0]=a1;  // Make sure coords are in
    quantity_out[1]=a2;  // canonical order.
    if(token2[0]=='-') coloroffset_out += 0.5;
    if(token3[0]=='-') invert_out = !invert_out;
    if(token1[0]=='-') invert_out = !invert_out;
  } else {
    // Otherwise, no change
  }

  OC_BOOL change = 1;
  if(strcmp(quantity_in.GetStr(),quantity_out.GetStr())==0
     && coloroffset_in == coloroffset_out
     && invert_in == invert_out) {
    change = 0;
  }

  return change;
}

//////////////////////////////////////////////////////////////////////////
// Regular 3D grid of T ValDim-vectors

// The following constructor should be called from file input functions.
template <typename T>
Vf_GridVec<T>::Vf_GridVec(size_t ValDim_,
                          const char* filename,
                          const char* title,const char* desc,
                          const char* meshunit,
                          const std::vector<std::string>& valueunits,
                          const std::vector<std::string>& valuelabels,
                          T valuemultiplier,
                          OC_INDEX newi,OC_INDEX newj,OC_INDEX newk,
                          const Nb_Vec3<T> &basept,
                          const Nb_Vec3<T> &gridstep,
                          const Nb_BoundingBox<T> &newdatarange,
                          const Nb_BoundingBox<T> &newrange,
                          const Nb_List< Nb_Vec3<T> > *newboundary)
: Vf_Mesh<T>(ValDim_,filename,title,desc,meshunit,
             valueunits,valuelabels,valuemultiplier)
{
  if(valueunits.size() != ValDim_ || valuelabels.size() != ValDim_) {
    std::string errmsg = "ValueUnits and/or ValueLabels length ("
      + std::to_string(valueunits.size()) + ", "
      + std::to_string(valuelabels.size())
      + ") not equal to value dimension ("
      + std::to_string(ValDim_) + ")";
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_GridVec<T>","Vf_GridVec<T>",
                          errmsg));
  }
  SetDimens(newi,newj,newk);
  coords_base=basept;
  coords_step=gridstep;
  if(coords_step.x==0.) coords_step.x=1.;
  if(coords_step.y==0.) coords_step.y=1.;
  if(coords_step.z==0.) coords_step.z=1.;
  data_range=newdatarange;
  range=newrange;
  if(newboundary!=nullptr) {
    boundary_from_data=0;
    boundary = *newboundary;
  } else {
    boundary_from_data=1;
    FillDataBoundaryList(boundary);
  }
}

// Problem <-> Nodal Coordinates Conversion Routines
// The conversion from nodes to problem coordinates is
//    (i,j,k) -> base+(i*step.x,j*step.y,k*step.z).
// NOTE 1: The grid vector access functions, e.g., operator(), access
//   via the integral "nodal" coordinates, *not* in terms of the
//   (real valued) problem coordinates.
// NOTE 2: The values in coords_step are guaranteed to be !=0,
//   but may be negative!  However, GetStdStep() (below), returns
//   a value >0.
// NOTE 3: The coords conversion routines don't preserve order
//   if step.? is negative, e.g., say (min.x,min.y) < (max.x,max.y)
//   going in, but step.x is negative.  Then after conversion,
//   min.y~ will still be < max.y~, but now min.x~>max.x~.

template <typename T>
Nb_Vec3<T>
Vf_GridVec<T>::NodalToProblemCoords(Nb_Vec3<T> const &w_nodal)
  const
{
  Nb_Vec3<T> v(w_nodal);
  v.x*=coords_step.x;
  v.y*=coords_step.y;
  v.z*=coords_step.z;
  v+=coords_base;
  return v;
}

template <typename T>
Nb_Vec3<T>
Vf_GridVec<T>::ProblemToNodalCoords
(Nb_Vec3<T> const &v_problem) const
{
  Nb_Vec3<T> w(v_problem);
  w-=coords_base;
  w.x/=coords_step.x;
  w.y/=coords_step.y;
  w.z/=coords_step.z;
  return w;
}

template <typename T>
void
Vf_GridVec<T>::GetRange
(Nb_BoundingBox<T> &myrange) const
{
  myrange=range;
}

template <typename T>
void
Vf_GridVec<T>::GetDataRange
(Nb_BoundingBox<T> &myrange) const
{
  myrange=data_range;
}

template <typename T>
T Vf_GridVec<T>::GetStdStep() const
{ // Returns smallest step among those coordinate directions
  // with dimensions of at least 2.
  OC_INDEX isize,jsize,ksize;
  GetSpatialDimensions(isize,jsize,ksize);
  T minstep = std::numeric_limits<T>::max();
  if(isize>1) minstep = fabs(coords_step.x);
  if(jsize>1 && minstep>fabs(coords_step.y)) {
    minstep=fabs(coords_step.y);
  }
  if(ksize>1 && minstep>fabs(coords_step.z)) {
    minstep=fabs(coords_step.z);
  }
  if(isize<2 && jsize<2 && ksize<2) {
    // Special handling for 1 cell meshes
    minstep = OC_MIN(fabs(coords_step.x),
                     OC_MIN(fabs(coords_step.y),fabs(coords_step.z)));
  }
  return minstep;
}

template <typename T>
OC_INDEX Vf_GridVec<T>::ColorQuantityTypes
(Nb_List<Nb_DString> &types) const
{
  types.Clear();
  for(const std::string& str : Vf_ColorQuantity<T>::GetNames()) {
    types.Append(str.c_str());
  }
  // Additional, nonbase mesh-supplied types.
  // NB: The strings here must exactly match the if/else block in
  // Vf_GridVec<T>::::GetDisplayList().

  types.Append(Nb_DString("slice")); // Note: For historical reasons
  /// this is quantity is called ZSLICE in the code, but the name
  /// exported to the user interface is now just "slice", to more
  /// accurately describe the quantity in the case were the user has
  /// applied an axis transformation.

  // Commit 61717ff7db03f96298dbd6b0e586a097ab0f16c8 (4-Apr-2024) used
  // unicode characters to represent and select |curl| and curl_z, namely
  //
  //                                     nabla : unicode U+2207
  //                              times symbol : unicode U+00D7
  //    mathematical left/right angle brackets : unicode U+27E8/U+27E9
  //               combining circumflex symbol : U+0302
  //
  // The U+27E8/U+27E9 brackets were selected because they use less
  // horizontal space than U+3008/U+3009 left/right angle brackets or the
  // ASCII </>. But this points to one problem with the unicode
  // transcriptions: There are multiple unicode codepoints that display
  // rather similarly, which could make hand editing of mmdisp .config
  // configurations tricky. Another issue is the presently dodgy unicode
  // support on Windows.
  //   Apparently in some quarters the text notation "rot" is used in
  // place of "curl", which argues in favor of using the "nabla x"
  // notation, but even so, everything considered, it is probably best to
  // use ASCII characters for color quantity labels.

  types.Append(Nb_DString("div"));
  types.Append(Nb_DString("|curl|"));
  types.Append(Nb_DString("curl_x"));
  types.Append(Nb_DString("curl_y"));
  types.Append(Nb_DString("curl_z"));
  types.Append(Nb_DString("none"));
  return types.GetSize();
}

template <typename T>
OC_BOOL Vf_GridVec<T>::ColorQuantityTransform
(const Nb_DString flipstr,
 const Nb_DString& quantity_in,OC_REAL8 coloroffset_in,OC_BOOL invert_in,
 Nb_DString& quantity_out,OC_REAL8& coloroffset_out,OC_BOOL& invert_out) const
{
  if(strcmp(quantity_in.GetStr(),"curl_x")!=0 &&
     strcmp(quantity_in.GetStr(),"curl_y")!=0 &&
     strcmp(quantity_in.GetStr(),"curl_z")!=0) {
    // Base transforms suffice
    return ColorQuantityTransformHelper(flipstr,quantity_in,coloroffset_in,
                                        invert_in,quantity_out,
                                        coloroffset_out,invert_out);
  }
  // Else process curl component quantities

  // Break flipstr into components (this code based off
  // ColorQuantityTransformHelper())
  const char* parsestr=" \t\n:";
  std::vector<char> flipbuf(flipstr.GetStr(),
                       flipstr.GetStr() + flipstr.Length() + 1);
  char* nexttoken=flipbuf.data();
  char* token1 = Nb_StrSep(&nexttoken,parsestr);
  char* token2 = Nb_StrSep(&nexttoken,parsestr);
  char* token3 = Nb_StrSep(&nexttoken,parsestr);
  if(token1[0]=='\0' || strlen(token1)>2 ||
     token2[0]=='\0' || strlen(token2)>2 ||
     token3[0]=='\0' || strlen(token3)>2) { // Partial check
    OC_THROW(Oc_Exception(__FILE__,__LINE__,NULL,
                          "Vf_GridVec<T>::ColorQuantityTransform",
                          VF_MESH_ERRBUFSIZE+200,
                          "Bad flipstr parameter: %.200s",
                          flipstr.GetStr()));
  }

  // Transform. Note that the component curl quantities depend
  // only on the mapping of the specified component. Transforms
  // on the other two components have no effect.
  quantity_out = quantity_in;
  coloroffset_out = coloroffset_in;
  invert_out = invert_in;
  OC_BOOL change = 1;
  if(strcmp(quantity_in.GetStr(),"curl_x")==0) {
    // Replace curl_x with curl_<token1>
    quantity_out[5]=token1[strlen(token1)-1];
    if(token1[0]=='-') invert_out = !invert_out;
  } else if(strcmp(quantity_in.GetStr(),"curl_y")==0) {
    // Replace curl_y with curl_<token2>
    quantity_out[5]=token2[strlen(token2)-1];
    if(token2[0]=='-') invert_out = !invert_out;
  } else if(strcmp(quantity_in.GetStr(),"curl_z")==0) {
    // Replace curl_z with curl_<token3>
    quantity_out[5]=token3[strlen(token3)-1];
    if(token3[0]=='-') invert_out = !invert_out;
  } else {
    // Safety: this should be unreachable code
    OC_THROW(Oc_Exception(__FILE__,__LINE__,NULL,
                          "Vf_GridVec<T>::ColorQuantityTransform",
                          VF_MESH_ERRBUFSIZE+200,
                          "Bad color quantity: %.200s",
                          quantity_in.GetStr()));
  }
#if 0
  if(strcmp(quantity_in.GetStr(),quantity_out.GetStr())==0
     && invert_in == invert_out) {
    change = 0;
  }
#endif // 0
  return change;
}

template <typename T>
OC_BOOL Vf_GridVec<T>::FindClosest
(const Nb_Vec3<T> &pos,
 Nb_LocatedVector<T> &lv)
{ // TODO: Multidimension replacement for Nb_LocatedVector
  OC_BOOL inmesh = 1;
  Nb_Vec3<T> npos=ProblemToNodalCoords(pos);
  OC_INDEX i,isize,j,jsize,k,ksize;
  GetSpatialDimensions(isize,jsize,ksize);
  i=OC_INDEX(OC_ROUND(npos.x));
  if(i<0) {
    i=0;       inmesh=0;
  } else if(i>=isize) {
    i=isize-1; inmesh=0;
  }
  j=OC_INDEX(OC_ROUND(npos.y));
  if(j<0) {
    j=0;       inmesh=0;
  } else if(j>=jsize) {
    j=jsize-1; inmesh=0;
  }
  k=OC_INDEX(OC_ROUND(npos.z));
  if(k<0) {
    k=0;       inmesh=0;
  } else if(k>=ksize) {
    k=ksize-1; inmesh=0;
  }

  lv.value.x = (ValDim>0 ? ((*this)(i,j,k))[0] : 0.0); // Copy over first
  lv.value.y = (ValDim>1 ? ((*this)(i,j,k))[1] : 0.0); // three value
  lv.value.z = (ValDim>2 ? ((*this)(i,j,k))[2] : 0.0); // components

  lv.location=NodalToProblemCoords(Nb_Vec3<T>(T(i),T(j),T(k)));
  return inmesh;
}

template <typename T>
void Vf_GridVec<T>::GetZsliceParameters(T& zslicebase,T& zstep)
{
  zslicebase = coords_base.z;
  zstep = coords_step.z;
}

template <typename T>
void Vf_GridVec<T>::GetZslice(T zlow,T zhigh,
                             OC_INDEX& islicelow,OC_INDEX& islicehigh)
{ // Coordinate this with the method used in GetDisplayList()
  // The exports should be interpreted as including islicelow,
  // and everything above up to but not including islicehigh.

  OC_INDEX isize,jsize,ksize;
  GetSpatialDimensions(isize,jsize,ksize);
  OC_INDEX maxslice = ksize; // NB: [2] is z-axis
  T zstepsize = fabs(coords_step.z);

  // The mmDisp interface displays 4 decimal digits; so, if
  // |zhigh-zlow| is within 0.00051 of zstepsize, then assume
  // the requester really wants exactly one slice.
  const T interface_error = 0.00051;
  if(fabs(fabs(zhigh-zlow)-zstepsize) < interface_error * zstepsize) {
    // First handle some special rounding cases
    T zbottom = coords_base.z;
    T ztop = coords_base.z + (maxslice-1)*coords_step.z;
    if(coords_step.z<0) {
      if(fabs(zlow-zbottom) < interface_error * zstepsize){
        islicelow=0; islicehigh=1; return;
      }
      if(fabs(zhigh-ztop)< interface_error * zstepsize){
        islicelow=maxslice-1; islicehigh=maxslice; return;
      }
    } else {
      if(fabs(zhigh-zbottom) < interface_error * zstepsize){
        islicelow=0; islicehigh=1; return;
      }
      if(fabs(zlow-ztop)< interface_error * zstepsize){
        islicelow=maxslice-1; islicehigh=maxslice; return;
      }
    }

    // Otherwise, find the slice nearest the middle of the
    // requested range
    islicelow =
      static_cast<OC_INDEX>(OC_ROUND((zlow+zhigh-2*coords_base.z)
                                     /(2*coords_step.z)));
    if(islicelow<0) {
      islicelow=islicehigh=0;
    } else if(islicelow>=maxslice) {
      islicelow=islicehigh=maxslice;
    } else {
      islicehigh=islicelow+1;
    }

    return;
  }


  if(coords_step.z<0) {
    islicelow =
      static_cast<OC_INDEX>(ceil((zhigh-coords_base.z)/coords_step.z));
    islicehigh =
      static_cast<OC_INDEX>(floor((zlow-coords_base.z)/coords_step.z))+1;
  } else {
    islicelow =
      static_cast<OC_INDEX>(ceil((zlow-coords_base.z)/coords_step.z));
    islicehigh =
      static_cast<OC_INDEX>(floor((zhigh-coords_base.z)/coords_step.z))+1;
  }

  if(islicelow<0) islicelow=0;
  if(islicehigh>maxslice)  islicehigh=maxslice;
}

template <typename T>
OC_INDEX Vf_GridVec<T>::GetDisplayList
(T &xstep_request,
 T &ystep_request,
 T &zstep_request,
 const Nb_BoundingBox<T> &dsprange,
 const char *colorquantity,
 OC_REAL8 coloroffset,
 OC_BOOL invert, OC_BOOL trimtiny,
 Nb_List<Vf_DisplayVector<T>> &display_list)
{ // Fills display_list with points from mesh inside "dsprange", with
  // step size close to ?step_request, which is reset to value actually
  // used.
  //   Use ?step_request=0 to remove constraint on that axis, e.g.,
  // if xstep_request=ystep_request=zstep_request=0, then this
  // routine places all points inside "dsprange" into display_list.
  //   NOTE: Non-integral values for step_request lead to unattractive
  // banding in the output display list, and so are currently
  // overridden.
  //
  // TODO: Multidimension replacement for Nb_LocatedVector?
#define MEMBERNAME "GetDisplayList"
  if(xstep_request<0 || ystep_request<0 || zstep_request<0)
    throw(Oc_Exception(-1,STDDOC,"%s: xstep=%f, ystep=%f, zstep=%f",
          ErrBadParam,xstep_request,ystep_request,zstep_request));

  typename Vf_ColorQuantity<T>::ColorQuantityAttributes cqattrib
    = Vf_ColorQuantity<T>::GetAttributes(colorquantity);

  enum Gv3Color { GV3_NONE, GV3_STD, GV3_ZSLICE, GV3_DIV,
                  GV3_CURLMAG, GV3_CURLX, GV3_CURLY, GV3_CURLZ};
  Gv3Color cq=GV3_NONE;

  // Note: The string comparisons in the if/else block below must exactly
  // the declarations in Vf_GridVec<T>::ColorQuantityTypes().

  if(cqattrib.fcn) {
    cq=GV3_STD;
  } else if(strcmp("slice",colorquantity)==0) {
    cq=GV3_ZSLICE;
  } else if(strcmp("div",colorquantity)==0) {
    cq=GV3_DIV;
  } else if(strcmp("|curl|",colorquantity)==0) {
    cq=GV3_CURLMAG;
  } else if(strcmp("curl_x",colorquantity)==0) {
    cq=GV3_CURLX;
  } else if(strcmp("curl_y",colorquantity)==0) {
    cq=GV3_CURLY;
  } else if(strcmp("curl_z",colorquantity)==0) {
    cq=GV3_CURLZ;
  }

  display_list.Clear();
  OC_INDEX isize,jsize,ksize;
  GetSpatialDimensions(isize,jsize,ksize);
  if(isize<1 || jsize<1 || ksize<1) {
    return display_list.GetSize(); // Empty grid
  }
  Nb_Vec3<T> srangemin,srangemax;
  Nb_Vec3<T> rangemin,rangemax;
  dsprange.GetExtremes(srangemin,srangemax);
  Convert(srangemin,rangemin);
  Convert(srangemax,rangemax);

  // Convert dsprange & step requests from problem coords to nodal coords
  rangemin=ProblemToNodalCoords(rangemin);
  rangemax=ProblemToNodalCoords(rangemax);
  if(coords_step.x<0) Nb_Swap(rangemin.x,rangemax.x); // Adjust for ordering
  if(coords_step.y<0) Nb_Swap(rangemin.y,rangemax.y); // across coord.
  if(coords_step.z<0) Nb_Swap(rangemin.z,rangemax.z); // transform.

  T nxstep=xstep_request/fabs(coords_step.x);
  T nystep=ystep_request/fabs(coords_step.y);
  T nzstep=zstep_request/fabs(coords_step.z);

  OC_INDEX ifirst,ilast,jfirst,jlast,kfirst,klast;
  ifirst=OC_INDEX(ceil(rangemin.x)); ilast=OC_INDEX(floor(rangemax.x))+1;
  jfirst=OC_INDEX(ceil(rangemin.y)); jlast=OC_INDEX(floor(rangemax.y))+1;
  kfirst=OC_INDEX(ceil(rangemin.z)); klast=OC_INDEX(floor(rangemax.z))+1;

  if(ifirst<0 || ilast>isize || jfirst<0 || jlast>jsize ||
     kfirst<0 || klast>ksize) {
#if DEBUGLVL > 99
    NonFatalError(STDDOC,"Range box out-of-bounds: "
        "(%" OC_INDEX_MOD "d,%" OC_INDEX_MOD "d,%" OC_INDEX_MOD "d) to "
        "(%" OC_INDEX_MOD "d,%" OC_INDEX_MOD "d,%" OC_INDEX_MOD "d), "
        "not in (0,0,0) to "
        "(%" OC_INDEX_MOD "d,%" OC_INDEX_MOD "d,%" OC_INDEX_MOD "d)",
                  ifirst,jfirst,kfirst,ilast,jlast,klast,
                  isize,jsize,ksize);
#endif
    if(ifirst<0) ifirst=0;
    if(ilast>isize) ilast=isize;
    if(jfirst<0) jfirst=0;
    if(jlast>jsize) jlast=jsize;
    if(kfirst<0) kfirst=0;
    if(klast>ksize) klast=ksize;
  }

  // Calculate step sizes
  // Note: Non-integer step size produce ugly banding in output sampling
  nxstep=OC_ROUND(nxstep);
  nystep=OC_ROUND(nystep);
  nzstep=OC_ROUND(nzstep);

  T max_step=T(OC_MAX(OC_MAX(isize,jsize),ksize));
  if(nxstep>max_step) nxstep=max_step;
  if(nystep>max_step) nystep=max_step;
  if(nzstep>max_step) nzstep=max_step;

  OC_INDEX istep=OC_INDEX(nxstep);
  OC_INDEX jstep=OC_INDEX(nystep);
  OC_INDEX kstep=OC_INDEX(nzstep);

  if(istep<1) istep=1;
  if(jstep<1) jstep=1;
  if(kstep<1) kstep=1;

  // Determine offsets
  OC_INDEX ioff=((ilast-ifirst-1)%istep)/2;
  OC_INDEX joff=((jlast-jfirst-1)%jstep)/2;
  OC_INDEX koff=((klast-kfirst-1)%kstep)/2;

  OC_INDEX i,j,k;
  OC_INDEX istart,jstart,kstart;
  Nb_Vec3<T> position;  // Position, in "Problem" coords
  T xstart,ystart,zstart,xstep,ystep,zstep;

  istart=ifirst+ioff;
  xstart=coords_base.x+coords_step.x*T(istart);
  xstep=coords_step.x*T(istep);

  jstart=jfirst+joff;
  ystart=coords_base.y+coords_step.y*T(jstart);
  ystep=coords_step.y*T(jstep);

  kstart=kfirst+koff;
  zstart=coords_base.z+coords_step.z*T(kstart);
  zstep=coords_step.z*T(kstep);


  T magsq,minmagsq; // NOTE: Properties are scaled so
  // that effective "maxmagsq" is 1.0.
  //
  if(MinMagHint > MaxMagHint) {
    NonFatalError(STDDOC,"MinMagHint (%g) > MaxMagHintValue (%g)",
                  static_cast<double>(MinMagHint),
                  static_cast<double>(MaxMagHint));
    return display_list.GetSize(); // Empty grid
  }
  if(!trimtiny) {
    minmagsq = 0.0;
  } else if(MaxMagHint>0.0) {
    // minmagsq is intended for display optimization, not display
    // selection.  Guarantee here some more-or-less arbitrary minimum
    // range between minmag cutoff and MaxMagHint.
    if(MinMagHint<MaxMagHint/1024.) {
      minmagsq=MinMagHint/MaxMagHint;
      minmagsq*=minmagsq;
      minmagsq*=0.999; // Round down 0.1% to protect against round-off
    } else {
      minmagsq = 1.0/(1024.*1024.);
    }
  } else {
    minmagsq=1e-16;  // Pretend MaxMagHint=1.0, and MinMagHint=1e-8
  }

  Nb_Vec3<T> wv;

  const T datascale = GetDisplayValueScale();
  T wvscale=MaxMagHint;

  if(fabs(ValueMultiplier)<1.0 && wvscale>FLT_MAX*ValueMultiplier) {
    NonFatalError(STDDOC,"Value scale range error (too big): %g",
                  static_cast<double>(datascale));
    return display_list.GetSize(); // Empty grid
  }
  wvscale/=ValueMultiplier;

  // minmagsq is used for excluding small vectors.  Transform
  // this to raw data scale, so we can do this check before
  // scaling the data vectors.  NOTE: minmagsq scaling should
  // be unaffected by datascale.
  minmagsq *= wvscale; // NB: (wvscale*wvscale) might overflow,
  minmagsq *= wvscale; //  but (magsq*wvscale)*wvscale shouldn't.

  if(datascale>1.0 && wvscale>FLT_MAX/datascale) {
    NonFatalError(STDDOC,"Value scale range error (too big): %g",
                  static_cast<double>(datascale));
    return display_list.GetSize(); // Empty grid
  }
  wvscale*=datascale;

  if(wvscale==0.0) wvscale=1.0; // Safety
  T wvmult=1.0/wvscale;

  // Determine scaling for discrete derivatives. This is used in the
  // divergence and curl calculations.
  T xddscale=0., yddscale=0.,  zddscale=0.;
  if(cq==GV3_DIV || cq==GV3_CURLMAG
     || cq==GV3_CURLX || cq==GV3_CURLY || cq==GV3_CURLZ) {
    if(isize>1 && xstep!=0.) { xddscale=1.0/xstep; }
    if(jsize>1 && ystep!=0.) { yddscale=1.0/ystep; }
    if(ksize>1 && zstep!=0.) { zddscale=1.0/zstep; }
    T maxdd=fabs(xddscale)+fabs(yddscale)+fabs(zddscale);
    // We don't include in the scaling any dimension with only 1 cell,
    // because that dimension cannot contribute to any discrete
    // derivative.  One could argue that if ?size is only 2, then the
    // max scaling factor should be divided by 2, but in some sense
    // such a change just highlights the inadequacies of the discrete
    // divergence.  So we leave it out for now.
    if(maxdd>0.0) {
      T wvtest= ( fabs(wvscale)<1.0 ? 1.0 : wvscale );
      wvtest=1.0/wvtest;
      if(maxdd>(FLT_MAX*wvtest/2.0)) {
        NonFatalError(STDDOC,
                      "Derivative scaling range error (too big): %g",
                      static_cast<double>(maxdd));
        return display_list.GetSize(); // Empty grid
      } else {
        maxdd*=wvscale; // Nominal max divergence
        T temp=0.5/maxdd; // Derivatives taken across two steps.
        xddscale*=temp;
        yddscale*=temp;
        zddscale*=temp;
      }
    }
  }

  Vf::ShadeVec shade;
  /// ShadeVec initializes to {0.5,0.5}. We only need to fully
  /// initialize shade once, provided the colorquantity is fixed
  /// throughout the mesh iteration and it fills all the relevant bits
  /// of shade.

  // Extract z-range for use by zslice coloring
  T zrangemid=0.,zrangemult=1.0;
  if(cq==GV3_ZSLICE) {
    Nb_Vec3<T> tempmin,tempmax;
    data_range.GetExtremes(tempmin,tempmax);
    zrangemid = (tempmin.z + tempmax.z)/2.0;
    T zrangespan = tempmax.z-tempmin.z;
    if(zrangespan==0.0) zrangemult=1.0;
    else                zrangemult=1.0/zrangespan;
    T tempgrvs= GetDisplayValueScale();
    if(tempgrvs>1.0 && zrangemult > FLT_MAX / tempgrvs) {
      NonFatalError(STDDOC,"Value scale range error (too big): %g",
                    static_cast<double>(tempgrvs));
      return display_list.GetSize(); // Empty grid
    } else {
      zrangemult *= tempgrvs;
    }
    if(zrangemult==0.0) zrangemult=1.0; // Safety
  }

  for(k=kstart,position.z=zstart;k<klast;k+=kstep,position.z+=zstep) {
    for(j=jstart,position.y=ystart;j<jlast;j+=jstep,position.y+=ystep) {
      for(i=istart,position.x=xstart;i<ilast;i+=istep,position.x+=xstep) {
        wv = FetchThree(i,j,k);
        magsq=wv.MagSq();
        if(magsq<=minmagsq) continue; // Skip tiny vectors
        /// Note that minmagsq is at raw data scale, unless trimtiny is
        /// false, in which case minmagsq=0.0. Note: There are cases,
        /// particularly for scalar fields, where one would like
        /// magsq==0 pixels displayed. But it is not obvious how to
        /// discriminate between those situations and the far more
        /// common case where magsq==0 indicates an Ms==0 empty space
        /// that is more usefully left unpainted.

        if(fabs(wvscale)<1.0 && magsq>(FLT_MAX*wvscale)*wvscale) {
          // Vector will overflow floating point range; resize
          wv*=sqrt(FLT_MAX/magsq);
          magsq=FLT_MAX;
        } else {
          magsq*=wvmult; // NB: (wvmult*wvmult) might overflow,
          magsq*=wvmult; //  but (magsq*wvmult)*wvmult shouldn't.
          wv*=wvmult; // User specified data value scaling
        }
        switch(cq) {
        case GV3_STD:
          (*(cqattrib.fcn))(wv,shade);
          break;
        case GV3_ZSLICE:
          shade[0] = (position.z-zrangemid)*zrangemult + 0.5;
          break;
        case GV3_DIV:
          { // The following code assumes non-periodic boundaries
            // with v==0 outside the simulation box.
            T xtempshade=0, ytempshade=0, ztempshade=0.0;
            if(ValDim>0) {
              if(i+istep<isize) xtempshade += ((*this)(i+istep,j,k))[0];
              if(i-istep>=0)    xtempshade -= ((*this)(i-istep,j,k))[0];
            }
            if(ValDim>1) {
              if(j+jstep<jsize) ytempshade += ((*this)(i,j+jstep,k))[1];
              if(j-jstep>=0)    ytempshade -= ((*this)(i,j-jstep,k))[1];
            }
            if(ValDim>2) {
              if(k+kstep<ksize) ztempshade += ((*this)(i,j,k+kstep))[2];
              if(k-kstep>=0)    ztempshade -= ((*this)(i,j,k-kstep))[2];
            }
            T tempshade = xddscale*xtempshade
              + yddscale*ytempshade
              + zddscale*ztempshade;
            shade[0]= (1.+tempshade)/2.;
          }
          break;
        case GV3_CURLMAG:
          { // The following code assumes non-periodic boundaries
            // with v==0 outside the simulation box.
            OC_REAL8 xtempshade=0, ytempshade=0, ztempshade=0.0;
            OC_REAL8 xwrkshade, ywrkshade, zwrkshade;
            ywrkshade = zwrkshade = 0.0;
            if(i+istep<isize) {
              Nb_Vec3<T> val = FetchThree(i+istep,j,k);
              ywrkshade-=val.z;  zwrkshade+=val.y;
            }
            if(i-istep>=0) {
              Nb_Vec3<T> val = FetchThree(i-istep,j,k);
              ywrkshade+=val.z;  zwrkshade-=val.y;
            }
            ytempshade += ywrkshade*xddscale;
            ztempshade += zwrkshade*xddscale;

            xwrkshade = zwrkshade = 0.0;
            if(j+jstep<jsize) {
              Nb_Vec3<T> val = FetchThree(i,j+jstep,k);
              xwrkshade+=val.z;  zwrkshade-=val.x;
            }
            if(j-jstep>=0) {
              Nb_Vec3<T> val = FetchThree(i,j-jstep,k);
              xwrkshade-=val.z;  zwrkshade+=val.x;
            }
            xtempshade += xwrkshade*yddscale;
            ztempshade += zwrkshade*yddscale;

            xwrkshade = ywrkshade = 0.0;
            if(k+kstep<ksize) {
              Nb_Vec3<T> val = FetchThree(i,j,k+kstep);
              xwrkshade-=val.y;  ywrkshade+=val.x;
            }
            if(k-kstep>=0) {
              Nb_Vec3<T> val = FetchThree(i,j,k-kstep);
              xwrkshade+=val.y;  ywrkshade-=val.x;
            }
            xtempshade += xwrkshade*zddscale;
            ytempshade += ywrkshade*zddscale;

            OC_REAL8 tempshade
              = sqrt(xtempshade*xtempshade
                     +ytempshade*ytempshade
                     +ztempshade*ztempshade);
            shade[0] = tempshade;
            /// NB: 0 maps to leftmost edge of colormap (|curl|>=0;
            /// compare to |v|="mag");
          }
          break;
        case GV3_CURLX:
          { // The following code assumes non-periodic boundaries
            // with v==0 outside the simulation box.
            OC_REAL8 xtempshade=0.0;
            if(ValDim>2) {
              OC_REAL8 xwrkshade=0.0;
              if(j+jstep<jsize) {
                xwrkshade += ((*this)(i,j+jstep,k))[2];
              }
              if(j-jstep>=0) {
                xwrkshade -= ((*this)(i,j-jstep,k))[2];
              }
              xtempshade += xwrkshade*yddscale;
            }
            if(ValDim>1) {
              OC_REAL8 xwrkshade=0.0;
              if(k+kstep<ksize) {
                xwrkshade -= ((*this)(i,j,k+kstep))[1];
              }
              if(k-kstep>=0) {
                xwrkshade += ((*this)(i,j,k-kstep))[1];
              }
              xtempshade += xwrkshade*zddscale;
            }
            shade[0] = (1.+xtempshade)/2;
          }
          break;
        case GV3_CURLY:
          { // The following code assumes non-periodic boundaries
            // with v==0 outside the simulation box.
            OC_REAL8 ytempshade=0.0;
            if(ValDim>0) {
              OC_REAL8 ywrkshade=0.0;
              if(k+kstep<ksize) {
                ywrkshade += ((*this)(i,j,k+kstep))[0];
              }
              if(k-kstep>=0) {
                ywrkshade -= ((*this)(i,j,k-kstep))[0];
              }
              ytempshade += ywrkshade*zddscale;
            }
            if(ValDim>2) {
              OC_REAL8 ywrkshade=0.0;
              if(i+istep<isize) {
                ywrkshade -= ((*this)(i+istep,j,k))[2];
              }
              if(i-istep>=0) {
                ywrkshade += ((*this)(i-istep,j,k))[2];
              }
              ytempshade += ywrkshade*xddscale;
            }
            shade[0] = (1.+ytempshade)/2;
          }
          break;
        case GV3_CURLZ:
          { // The following code assumes non-periodic boundaries
            // with v==0 outside the simulation box.
            OC_REAL8 ztempshade=0.0;
            if(ValDim>1) {
              OC_REAL8 zwrkshade=0.0;
              if(i+istep<isize) {
                zwrkshade += ((*this)(i+istep,j,k))[1];
              }
              if(i-istep>=0) {
                zwrkshade -= ((*this)(i-istep,j,k))[1];
              }
              ztempshade += zwrkshade*xddscale;
            }
            if(ValDim>0) {
              OC_REAL8 zwrkshade=0.0;
              if(j+jstep<jsize) {
                zwrkshade -= ((*this)(i,j+jstep,k))[0];
              }
              if(j-jstep>=0) {
                zwrkshade += ((*this)(i,j-jstep,k))[0];
              }
              ztempshade += zwrkshade*yddscale;
            }
            shade[0] = (1.+ztempshade)/2;
          }
          break;
        default:
          break;
        }

        // Make coloroffset and invert adjustments.
        if(cqattrib.edge == Vf_ColorQuantity<T>::EdgeType::Periodic) {
          // Assume at this point that 0.0 <= shade[0] <= 1.0.
          if(coloroffset != 0.0) {
            // NB: If no coloroffset shift is requested, then don't change
            // shade[0] == 1.0 to 0.0.
            shade[0] += coloroffset;
            shade[0] -= floor(shade[0]);
          }
        } else { // Hard limit
          shade[0] += coloroffset;
          if(shade[0] > 1.0)      shade[0] = 1.0;
          else if(shade[0] < 0.0) shade[0] = 0.0;
        }
        if(invert) {
          shade[0] = 1.0f - shade[0];
          shade[1] = 1.0f - shade[1];
        }

        if(magsq>1.0) {
          // Cut back (trim) overly large vectors
          wv*=1.0/sqrt(magsq);
          magsq=1.0;  // Safety
        }
        display_list.Append(Vf_DisplayVector<T>(position,wv,shade,k));
        /// Note: Nominal "full length" value vectors v should
        ///       have magnitude 1.
      }
    }
  }

  // Export actual step sizes, in problem units
  xstep_request = nxstep*fabs(coords_step.x);
  ystep_request = nystep*fabs(coords_step.y);
  zstep_request = nzstep*fabs(coords_step.z);

  return display_list.GetSize();
#undef MEMBERNAME
}


template <typename T>
bool Vf_GridVec<T>::GetFirstPt
(std::unique_ptr<Vf_Mesh_Index>& key_export,
 Nb_LocatedVector<T> &lv) const
{
  key_export = std::make_unique<Vf_GridVec_Index>();
  if(GetSize()<=0) return false;
  lv.location=GetBasePoint();
  lv.value=FetchThree(0,0,0);
  return true;
}

template <typename T>
bool Vf_GridVec<T>::GetNextPt
(std::unique_ptr<Vf_Mesh_Index>& key_import,
 Nb_LocatedVector<T> &lv) const
{
  Vf_GridVec_Index* key = dynamic_cast<Vf_GridVec_Index *>(key_import.get());
  OC_INDEX isize,jsize,ksize;
  GetSpatialDimensions(isize,jsize,ksize);
  OC_INDEX i=key->i,j=key->j,k=key->k;
  ++i;
  if(i>=isize) { i=0; ++j; }
  if(j>=jsize) { j=0; ++k; }
  if(k>=ksize) return false;
  lv.location=GetBasePoint();
  Nb_Vec3<T> step=GetGridStep();
  step.x*=i;
  step.y*=j;
  step.z*=k;
  lv.location+=step;
  lv.value=FetchThree(i,j,k);
  key->i=i; key->j=j; key->k=k;
  return true;
}

template <typename T>
bool Vf_GridVec<T>::GetFirstPt
(std::unique_ptr<Vf_Mesh_Index>& key_export,
 Nb_Vec3<T> &location,
 std::vector<T> &value) const
{
  key_export = std::make_unique<Vf_GridVec_Index>();
  if(GetSize()<=0) return false;

  location = GetBasePoint();
  value = std::vector<T>(grid.begin(),grid.begin()+ValDim);
  return true;
}

template <typename T>
bool Vf_GridVec<T>::GetNextPt
(std::unique_ptr<Vf_Mesh_Index>& key_import,
 Nb_Vec3<T> &location,
 std::vector<T> &value) const
{
  Vf_GridVec_Index* key = dynamic_cast<Vf_GridVec_Index *>(key_import.get());
  OC_INDEX isize,jsize,ksize;
  GetSpatialDimensions(isize,jsize,ksize);
  OC_INDEX i=key->i,j=key->j,k=key->k;
  ++i;
  if(i>=isize) { i=0; ++j; }
  if(j>=jsize) { j=0; ++k; }
  if(k>=ksize) return false;

  location=GetBasePoint();
  Nb_Vec3<T> step=GetGridStep();
  step.x*=i;
  step.y*=j;
  step.z*=k;
  location+=step;

  OC_INDEX offset = Offset(i,j,k);
  value=std::vector<T>(grid.begin()+offset,grid.begin()+offset+ValDim);

  key->i=i; key->j=j; key->k=k;
  return true;
}

template <typename T>
void Vf_GridVec<T>::SetNodeValue
(OC_INDEX i,OC_INDEX j,OC_INDEX k,
 const Nb_Vec3<T>& value)
{
  std::array<T,3> avals = value.CopyArray();
  T* bvals = &(grid[Offset(i,j,k)]);
  const size_t nlimit = (3<ValDim ? 3 : ValDim);
  size_t n = 0;
  while(n<nlimit) {
    bvals[n] = avals[n];
    ++n;
  }
  while(n<ValDim) {
    bvals[n++] = 0.0;
  }
}

template <typename T>
OC_BOOL Vf_GridVec<T>::SetNodeValue(const Vf_Mesh_Index* key_import,
                                    const Nb_Vec3<T>& value)
{ // For use by generic Vf_Mesh code for manipulation of
  // mesh node values (as opposed to node locations).
  // Returns 0 on success, 1 if the index is invalid
  // or out-of-bounds.
  const Vf_GridVec_Index *key
    = dynamic_cast<const Vf_GridVec_Index *>(key_import);
  assert(key != nullptr);

  // Check key validity
  OC_INDEX isize,jsize,ksize;
  GetSpatialDimensions(isize,jsize,ksize);
  OC_INDEX i=key->i,j=key->j,k=key->k;
  if(i<0 || i>=isize || j<0 || j>=jsize || k<0 || k>=ksize)
    return 1; // Invalid or out-of-bounds key

  // Set value
  SetNodeValue(i,j,k,value);

  return 0;
}
template <typename T>
OC_BOOL Vf_GridVec<T>::SetNodeValue(const Vf_Mesh_Index* key_import,
                                    const std::vector<T>& value)
{ // For use by generic Vf_Mesh code for manipulation of
  // mesh node values (as opposed to node locations).
  // Returns 0 on success, 1 if the index is invalid
  // or out-of-bounds.
  const Vf_GridVec_Index *key
    = dynamic_cast<const Vf_GridVec_Index *>(key_import);
  assert(key != nullptr);

  // Check key validity
  OC_INDEX isize,jsize,ksize;
  GetSpatialDimensions(isize,jsize,ksize);
  OC_INDEX i=key->i,j=key->j,k=key->k;
  if(i<0 || i>=isize || j<0 || j>=jsize || k<0 || k>=ksize)
    return 1; // Invalid or out-of-bounds key

  // Set value
  SetNodeValue(i,j,k,value);

  return 0;
}


// ################ WIP : NB: GeneralMesh version of Copy constructor with transform is also WIP
template <typename T>
Vf_GridVec<T>::Vf_GridVec
(const Vf_GridVec<T>& import_mesh,
 T subsample,
 const char* flipstr,
 Nb_BoundingBox<T>& clipbox,
 OC_BOOL cliprange)
  : Vf_Mesh<T>(import_mesh)
{ // Copy constructor with transform
#define MEMBERNAME "Constructor_copy_with_transform"
  const char* parsestr=" \t\n:";
  Nb_Vec3<T> vtemp;
  int xsign=0,ysign=0,zsign=0;
  OC_INDEX new_xdim=-1,new_ydim=-1,new_zdim=-1;
  OC_INDEX xstep=0,ystep=0,zstep=0;
  OC_INDEX xindex=0,yindex=0,zindex=0;
  OC_INDEX *ix=NULL,*iy=NULL,*iz=NULL;
  OC_INDEX *ixstart=NULL,*iystart=NULL,*izstart=NULL;
  T *vx=NULL,*vy=NULL,*vz=NULL;
  Nb_Vec3<T> minpt,maxpt;

  // Parameter value check
  if(subsample<0.0 || floor(subsample) != subsample) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_GridVec<T>",
                          "Vf_GridVec<T>",VF_MESH_ERRBUFSIZE+200,
                          "Requested subsample value (%g) not supported; "
                          "subsample must be a positive integer.",
                          subsample));
  }
  OC_INDEX isubsample = static_cast<OC_INDEX>(subsample);
  if(isubsample == 0) isubsample = 1;  // 0 means 1

  // Determine new base point and dimensions, modified as necessary
  // by clipbox request.
  OC_INDEX import_xdim,import_ydim,import_zdim;
  import_mesh.GetSpatialDimensions(import_xdim,import_ydim,import_zdim);
  OC_INDEX clipped_import_xdim=import_xdim;
  OC_INDEX clipped_import_ydim=import_ydim;
  OC_INDEX clipped_import_zdim=import_zdim;
  OC_INDEX clipped_import_xstart=0;
  OC_INDEX clipped_import_ystart=0;
  OC_INDEX clipped_import_zstart=0;
  Nb_Vec3<T> clipped_import_base = import_mesh.coords_base;

  clipbox.GetExtremes(minpt,maxpt);
  T stepx = import_mesh.coords_step.x;
  if(stepx>0.) { // Safety
    T xmin = import_mesh.coords_base.x;
    // Determine start offset
    if(minpt.x>xmin) {
      clipped_import_xstart = OC_INDEX(ceil((minpt.x - xmin)/stepx));
    }
    // Determine dim
    clipped_import_xdim =
      OC_MIN(OC_INDEX(floor((maxpt.x - xmin)/stepx))+1,import_xdim)
      - clipped_import_xstart;
    if(clipped_import_xdim % isubsample == 0) {
      // A whole number of subsample groups fit into clipped region;
      // shift start point to center samples inside clipped region
      clipped_import_xstart += (isubsample-1)/2;
    }
    clipped_import_xdim = (clipped_import_xdim+isubsample-1)/isubsample;
    if(clipped_import_xdim<0) clipped_import_xdim=0;
  }
  T stepy = import_mesh.coords_step.y;
  if(stepy>0.) { // Safety
    T ymin = import_mesh.coords_base.y;
    // Determine start offset
    if(minpt.y>ymin) {
      clipped_import_ystart = OC_INDEX(ceil((minpt.y - ymin)/stepy));
    }
    // Determine dim
    clipped_import_ydim =
      OC_MIN(OC_INDEX(floor((maxpt.y - ymin)/stepy))+1,import_ydim)
      - clipped_import_ystart;
    if(clipped_import_ydim % isubsample == 0) {
      // A whole number of subsample groups fit into clipped region;
      // shift start point to center samples inside clipped region
      clipped_import_ystart += (isubsample-1)/2;
    }
    clipped_import_ydim = (clipped_import_ydim+isubsample-1)/isubsample;
    if(clipped_import_ydim<0) clipped_import_ydim=0;
  }
  T stepz = import_mesh.coords_step.z;
  if(stepz>0.) { // Safety
    T zmin = import_mesh.coords_base.z;
    // Determine start offset
    if(minpt.z>zmin) {
      clipped_import_zstart = OC_INDEX(ceil((minpt.z - zmin)/stepz));
    }
    // Determine dim
    clipped_import_zdim =
      OC_MIN(OC_INDEX(floor((maxpt.z - zmin)/stepz))+1,import_zdim)
      - clipped_import_zstart;
    if(clipped_import_zdim % isubsample == 0) {
      // A whole number of subsample groups fit into clipped region;
      // shift start point to center samples inside clipped region
      clipped_import_zstart += (isubsample-1)/2;
    }
    clipped_import_zdim = (clipped_import_zdim+isubsample-1)/isubsample;
    if(clipped_import_zdim<0) clipped_import_zdim=0;
  }
  clipped_import_base.Set(import_mesh.coords_base.x
                          + clipped_import_xstart*stepx,
                          import_mesh.coords_base.y
                          + clipped_import_ystart*stepy,
                          import_mesh.coords_base.z
                          + clipped_import_zstart*stepz);
  // Note: If any of the clipped_import_?dim are <1,
  // then the resulting mesh is empty.


  // Interpret flipstr.  The transform procedure is to read data one
  // point at a time from import_mesh, copy it into vtemp
  // through pointers vx, vy, vz with sign multipliers xsign, ysign,
  // zsign on the first, second and third components from the source
  // point, respectively.  For example, if the flipstr is -z:y:x, then
  // vx will point to vtemp.z and xsign will be -1, so
  // *vx = xsign*source.x is actually vtemp.z = -1 * source.x,
  // as desired.
  //  The grid index variables ([xyz]index, *i[xyz]) are used to
  // index back into import_mesh, and so work off the inverse of the
  // flip transform.  This way we access the new grid in the natural
  // order, and hop through the import grid with probably bad strides.
  // But we get bad strides on import_mesh if subsampling is enabled,
  // so this is apparently the preferred order.

  std::vector<char> flipbuf(flipstr,flipstr + strlen(flipstr) + 1);
  char* nexttoken=flipbuf.data();
  // Component 1
  char *token = Nb_StrSep(&nexttoken,parsestr);
  OC_INDEX len=0;
  if(token==NULL || (len=static_cast<OC_INDEX>(strlen(token)))<1 || len>2
     || (token[len-1]!='x' && token[len-1]!='y' && token[len-1]!='z')
     || (len==2 && token[0]!='-' && token[0]!='+')) {
    NonFatalError(STDDOC,"Invalid transform flip string: %.200s",flipstr);
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_GridVec<T>",
                          "Vf_GridVec<T>",VF_MESH_ERRBUFSIZE+200,
                          "Invalid transform flip string: %.200s",flipstr));
  }
  xsign=1; if(len==2 && token[0]=='-') xsign=-1;
  if(token[len-1]=='x') {
    new_xdim = clipped_import_xdim;
    ix = &xindex;
    ixstart = &clipped_import_xstart;
    xstep = xsign;
    vx = &vtemp.x;
  } else if(token[len-1]=='y') {
    new_ydim = clipped_import_xdim;
    iy = &xindex;
    iystart = &clipped_import_xstart;
    ystep = xsign;
    vx = &vtemp.y;
  } else if(token[len-1]=='z') {
    new_zdim = clipped_import_xdim;
    iz = &xindex;
    izstart = &clipped_import_xstart;
    zstep = xsign;
    vx = &vtemp.z;
  }
  // Component 2
  token = Nb_StrSep(&nexttoken,parsestr);
  if(token==NULL || (len=static_cast<OC_INDEX>(strlen(token)))<1 || len>2
     || (token[len-1]!='x' && token[len-1]!='y' && token[len-1]!='z')
     || (len==2 && token[0]!='-' && token[0]!='+')) {
    NonFatalError(STDDOC,"Invalid transform flip string: %.200s",flipstr);
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_GridVec<T>",
                          "Vf_GridVec<T>",VF_MESH_ERRBUFSIZE+200,
                          "Invalid transform flip string: %.200s",flipstr));
  }
  ysign=1; if(len==2 && token[0]=='-') ysign=-1;
  if(token[len-1]=='x') {
    new_xdim = clipped_import_ydim;
    ix = &yindex;
    ixstart = &clipped_import_ystart;
    xstep = ysign;
    vy = &vtemp.x;
  } else if(token[len-1]=='y') {
    new_ydim = clipped_import_ydim;
    iy = &yindex;
    iystart = &clipped_import_ystart;
    ystep = ysign;
    vy = &vtemp.y;
  } else if(token[len-1]=='z') {
    new_zdim = clipped_import_ydim;
    iz = &yindex;
    izstart = &clipped_import_ystart;
    zstep = ysign;
    vy = &vtemp.z;
  }
  // Component 3
  token = Nb_StrSep(&nexttoken,parsestr);
  if(token==NULL || (len=static_cast<OC_INDEX>(strlen(token)))<1 || len>2
     || (token[len-1]!='x' && token[len-1]!='y' && token[len-1]!='z')
     || (len==2 && token[0]!='-' && token[0]!='+')) {
    NonFatalError(STDDOC,"Invalid transform flip string: %.200s",flipstr);
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_GridVec<T>",
                          "Vf_GridVec<T>",VF_MESH_ERRBUFSIZE+200,
                          "Invalid transform flip string: %.200s",flipstr));
  }
  zsign=1; if(len==2 && token[0]=='-') zsign=-1;
  if(token[len-1]=='x') {
    new_xdim = clipped_import_zdim;
    ix = &zindex;
    ixstart = &clipped_import_zstart;
    xstep = zsign;
    vz = &vtemp.x;
  } else if(token[len-1]=='y') {
    new_ydim = clipped_import_zdim;
    iy = &zindex;
    iystart = &clipped_import_zstart;
    ystep = zsign;
    vz = &vtemp.y;
  } else if(token[len-1]=='z') {
    new_zdim = clipped_import_zdim;
    iz = &zindex;
    izstart = &clipped_import_zstart;
    zstep = zsign;
    vz = &vtemp.z;
  }
  if(Nb_StrSep(&nexttoken,parsestr)!=NULL ||
     vx==vy || vx==vz || vy==vz ||
     new_xdim<0 || new_ydim<0 || new_zdim<0) {
    NonFatalError(STDDOC,"Invalid transform flip string: %.200s",flipstr);
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_GridVec<T>",
                          "Vf_GridVec<T>",VF_MESH_ERRBUFSIZE+200,
                          "Invalid transform flip string: %.200s",flipstr));
  }

  // Copy/setup supplementary data members
  data_range = import_mesh.data_range;
  data_range.IntersectWith(clipbox);
  if(!data_range.IsEmpty()) {
    // NB: A box is empty iff bbmax is strictly smaller than bbmin for
    // at least one component. In particular, a box can have zero volume
    // (bbmin.x == bbmin.x, for example) and is nonetheless not empty.
    data_range.GetExtremes(minpt,maxpt);
    *vx = xsign*minpt.x; *vy = ysign*minpt.y; *vz = zsign*minpt.z;
    minpt = vtemp;
    *vx = xsign*maxpt.x; *vy = ysign*maxpt.y; *vz = zsign*maxpt.z;
    maxpt = vtemp;
    data_range.SortAndSet(minpt,maxpt);
  }


  range.Set(import_mesh.range);
  if(cliprange) range.IntersectWith(clipbox);
  Nb_NOP(&range);  // There is a bug in the Intel C++ optimizer
  /// (icpc (ICC) 10.0 20070809) that results in range (and/or the
  /// minpt, maxpt in the next line) not being updated with the
  /// clipbox intersection results.  The call to Nb_NOP is a
  /// workaround.
  range.GetExtremes(minpt,maxpt);

  *vx = xsign*minpt.x; *vy = ysign*minpt.y; *vz = zsign*minpt.z;
  minpt = vtemp;
  *vx = xsign*maxpt.x; *vy = ysign*maxpt.y; *vz = zsign*maxpt.z;
  maxpt = vtemp;
  range.SortAndSet(minpt,maxpt);
  range.ExpandWith(data_range);

  *vx = xsign * clipped_import_base.x;
  *vy = ysign * clipped_import_base.y;
  *vz = zsign * clipped_import_base.z;
  coords_base = vtemp;

  *vx = xsign * isubsample * import_mesh.coords_step.x;
  *vy = ysign * isubsample * import_mesh.coords_step.y;
  *vz = zsign * isubsample * import_mesh.coords_step.z;
  coords_step = vtemp;

  boundary_from_data = import_mesh.boundary_from_data;

  boundary.Clear(); // Safety
  if(!boundary_from_data) {
    // Copy and transform boundary from import_mesh
    const Nb_Vec3<T> *vptr;
    Nb_List_Index< Nb_Vec3<T> > key;
    for(vptr=import_mesh.boundary.GetFirst(key);
        vptr!=NULL;
        vptr=import_mesh.boundary.GetNext(key)) {
      Nb_Vec3<T> tmpvec = *vptr;
      if(cliprange) clipbox.MoveInto(tmpvec);
      *vx = xsign * tmpvec.x;
      *vy = ysign * tmpvec.y;
      *vz = zsign * tmpvec.z;
      boundary.Append(vtemp);
    }
  } else {
    // This is the more usual case.  Construct the boundary
    // from the data.
    FillDataBoundaryList(boundary); // NB: This routine requires
    /// initialization complete enough so that GetRange
    /// returns the correct values.
  }

  // Allocate new grid.  Note that Vf_GridVec<T> stores
  // data in grid with zdim as first (slowest) index,
  // xdim as last (fastest) index.
  if(new_xdim>0 && new_ydim>0 && new_zdim>0) {
    SetDimens(new_xdim,new_ydim,new_zdim);
    // Fill new grid from import_mesh, stepping in the natural order
    // through the new grid, flipped order through import_mesh
    OC_INDEX i,j,k;
    OC_INDEX abs_xstep = isubsample*(xstep<0 ? -1*xstep : xstep);
    OC_INDEX abs_ystep = isubsample*(ystep<0 ? -1*ystep : ystep);
    OC_INDEX abs_zstep = isubsample*(zstep<0 ? -1*zstep : zstep);
    for(k=0,*iz=*izstart;k<new_zdim;k++,*iz+=abs_zstep) {
      for(j=0,*iy=*iystart;j<new_ydim;j++,*iy+=abs_ystep) {
        for(i=0,*ix=*ixstart;i<new_xdim;i++,*ix+=abs_xstep) {
          Nb_Vec3<T> pt      // TODO: Generalize to arbitrary dimension
            = import_mesh.FetchThree(xindex,yindex,zindex);
          *vx = xsign*pt.x;
          *vy = ysign*pt.y;
          *vz = zsign*pt.z;
          SetNodeValue(i,j,k,vtemp);
        }
      }
    }
  }
#undef MEMBERNAME
}


// Copy constructor with periodic translation.
template <typename T>
Vf_GridVec<T>::Vf_GridVec
(const Vf_GridVec<T>& import_mesh,
 OC_INDEX ioff,OC_INDEX joff,OC_INDEX koff)
  : Vf_Mesh<T>(import_mesh)
{
#define MEMBERNAME "Constructor_copy_with_periodic_translation"
  data_range=import_mesh.data_range;
  range=import_mesh.range;
  boundary=import_mesh.boundary;
  coords_base=import_mesh.coords_base;
  coords_step=import_mesh.coords_step;

  // Make translated copy of import_mesh
  // NOTE: Both objects have same ValDim
  OC_INDEX idim,jdim,kdim;
  import_mesh.GetSpatialDimensions(idim,jdim,kdim);
  SetDimens(idim,jdim,kdim);
  ioff %= idim; if(ioff<0) ioff += idim;
  joff %= jdim; if(joff<0) joff += jdim;
  koff %= kdim; if(koff<0) koff += kdim;

  OC_INDEX imid = idim-ioff;
  for(OC_INDEX k=0;k<kdim;++k) {
    OC_INDEX k2 = k + koff; if(k2>=kdim) k2 -= kdim;
    for(OC_INDEX j=0;j<jdim;++j) {
      OC_INDEX j2 = j + joff; if(j2>=jdim) j2 -= jdim;
      OC_INDEX i;
      for(i=0;i<imid;++i) {
        Set(i+ioff,j2,k2,import_mesh(i,j,k));
      }
      for(i=imid;i<idim;++i) {
        Set(i-imid,j2,k2,import_mesh(i,j,k));
      }
    }
  }
#undef MEMBERNAME
}

// Copy-ish constructor with column selection/reorder.
template <typename T>
Vf_GridVec<T>::Vf_GridVec
(const std::vector<int>& pick_columns,
 const Vf_GridVec<T>& import_mesh)
  : Vf_Mesh<T>(pick_columns, // Sets ValDim, labels, and units
               import_mesh)
{
#define MEMBERNAME "Constructor_copy_with_column_selection"
  // Note: The parent constructor checks the validity of pick_columns
  //       and sets up ValueLabels and ValueUnits.

  // Copy Vf_GridVec specific structural data
  OC_INDEX idim,jdim,kdim;
  import_mesh.GetSpatialDimensions(idim,jdim,kdim);
  SetDimens(idim,jdim,kdim);
  data_range = import_mesh.data_range;
  range = import_mesh.range;
  boundary = import_mesh.boundary;
  coords_base = import_mesh.coords_base;
  coords_step = import_mesh.coords_step;

  // Copy selected data
  grid.clear();
  const size_t ptcount = import_mesh.grid.size()/import_mesh.ValDim;
  grid.reserve(ptcount*ValDim);
  for(auto import_it = import_mesh.grid.begin();
      import_it != import_mesh.grid.end();
      import_it += import_mesh.ValDim) {
    for(auto col : pick_columns) {
      grid.push_back(*(import_it + col));
    }
  }
#undef MEMBERNAME
}

// Copy with resampling from another mesh.  The new mesh has extent
// described by import newrange.  The number of cells along the x, y,
// and z axes are icount, jcount, and kcount, respectively.
template <typename T>
void Vf_GridVec<T>::ResampleCopy
(const Vf_GridVec<T>& import_mesh,
 const Nb_BoundingBox<T> &newrange,
 OC_INDEX icount,OC_INDEX jcount,OC_INDEX kcount,
 int method_order)
{ // Note: This routine supports import_mesh == *this
#define MEMBERNAME "ResampleCopy"
  if(icount<1 || jcount<1 || kcount<1) {
    throw(Oc_Exception(-1,STDDOC,"%s: icount=%ld, jcount=%ld, kcount=%ld",
                       ErrBadParam,long(icount),long(jcount),long(kcount)));
  }
  if(method_order != 0 && method_order != 1 && method_order != 3) {
    throw(Oc_Exception(-1,STDDOC,"%s: method_order=%d (should be 0, 1 or 3)",
                       ErrBadParam,method_order));
  }
  assert(ValDim == import_mesh.ValDim);
  assert(import_mesh.coords_step.x>0
         && import_mesh.coords_step.y>0
         && import_mesh.coords_step.z>0);

  // Collect grid data from import mesh.  This allows import_mesh
  // and *this to be the same mesh.
  OC_INDEX i2max,j2max,k2max;
  import_mesh.GetSpatialDimensions(i2max,j2max,k2max); --i2max; --j2max; --k2max;
  Nb_Vec3<T> import_coords_base = import_mesh.coords_base;
  Nb_Vec3<T> import_coords_step = import_mesh.coords_step;

  // Copy Vf_Mesh base from import_mesh
  if(this != &import_mesh) {
    SetFilename(import_mesh.GetName());
    SetTitle(import_mesh.GetTitle());
    SetDescription(import_mesh.GetDescription());
    SetValueUnits(import_mesh.GetValueUnits());
    SetValueLabels(import_mesh.GetValueLabels());
    SetDisplayValueScale(import_mesh.GetDisplayValueScale());
    ValueMultiplier = import_mesh.GetValueMultiplier();
    import_mesh.GetMagHints(MinMagHint,MaxMagHint);
  }

  // Initialize non-data portions of new grid
  range = newrange;
  coords_step.x = range.GetWidth()/icount;
  coords_step.y = range.GetHeight()/jcount;
  coords_step.z = range.GetDepth()/kcount;
  range.GetMinPt(coords_base);
  coords_base += 0.5*coords_step;

  Nb_Vec3<T> maxpt;
  range.GetMaxPt(maxpt);
  maxpt -= 0.5*coords_step;
  data_range.Set(coords_base,maxpt);

  boundary_from_data = 1;
  FillDataBoundaryList(boundary); // NB: This routine requires
  /// that range be already set so that GetRange returns the
  /// correct values.

  // Fill new grid by sampling other grid, using 0th-order (closest
  // point) fit.
  T offx
    = (coords_base.x-import_coords_base.x)/import_coords_step.x;
  T offy
    = (coords_base.y-import_coords_base.y)/import_coords_step.y;
  T offz
    = (coords_base.z-import_coords_base.z)/import_coords_step.z;
  T sx = coords_step.x/import_coords_step.x;
  T sy = coords_step.y/import_coords_step.y;
  T sz = coords_step.z/import_coords_step.z;

  // i<icount on the new mesh maps to a point x2(i) on the import mesh
  // such that 0 <= x2(i) <=i2max iff ilow <= i < ihigh; in other words,
  // i<ilow implies x2(i)<0 and i>=ihigh implies x2(i)>i2max.
  const OC_INDEX ilow  = OC_MIN(OC_INDEX(ceil((-offx)/sx)),icount);
  const OC_INDEX ihigh = OC_MIN(OC_INDEX(floor((i2max - offx)/sx))+1,icount);

  std::vector<T> dummy_grid;
  const GridSpatialDims import_dims = import_mesh.GetSpatialDimensions();
  const std::vector<T>* import_grid_ptr = &(import_mesh.grid);
  if(grid.data() == import_mesh.grid.data()) {
    // Resample request onto same grid. Swap the original grid with
    // dummy_grid, so dummy grid will now hold the original data, and
    // grid will be empty. The original data will then be deleted when
    // dummy_grid goes out of scope.
    //    Thus, in the usual case where *this and import_mesh are
    // different objects, import_grid references import_mesh.grid, grid
    // will be resized to the i/j/kcount, and dummy_grid remains empty.
    // but if *this and import_mesh are the same object, then
    // import_grid references dummy_grid which holds the import_mesh
    // grid data, and *this == import_grid is resized. Either way,
    // use import_dims to reference items in import_grid.
    grid.swap(dummy_grid);
    import_grid_ptr = &dummy_grid;
  }
  const std::vector<T>& import_grid = *import_grid_ptr;
  SetDimens(icount,jcount,kcount);

  if(method_order==0) {
    // Nearest neighbor "interpolation"
    for(OC_INDEX k=0;k<kcount;++k) {
      OC_INDEX k2 = OC_INDEX(OC_ROUND(offz + k*sz));
      k2 = (k2<0 ? 0 : (k2>k2max ? k2max : k2));
      for(OC_INDEX j=0;j<jcount;++j) {
        OC_INDEX j2 = OC_INDEX(OC_ROUND(offy + j*sy));
        j2 = (j2<0 ? 0 : (j2>j2max ? j2max : j2));
        OC_INDEX i = 0;
        for(;i<ilow;++i) {
          Set(i,j,k,GetVal(import_grid,import_dims,0,j2,k2));
        }
        for(;i<ihigh;++i) {
          Set(i,j,k,GetVal(import_grid,import_dims,
                           OC_INDEX(OC_ROUND(offx + i*sx)),j2,k2));
        }
        for(;i<icount;++i) {
          Set(i,j,k,GetVal(import_grid,import_dims,i2max,j2,k2));
        }
      }
    }
  } else if(method_order==1) {
    // Trilinear interpolation
    GridVal w000(ValDim), w100(ValDim), w001(ValDim),
            w101(ValDim), w010(ValDim), w110(ValDim),
            w011(ValDim), w111(ValDim);
    GridVal v00(ValDim),  v01(ValDim),  v10(ValDim),
            v11(ValDim);
    GridVal u0(ValDim),u1(ValDim);

    for(OC_INDEX k=0;k<kcount;++k) {
      T z = offz + k*sz;
      OC_INDEX k2a = OC_INDEX(floor(z));
      OC_INDEX k2b = k2a + 1;
      if(k2a<0)          { k2a = 0;     k2b = OC_MIN(1,k2max); }
      else if(k2b>k2max) { k2b = k2max; k2a = OC_MAX(0,k2max-1); }
      T tz = z - k2a;
      tz = (tz<-0.5 ? -0.5 : (tz>1.5 ? 1.5 : tz)); // Limit extrapolation

      for(OC_INDEX j=0;j<jcount;++j) {
        T y = offy + j*sy;
        OC_INDEX j2a = OC_INDEX(floor(y));
        OC_INDEX j2b = j2a + 1;
        if(j2a<0)          { j2a = 0;     j2b = OC_MIN(1,j2max); }
        else if(j2b>j2max) { j2b = j2max; j2a = OC_MAX(0,j2max-1); }
        T ty = y - j2a;
        ty = (ty<-0.5 ? -0.5 : (ty>1.5 ? 1.5 : ty));
        OC_INDEX i2a = 0;
        OC_INDEX i2b = OC_MIN(1,i2max);
        OC_INDEX i=0;
        if(i<ilow) {
          // Off left edge of import mesh; x-interpolation uses i2 = 0 and 1
          w000 = GetVal(import_grid,import_dims,i2a,j2a,k2a);
          w100 = GetVal(import_grid,import_dims,i2a,j2a,k2b);  v00 = (1.-tz)*w000 + tz*w100;
          w001 = GetVal(import_grid,import_dims,i2b,j2a,k2a);
          w101 = GetVal(import_grid,import_dims,i2b,j2a,k2b);  v01 = (1.-tz)*w001 + tz*w101;
          w010 = GetVal(import_grid,import_dims,i2a,j2b,k2a);
          w110 = GetVal(import_grid,import_dims,i2a,j2b,k2b);  v10 = (1.-tz)*w010 + tz*w110;
          w011 = GetVal(import_grid,import_dims,i2b,j2b,k2a);
          w111 = GetVal(import_grid,import_dims,i2b,j2b,k2b);
          v11 = (1.-tz)*w011 + tz*w111;
          u0 = (1.-ty)*v00 + ty*v10;
          u1 = (1.-ty)*v01 + ty*v11;
          for(;i<ilow;++i) {
            T tx = OC_MAX(offx + i*sx,-0.5); // Limit extrapolation
            Set(i,j,k,static_cast<ConstGridValRef>((1.-tx)*u0 + tx*u1));
          }
        }
        for(;i<ihigh-1;++i) { // x coord overlaps import mesh
          T x = offx + i*sx;
          i2a = OC_INDEX(floor(x));
          i2b = i2a + 1;
          T tx = x - i2a;
          w000 = GetVal(import_grid,import_dims,i2a,j2a,k2a);
          w100 = GetVal(import_grid,import_dims,i2a,j2a,k2b);  v00 = (1.-tz)*w000 + tz*w100;
          w001 = GetVal(import_grid,import_dims,i2b,j2a,k2a);
          w101 = GetVal(import_grid,import_dims,i2b,j2a,k2b);  v01 = (1.-tz)*w001 + tz*w101;
          w010 = GetVal(import_grid,import_dims,i2a,j2b,k2a);
          w110 = GetVal(import_grid,import_dims,i2a,j2b,k2b);  v10 = (1.-tz)*w010 + tz*w110;
          w011 = GetVal(import_grid,import_dims,i2b,j2b,k2a);
          w111 = GetVal(import_grid,import_dims,i2b,j2b,k2b);
          v11 = (1.-tz)*w011 + tz*w111;
          u0 = (1.-ty)*v00 + ty*v10;
          u1 = (1.-ty)*v01 + ty*v11;
          Set(i,j,k,static_cast<ConstGridValRef>((1.-tx)*u0 + tx*u1));
        }
        if(i<icount) {
          // Off right edge of import mesh; x-interpolation uses
          // i2 = i2max-1 and i2max
          i2a = OC_MAX(0,i2max - 1);
          i2b = i2max;
          w000 = GetVal(import_grid,import_dims,i2a,j2a,k2a);
          w100 = GetVal(import_grid,import_dims,i2a,j2a,k2b);  v00 = (1.-tz)*w000 + tz*w100;
          w001 = GetVal(import_grid,import_dims,i2b,j2a,k2a);
          w101 = GetVal(import_grid,import_dims,i2b,j2a,k2b);  v01 = (1.-tz)*w001 + tz*w101;
          w010 = GetVal(import_grid,import_dims,i2a,j2b,k2a);
          w110 = GetVal(import_grid,import_dims,i2a,j2b,k2b);  v10 = (1.-tz)*w010 + tz*w110;
          w011 = GetVal(import_grid,import_dims,i2b,j2b,k2a);
          w111 = GetVal(import_grid,import_dims,i2b,j2b,k2b);
          v11 = (1.-tz)*w011 + tz*w111;
          u0 = (1.-ty)*v00 + ty*v10;
          u1 = (1.-ty)*v01 + ty*v11;
          for(;i<icount;++i) {
            T tx = OC_MIN(offx - i2a + i*sx,1.5);
            /// Limit extrapolation
            Set(i,j,k,static_cast<ConstGridValRef>((1.-tx)*u0 + tx*u1));
          }
        }
      }
    }
  } else {
    // Tricubic interpolation.  Two options, controlled by
    // #if/#else/#endif.  Original option uses interpolating cubics
    // through four equally spaced points (with panel shifting).  The
    // alternative uses Catmull–Rom splines in the interior, and an
    // interpolating quadratic at the boundaries.  The former provides
    // a continuous interpolation but the first derivative is in
    // general discontinuous across nodes.  The latter is C^1.
    constexpr int SPLINEPTS = 4;
    std::vector<GridVal> q(SPLINEPTS,ValDim);
    std::vector<GridVal> qq(SPLINEPTS*SPLINEPTS,ValDim);
    for(OC_INDEX k=0;k<kcount;++k) {
      OC_INDEX k2[4];
      T zwa,zwb,zwc,zwd;
      T z = offz + k*sz;
      k2[0] = OC_INDEX(floor(z))-1;
      if(k2max>=3) { // Cubic interpolation
        k2[3] = k2[0] + 3;
        if(k2[0]<0)          { k2[0] = 0;     k2[3] = 3; }
        else if(k2[3]>k2max) { k2[3] = k2max; k2[0] = k2max-3; }
        k2[1] = k2[0]+1;  k2[2] = k2[0]+2;
        T tz = z - k2[1];
        tz = (tz<-1.5 ? -1.5 : (tz>2.5 ? 2.5 : tz)); // Limit extrapolation
#if 0 // Cubic interpolation
        zwa = (-1./6.)*tz*(tz-1)*(tz-2);
        zwb = (0.5)*(tz+1)*(tz-1)*(tz-2);
        zwc = (-0.5)*(tz+1)*tz*(tz-2);
        zwd = (1./6.)*(tz+1)*tz*(tz-1);
#else // Spline interpolation
        if(tz<0) {
          // At left edge; use quadratic interpolation
          zwa = 0.5*tz*(tz-1.0);
          zwb = (1+tz)*(1.0-tz);
          zwc = 0.5*tz*(1.0+tz);
          zwd = 0.0;
        } else if(tz>1) {
          // At right edge; use quadratic interpolation
          zwa = 0.0;
          zwb = 0.5*(tz-1.0)*(tz-2.0);
          zwc = tz*(2.0-tz);
          zwd = 0.5*tz*(tz-1.0);
        } else {
          // Catmull-Rom cubic spline
          // Note: The first derivative of the preceding left/right
          // edge quadratic interpolations match the first derivative
          // of the adjoining Catmull-Rom cubic spline.
          zwa = 0.5*(tz*((2-tz)*tz-1));
          zwb = 0.5*(tz*tz*(3*tz-5)+2);
          zwc = 0.5*(tz*((4-3*tz)*tz+1));
          zwd = 0.5*tz*tz*(tz-1);
        }
#endif // Cubic/spline interpolation
      } else if(k2max>=1) { // Linear interpolation
        k2[3] = (++k2[0]) + 1;
        if(k2[0]<0)          { k2[0] = 0;     k2[3] = OC_MIN(1,k2max); }
        else if(k2[3]>k2max) { k2[3] = k2max; k2[0] = OC_MAX(0,k2max-1); }
        k2[1] = k2[0];    k2[2] = k2[3];
        T tz = z - k2[1];
        tz = (tz<-0.5 ? -0.5 : (tz>1.5 ? 1.5 : tz)); // Limit extrapolation
        zwb = 1.0-tz;
        zwc = tz;
        zwa = zwd = 0.0;
      } else { // Single point in z direction; use constant value
        k2[0] = k2[1] = k2[2] = k2[3] = 0;
        zwb = 1.0;
        zwa = zwc = zwd = 0.0;
      }

      for(OC_INDEX j=0;j<jcount;++j) {
        OC_INDEX j2[4];
        T ywa,ywb,ywc,ywd;
        T y = offy + j*sy;
        j2[0] = OC_INDEX(floor(y))-1;
        if(j2max>=3) { // Cubic interpolation
          j2[3] = j2[0] + 3;
          if(j2[0]<0)          { j2[0] = 0;     j2[3] = OC_MIN(3,j2max); }
          else if(j2[3]>j2max) { j2[3] = j2max; j2[0] = OC_MAX(0,j2max-3); }
          j2[1] = j2[0]+1;  j2[2] = j2[0]+2;
          T ty = y - j2[1];
          ty = (ty<-1.5 ? -1.5 : (ty>2.5 ? 2.5 : ty)); // Limit extrapolation
#if 0 // Cubic interpolation
          ywa = (-1./6.)*ty*(ty-1)*(ty-2);
          ywb = (0.5)*(ty+1)*(ty-1)*(ty-2);
          ywc = (-0.5)*(ty+1)*ty*(ty-2);
          ywd = (1./6.)*(ty+1)*ty*(ty-1);
#else // Spline interpolation
          if(ty<0) { // Left edge; use quadratic interpolation
            ywa = 0.5*ty*(ty-1.0);
            ywb = (1+ty)*(1.0-ty);
            ywc = 0.5*ty*(1.0+ty);
            ywd = 0.0;
          } else if(ty>1) { // Right edge; use quadratic interpolation
            ywa = 0.0;
            ywb = 0.5*(ty-1.0)*(ty-2.0);
            ywc = ty*(2.0-ty);
            ywd = 0.5*ty*(ty-1.0);
          } else { // Catmull-Rom cubic spline
            ywa = 0.5*(ty*((2-ty)*ty-1));
            ywb = 0.5*(ty*ty*(3*ty-5)+2);
            ywc = 0.5*(ty*((4-3*ty)*ty+1));
            ywd = 0.5*ty*ty*(ty-1);
          }
#endif // Cubic/spline interpolation
        } else if(j2max>=1) { // Linear interpolation
          j2[3] = (++j2[0]) + 1;
          if(j2[0]<0)          { j2[0] = 0;     j2[3] = OC_MIN(1,j2max); }
          else if(j2[3]>j2max) { j2[3] = j2max; j2[0] = OC_MAX(0,j2max-1); }
          j2[1] = j2[0];    j2[2] = j2[3];
          T ty = y - j2[1];
          ty = (ty<-0.5 ? -0.5 : (ty>1.5 ? 1.5 : ty)); // Limit extrapolation
          ywb = 1.0-ty;
          ywc = ty;
          ywa = ywd = 0.0;
        } else { // Single point in y direction; use constant value
          j2[0] = j2[1] = j2[2] = j2[3] = 0;
          ywb = 1.0;
          ywa = ywc = ywd = 0.0;
        }

        for(OC_INDEX i=0;i<icount;++i) {
          OC_INDEX i2[4];
          T xwa,xwb,xwc,xwd;
          T x = offx + i*sx;
          i2[0] = OC_INDEX(floor(x))-1;
          if(i2max>=3) { // Cubic interpolation
            i2[3] = i2[0] + 3;
            if(i2[0]<0)          { i2[0] = 0;     i2[3] = OC_MIN(3,i2max); }
            else if(i2[3]>i2max) { i2[3] = i2max; i2[0] = OC_MAX(0,i2max-3); }
            i2[1] = i2[0]+1;  i2[2] = i2[0]+2;
            T tx = x - i2[1];
            tx = (tx<-1.5 ? -1.5 : (tx>2.5 ? 2.5 : tx)); // Limit extrapolation
#if 0 // Cubic interpolation
            xwa = (-1./6.)*tx*(tx-1)*(tx-2);
            xwb = (0.5)*(tx+1)*(tx-1)*(tx-2);
            xwc = (-0.5)*(tx+1)*tx*(tx-2);
            xwd = (1./6.)*(tx+1)*tx*(tx-1);
#else // Spline interpolation
            if(tx<0) { // Left edge; use quadratic interpolation
              xwa = 0.5*tx*(tx-1.0);
              xwb = (1+tx)*(1.0-tx);
              xwc = 0.5*tx*(1.0+tx);
              xwd = 0.0;
            } else if(tx>1) { // Right edge; use quadratic interpolation
              xwa = 0.0;
              xwb = 0.5*(tx-1.0)*(tx-2.0);
              xwc = tx*(2.0-tx);
              xwd = 0.5*tx*(tx-1.0);
            } else { // Catmull-Rom cubic spline
              xwa = 0.5*(tx*((2-tx)*tx-1));
              xwb = 0.5*(tx*tx*(3*tx-5)+2);
              xwc = 0.5*(tx*((4-3*tx)*tx+1));
              xwd = 0.5*tx*tx*(tx-1);
            }
#endif // Cubic/spline interpolation
          } else if(i2max>=1) { // Linear interpolation
            i2[3] = (++i2[0]) + 1;
            if(i2[0]<0)          { i2[0] = 0;     i2[3] = OC_MIN(1,i2max); }
            else if(i2[3]>i2max) { i2[3] = i2max; i2[0] = OC_MAX(0,i2max-1); }
            i2[1] = i2[0];    i2[2] = i2[3];
            T tx = x - i2[1];
            tx = (tx<-0.5 ? -0.5 : (tx>1.5 ? 1.5 : tx)); // Limit extrapolation
            xwb = 1.0 - tx;
            xwc = tx;
            xwa = xwd = 0.0;
          } else { // Single point in x direction; use constant value
            i2[0] = i2[1] = i2[2] = i2[3] = 0;
            xwb = 1.0;
            xwa = xwc = xwd = 0.0;
          }

          // First do cubic interpolations along z
          OC_INDEX ii,jj;
          for(jj=0;jj<SPLINEPTS;++jj) {
            for(ii=0;ii<SPLINEPTS;++ii) {
              GridVal gva = GetVal(import_grid,import_dims,i2[ii],j2[jj],k2[0]);
              GridVal gvb = GetVal(import_grid,import_dims,i2[ii],j2[jj],k2[1]);
              GridVal gvc = GetVal(import_grid,import_dims,i2[ii],j2[jj],k2[2]);
              GridVal gvd = GetVal(import_grid,import_dims,i2[ii],j2[jj],k2[3]);
              qq[ii+jj*SPLINEPTS] = zwa*gva + zwb*gvb + zwc*gvc + zwd*gvd;
            }
          }

          // Next cubic interpolations along y (SPLINEPTS == 4)
          for(ii=0;ii<SPLINEPTS;++ii) {
            q[ii] = ywa*qq[ii+0*SPLINEPTS] + ywb*qq[ii+1*SPLINEPTS]
                  + ywc*qq[ii+2*SPLINEPTS] + ywd*qq[ii+3*SPLINEPTS];
          }

          // Finally, cubic interpolation along x (SPLINEPTS == 4)
          Set(i,j,k,static_cast<ConstGridValRef>
              (xwa*q[0]+xwb*q[1]+xwc*q[2]+xwd*q[3]));
        }
      }
    }
  }

  // dummy_grid is automatically freed on exit
#undef MEMBERNAME
}


// ResampleCopyAverage is similar to ResampleCopy, except rather than
// resampling through samples on a fit curve, instead each resampled
// value is the average value from the cells in source mesh lying in
// the footprint of the resample cell.
template <typename T>
void Vf_GridVec<T>::ResampleCopyAverage
(const Vf_GridVec<T>& import_mesh,
 const Nb_BoundingBox<T> &newrange,
 OC_INDEX icount,OC_INDEX jcount,OC_INDEX kcount)
{ // Note: This routine supports import_mesh == *this
#define MEMBERNAME "ResampleCopyAverage"
  if(icount<1 || jcount<1 || kcount<1) {
    throw(Oc_Exception(-1,STDDOC,"%s: icount=%ld, jcount=%ld, kcount=%ld",
                       ErrBadParam,long(icount),long(jcount),long(kcount)));
  }
  assert(ValDim == import_mesh.ValDim);
  assert(import_mesh.coords_step.x>0
         && import_mesh.coords_step.y>0
         && import_mesh.coords_step.z>0);


  // Collect grid data from import mesh.  This allows import_mesh
  // and *this to be the same mesh.
  OC_INDEX i2max,j2max,k2max;
  import_mesh.GetSpatialDimensions(i2max,j2max,k2max); --i2max; --j2max; --k2max;
  Nb_Vec3<T> import_coords_base = import_mesh.coords_base;
  Nb_Vec3<T> import_coords_step = import_mesh.coords_step;

  // Copy Vf_Mesh base from import_mesh
  if(this != &import_mesh) {
    SetFilename(import_mesh.GetName());
    SetTitle(import_mesh.GetTitle());
    SetDescription(import_mesh.GetDescription());
    SetMeshUnit(import_mesh.GetMeshUnit());
    SetValueUnits(import_mesh.GetValueUnits());
    SetValueLabels(import_mesh.GetValueLabels());
    SetDisplayValueScale(import_mesh.GetDisplayValueScale());
    ValueMultiplier = import_mesh.GetValueMultiplier();
    import_mesh.GetMagHints(MinMagHint,MaxMagHint);
  }


  // Initialize non-data portions of new grid
  range = newrange;
  coords_step.x = range.GetWidth()/icount;
  coords_step.y = range.GetHeight()/jcount;
  coords_step.z = range.GetDepth()/kcount;
  range.GetMinPt(coords_base);
  coords_base += 0.5*coords_step;

  Nb_Vec3<T> maxpt;
  range.GetMaxPt(maxpt);
  maxpt -= 0.5*coords_step;
  data_range.Set(coords_base,maxpt);

  boundary_from_data = 1;
  FillDataBoundaryList(boundary); // NB: This routine requires
  /// that range be already set so that GetRange returns the
  /// correct values.

  T offx
    = (coords_base.x-import_coords_base.x)/import_coords_step.x;
  T offy
    = (coords_base.y-import_coords_base.y)/import_coords_step.y;
  T offz
    = (coords_base.z-import_coords_base.z)/import_coords_step.z;
  T sx = coords_step.x/import_coords_step.x;
  T sy = coords_step.y/import_coords_step.y;
  T sz = coords_step.z/import_coords_step.z;

  std::vector<T> dummy_grid;
  const GridSpatialDims import_dims = import_mesh.GetSpatialDimensions();
  const std::vector<T>* import_grid_ptr = &(import_mesh.grid);
  if(grid.data() == import_mesh.grid.data()) {
    // Resample onto same grid; create holding space.
    // See notes in ::ResampleCopy
    grid.swap(dummy_grid);
    import_grid_ptr = &dummy_grid;
  }
  const std::vector<T>& import_grid = *import_grid_ptr;
  SetDimens(icount,jcount,kcount);

  for(OC_INDEX k=0;k<kcount;++k) {
    T k2a = OC_MAX(-0.5,offz + (k-0.5)*sz);
    OC_INDEX k2start = OC_MAX(0,OC_INDEX(OC_ROUND(k2a)));
    T kawgt = (k2start+0.5)-k2a;

    T k2b = OC_MIN(offz + (k+0.5)*sz,k2max+0.5);
    OC_INDEX k2stop = OC_MIN(OC_INDEX(OC_ROUND(k2b)),k2max);
    T kbwgt = k2b-(k2stop-0.5);
    if(k2start == k2stop) { kawgt = kbwgt = k2b-k2a; } // 1 cell

    for(OC_INDEX j=0;j<jcount;++j) {
      T j2a = OC_MAX(-0.5,offy + (j-0.5)*sy);
      OC_INDEX j2start = OC_MAX(0,OC_INDEX(OC_ROUND(j2a)));
      T jawgt = (j2start+0.5)-j2a;

      T j2b = OC_MIN(offy + (j+0.5)*sy,j2max+0.5);
      OC_INDEX j2stop = OC_MIN(OC_INDEX(OC_ROUND(j2b)),j2max);
      T jbwgt = j2b-(j2stop-0.5);
      if(j2start == j2stop) { jawgt = jbwgt = j2b-j2a; } // 1 cell

      for(OC_INDEX i=0;i<icount;++i) {
        T i2a = OC_MAX(-0.5,offx + (i-0.5)*sx);
        OC_INDEX i2start = OC_MAX(0,OC_INDEX(OC_ROUND(i2a)));
        T iawgt = (i2start+0.5)-i2a;

        T i2b = OC_MIN(offx + (i+0.5)*sx,i2max+0.5);
        OC_INDEX i2stop = OC_MIN(OC_INDEX(OC_ROUND(i2b)),i2max);
        T ibwgt = i2b-(i2stop-0.5);
        if(i2start == i2stop) { iawgt = ibwgt = i2b-i2a; } // 1 cell

        GridVal sum(ValDim,0.0);
        T zwgt,yzwgt,xyzwgt;
        for(OC_INDEX k2=k2start;k2<=k2stop;++k2) {
          if(k2==k2start)     zwgt = kawgt;
          else if(k2==k2stop) zwgt = kbwgt;
          else                zwgt = 1.0;
          for(OC_INDEX j2=j2start;j2<=j2stop;++j2) {
            if(j2==j2start)     yzwgt = jawgt*zwgt;
            else if(j2==j2stop) yzwgt = jbwgt*zwgt;
            else                yzwgt = zwgt;
            for(OC_INDEX i2=i2start;i2<=i2stop;++i2) {
              if(i2==i2start)     xyzwgt = iawgt*yzwgt;
              else if(i2==i2stop) xyzwgt = ibwgt*yzwgt;
              else                xyzwgt = yzwgt;
              GridVal tmp = GetVal(import_grid,import_dims,i2,j2,k2);
              sum += xyzwgt * tmp;
            }
          }
        }
        sum *= 1.0/((k2b-k2a)*(j2b-j2a)*(i2b-i2a));
        Set(i,j,k,static_cast<ConstGridValRef>(sum));
      }
    }
  }

  // dummy_grid is automatically freed on exit
#undef MEMBERNAME
}

template <typename T>
void
Vf_GridVec<T>::ResetBasePoint()
{ // Resets basepoint and reorders data so all steps are >= 0
#define MEMBERNAME "ResetBasePoint"
  OC_INDEX idim, jdim, kdim;
  GetSpatialDimensions(idim,jdim,kdim);

  if(coords_step.x<0) {
    // Flip x coordinates
    coords_base.x += coords_step.x * (idim-1);
    coords_step.x *= -1;
    for(OC_INDEX k=0;k<kdim;++k) {
      for(OC_INDEX j=0;j<jdim;++j) {
        for(OC_INDEX i=0;i<idim/2;++i) {
          GridVal tmp = (*this)(i,j,k); // Reorder values about x
          Set(i,j,k,(*this)(idim-1-i,j,k));
          Set(idim-1-i,j,k,static_cast<ConstGridValRef>(tmp));
        }
      }
    }
  }

  if(coords_step.y<0) {
    // Flip y coordinates
    coords_base.y += coords_step.y * (jdim-1);
    coords_step.y *= -1;
    for(OC_INDEX k=0;k<kdim;++k) {
      for(OC_INDEX j=0;j<jdim/2;++j) {
        OC_INDEX j2 = jdim - 1 - j; // Reorder values about y
        for(OC_INDEX i=0;i<idim;++i) {
          GridVal tmp = (*this)(i,j,k);
          Set(i,j,k,(*this)(i,j2,k));
          Set(i,j2,k,static_cast<ConstGridValRef>(tmp));
        }
      }
    }
  }

  if(coords_step.z<0) {
    // Flip z coordinates
    coords_base.z += coords_step.z * (kdim-1);
    coords_step.z *= -1;
    for(OC_INDEX k=0;k<kdim/2;++k) {
      OC_INDEX k2 = kdim - 1 - k; // Reorder values about z
      for(OC_INDEX j=0;j<jdim;++j) {
        for(OC_INDEX i=0;i<idim;++i) {
          GridVal tmp = (*this)(i,j,k);
          Set(i,j,k,(*this)(i,j,k2));
          Set(i,j,k2,static_cast<ConstGridValRef>(tmp));
        }
      }
    }
  }

#undef MEMBERNAME
}

template <typename T>
void
Vf_GridVec<T>::ShiftBasePoint(Nb_Vec3<T> newbase)
{ // Shifts basepoint (and full mesh) to newbase
#define MEMBERNAME "ShiftBasePoint"
  Nb_Vec3<T> offset = newbase - coords_base;
  coords_base = newbase;
  Nb_Vec3<T> minpt;  Nb_Vec3<T> maxpt;
  range.GetExtremes(minpt,maxpt);
  minpt += offset;          maxpt += offset;
  range.Set(minpt,maxpt);
  if(boundary_from_data) {
    // Reset boundary from mesh range
    FillDataBoundaryList(boundary);
  } else {
    // Offset boundary
    Nb_Vec3<T> *vptr;
    Nb_List_Index< Nb_Vec3<T> > key;
    for(vptr=boundary.GetFirst(key);
      vptr!=NULL;
      vptr=boundary.GetNext(key)) {
      (*vptr) += offset;
    }
  }
#undef MEMBERNAME
}


//////////////////////////////////////////////////////////////////////////
// General (non-regular) 3D mesh of Nb_Vec3<T>'s

// Generic Mesh functions /////////////////////
template <typename T>
void Vf_GeneralMesh<T>::GetRange(Nb_BoundingBox<T> &myrange) const
{
  myrange = range;
}

template <typename T>
void Vf_GeneralMesh<T>::UpdateRange()
{
  if(boundary_from_data && !boundary_range.Contains(data_range)) {
    Nb_Vec3<T> minpt,maxpt;
    data_range.GetExtremes(minpt,maxpt);
    Nb_Vec3<T> margin=step_hints;
    margin*=0.5;
    minpt -= margin;
    maxpt += margin;
    range.Set(minpt,maxpt);
  } else {
    range=data_range;
    range.ExpandWith(boundary_range);
  }
}

template <typename T>
void Vf_GeneralMesh<T>::GetDataRange(Nb_BoundingBox<T> &myrange) const
{
  myrange=data_range;
}

template <typename T>
void Vf_GeneralMesh<T>::GetBoundaryList
(Nb_List< Nb_Vec3<T> > &boundary_list) const {
  if(boundary_from_data) {
    FillDataBoundaryList(boundary_list); // NB: FillDataBoundaryList is
    /// a routine in the parent class, which will turn around and call
    /// GetRange in this child class to get the information
    /// needed to construct the boundary.
  } else {
    boundary_list=boundary;
  }
}

template <typename T>
OC_INDEX Vf_GeneralMesh<T>::ColorQuantityTypes
(Nb_List<Nb_DString> &types) const
{
  types.Clear();
  for(const std::string& str : Vf_ColorQuantity<T>::GetNames()) {
    types.Append(str.c_str());
  }
  // Additional, nonbase mesh-supplied types:
  types.Append(Nb_DString("slice")); // Note: For historical reasons
  /// this is quantity is called ZSLICE in the code, but the name
  /// exported to the user interface is now just "slice", to more
  /// accurately describe the quantity in the case were the user has
  /// applied an axis transformation.
  types.Append(Nb_DString("none"));
  return types.GetSize();
}

template <typename T>
OC_BOOL Vf_GeneralMesh<T>::ColorQuantityTransform
(const Nb_DString flipstr,
 const Nb_DString& quantity_in,OC_REAL8 coloroffset_in,OC_BOOL invert_in,
 Nb_DString& quantity_out,OC_REAL8& coloroffset_out,OC_BOOL& invert_out) const
{
  return ColorQuantityTransformHelper(flipstr,
                                      quantity_in,coloroffset_in,invert_in,
                                      quantity_out,coloroffset_out,invert_out);
}

template <typename T>
OC_BOOL Vf_GeneralMesh<T>::FindClosest(const Nb_Vec3<T> &pos,
                                       Nb_LocatedVector<T> &lv)
{
  if(GetSize()<1) return 1; // No boxes
  OC_INT4m dummy;
  Nb_Vec3<T> work_pos=pos;
  std::vector<T> locval;
  data_range.MoveInto(work_pos);
  OC_BOOL errorcode=boxes.GetClosest3D_via_2D(work_pos,locval,dummy);
  if(errorcode==0) {
    lv=locval;
    if(!range.IsIn(pos)) errorcode = 1;
  }
  return errorcode;
}

template <typename T>
void Vf_GeneralMesh<T>::GetZsliceParameters(T& zslicebase,
                                            T& zstep)
{
  Nb_Vec3<T> tempmin,tempmax;
  data_range.GetExtremes(tempmin,tempmax);
  T zrangespan = tempmax.z-tempmin.z;
  zslicebase = tempmin.z;
  zstep = zrangespan/zslice_count;
}

template <typename T>
void Vf_GeneralMesh<T>::GetZslice(T zlow,T zhigh,
                                  OC_INDEX& islicelow,OC_INDEX& islicehigh)
{ // Coordinate this with the method used in GetDisplayList()
  // The exports should be interpreted as including islicelow,
  // and everything above up to but not including islicehigh.
  Nb_Vec3<T> tempmin,tempmax;
  data_range.GetExtremes(tempmin,tempmax);
  T zrangespan = tempmax.z-tempmin.z;

  if(zrangespan==0.0) {
    // Special case; all data vectors are in the same slice,
    // namely 0.
    islicelow=0;
    if(zlow<=tempmin.z && zhigh>tempmax.z) islicehigh=1; // All
    else                                   islicehigh=0; // None
    return;
  }

  // Bound import range, to protect against integer overflow below
  if(zlow<=tempmin.z-zrangespan) {
    zlow=tempmin.z-zrangespan;
    if(zhigh<zlow) zhigh=zlow;
  }
  if(zhigh>tempmax.z+zrangespan) {
    zhigh=tempmax.z+zrangespan;
    if(zlow>zhigh) zlow=zhigh;
  }

  islicelow =
    static_cast<OC_INDEX>(floor(zslice_count*(zlow-tempmin.z)
                             /zrangespan));
  islicehigh =
    static_cast<OC_INDEX>(ceil(zslice_count*(zhigh-tempmin.z)
                             /zrangespan));

  if(islicelow<0)             islicelow=0; // Safety
  if(islicehigh>zslice_count) islicehigh=zslice_count;
  if(islicehigh<islicelow)    islicehigh=islicelow;
}

template <typename T>
OC_INDEX Vf_GeneralMesh<T>::GetDisplayList
(T& xstep_request,
 T& ystep_request,
 T& zstep_request,
 const Nb_BoundingBox<T>& range_request,
 const char *colorquantity,
 OC_REAL8 coloroffset,
 OC_BOOL invert, OC_BOOL trimtiny,
 Nb_List< Vf_DisplayVector<T> >& display_list)
{
#define MEMBERNAME "GetDisplayList"

  display_list.Clear();
  if(GetSize()<1) {
    return 0; // No boxes, empty display list.  Incidentally,
    /// this check ensures that we don't call boxes.GetClosest2D
    /// below with no boxes (which is something Vf_BoxList
    /// doesn't like).
  }

  typename Vf_ColorQuantity<T>::ColorQuantityAttributes cqattrib
    = Vf_ColorQuantity<T>::GetAttributes(colorquantity);

  enum Gm3Color { GM3_NONE, GM3_STD, GM3_ZSLICE };
  Gm3Color cq=GM3_NONE;

  if(cqattrib.fcn) {
    cq=GM3_STD;
  } else if(strcmp("slice",colorquantity)==0) {
    cq=GM3_ZSLICE;  // Mesh-defined quantity
  }

  Nb_BoundingBox<T> work_range(data_range);

  Nb_Vec3<T> sminpt,smaxpt;
  Nb_Vec3<T> minpt,maxpt;
  range_request.GetExtremes(sminpt,smaxpt);
  Convert(sminpt,minpt);
  Convert(smaxpt,maxpt);
  work_range.ExpandWith(minpt);
  work_range.ExpandWith(maxpt);
  work_range.GetExtremes(minpt,maxpt);

  // Vf_BoxList gets very upset if you call GetClosest2D with a
  // point outside its refinement boundary.
  T xmin,ymin,xmax,ymax;
  boxes.GetBoxRegion(xmin,ymin,xmax,ymax);
  if(minpt.x<xmin) minpt.x=xmin;
  if(minpt.y<ymin) minpt.y=ymin;
  if(maxpt.x>xmax) maxpt.x=xmax;
  if(maxpt.y>ymax) maxpt.y=ymax;

  T magsq,minmagsq; // NOTE: Properties are scaled so
  // that effective "maxmagsq" is 1.0.
  if(MinMagHint>MaxMagHint) {
    NonFatalError(STDDOC,"MinMagHint (%g) > MaxMagHintValue (%g)",
                  static_cast<double>(MinMagHint),
                  static_cast<double>(MaxMagHint));
    return display_list.GetSize(); // Empty grid
  }

  if(!trimtiny) {
    minmagsq = 0.0;
  } else if(MaxMagHint>0.0) {
    // minmagsq is intended for display optimization, not display
    // selection.  Guarantee here some more-or-less arbitrary minimum
    // range between minmag cutoff and MaxMagHint.
    if(MinMagHint<MaxMagHint/1024.) {
      minmagsq=MinMagHint/MaxMagHint;
      minmagsq*=minmagsq;
      minmagsq*=0.999; // Round down 0.1% to protect against round-off
    } else {
      minmagsq = 1.0/(1024.*1024.);
    }
  } else {
    minmagsq=1e-16;  // Pretend MaxMagHint=1.0, and MinMagHint=1e-8
  }

  const T datascale = GetDisplayValueScale();
  T wvscale=MaxMagHint;

  if(fabs(ValueMultiplier)<1.0 && wvscale>FLT_MAX*ValueMultiplier) {
    NonFatalError(STDDOC,"Value scale range error (too big): %g",
                  static_cast<double>(datascale));
    return display_list.GetSize(); // Empty grid
  }
  wvscale/=ValueMultiplier;

  // minmagsq is used for excluding small vectors.  Transform
  // this to raw data scale, so we can do this check before
  // scaling the data vectors.  NOTE: minmagsq scaling should
  // be unaffected by datascale.
  minmagsq *= wvscale; // NB: (wvscale*wvscale) might overflow,
  minmagsq *= wvscale; //  but (magsq*wvscale)*wvscale shouldn't.

  if(datascale>1.0 && wvscale>FLT_MAX/datascale) {
    NonFatalError(STDDOC,"Value scale range error (too big): %g",
                  static_cast<double>(datascale));
    return display_list.GetSize(); // Empty grid
  }
  wvscale*=datascale;

  if(wvscale==0.0) wvscale=1.0; // Safety
  T wvmult=1.0/wvscale;

  // Extract z-range for use by zslice coloring
  OC_INDEX zslice;
  T zrangemid=0.,zrangemult=1.0,zrangemin=0.,zrangespanrecip=1.0;
  Nb_Vec3<T> datamin_,datamax_;
  data_range.GetExtremes(datamin_,datamax_);
  const Nb_Vec3<T> datamin(datamin_);
  const Nb_Vec3<T> datamax(datamax_);
  zrangemin = datamin.z;
  zrangemid = (datamin.z + datamax.z)/2.0;
  T zrangespan = datamax.z-datamin.z;
  if(zrangespan==0.0) zrangespanrecip=1.0;  // Safety
  else                zrangespanrecip=1.0/zrangespan;
  if(cq==GM3_ZSLICE) {
    zrangemult=zrangespanrecip;
    T tempgrvs = GetDisplayValueScale();
    if(tempgrvs>1.0 && zrangemult > FLT_MAX / tempgrvs) {
      NonFatalError(STDDOC,"Value scale range error (too big): %g",
                    static_cast<double>(tempgrvs));
      return display_list.GetSize(); // Empty grid
    } else {
      zrangemult *= tempgrvs;
    }
    if(zrangemult==0.0) zrangemult=1.0; // Safety
  }

  Vf::ShadeVec shade;
  /// ShadeVec initializes to {0.5,0.5}. We only need to fully
  /// initialize shade once, provided the colorquantity is fixed
  /// throughout the boxes iteration and it fills all the relevant
  /// bits of shade.

  boxes.ClearSelectCounts();
  if((minpt.x+xstep_request)==minpt.x ||
     (maxpt.x+xstep_request)==maxpt.x ||
     (minpt.y+ystep_request)==minpt.y ||
     (maxpt.y+ystep_request)==maxpt.y ||
     (minpt.z+zstep_request)==minpt.z ||
     (maxpt.z+zstep_request)==maxpt.z   ) {
    // Step request is 0 or too small; return whole list
    const OC_INDEX boxes_size = boxes.GetSize();
    for(OC_INDEX pt_index=0; pt_index<boxes_size; ++pt_index) {
      // NB: There is a parallel branch below corresponding to the
      //     sub-sampled case
      Nb_LocatedVector<T> lv;
      boxes.GetPoint(pt_index,lv); // Note: Increments pt_index select_count
      magsq=lv.value.MagSq();
      if(magsq<=minmagsq) continue; // Skip tiny vectors
      /// Note that minmagsq is at raw data scale, unless trimtiny is
      /// false, in which case minmagsq=0.0. Note: There are cases,
      /// particularly for scalar fields, where one would like magsq==0
      /// pixels displayed. But it is not obvious how to discriminate
      /// between those situations and the far more common case where
      /// magsq==0 indicates an Ms==0 empty space that is more usefully
      /// left unpainted.

      if(fabs(wvscale)<1.0 && magsq>(FLT_MAX*wvscale)*wvscale) {
        // Vector will overflow floating point range; resize
        lv.value*=sqrt(FLT_MAX/magsq);
        magsq=FLT_MAX;
      } else {
        magsq*=wvmult; // NB: (wvmult*wvmult) might overflow,
        magsq*=wvmult; //  but (magsq*wvmult)*wvmult shouldn't.
        lv.value*=wvmult; // User specified data value scaling
      }

      switch(cq) {
      case GM3_STD:
        (*(cqattrib.fcn))(lv.value,shade);
        break;
      case GM3_ZSLICE:
        shade[0] = (lv.location.z-zrangemid)*zrangemult + 0.5;
        break;
      default:
        break;
      }

      // Make coloroffset and invert adjustments
      if(cqattrib.edge == Vf_ColorQuantity<T>::EdgeType::Periodic) {
        // Assume at this point that 0.0 <= shade[0] <= 1.0.
        if(coloroffset != 0.0) {
          // NB: If no coloroffset shift is requested, then don't change
          // shade[0] == 1.0 to 0.0.
          shade[0] += coloroffset;
          shade[0] -= floor(shade[0]);
        }
      } else { // Hard limit
        shade[0] += coloroffset;
        if(shade[0] > 1.0)      shade[0] = 1.0;
        else if(shade[0] < 0.0) shade[0] = 0.0;
      }
      if(invert) {
        shade[0] = 1.0f - shade[0];
        shade[1] = 1.0f - shade[1];
      }

      // Cut back (trim) overly large vectors
      if(magsq>1.0) {
        lv.value*=1.0/sqrt(magsq);
        magsq=1.0;
      }
      // zslice calculation.  Coordinate this with the method used in
      // GetZslice()
      zslice =
        static_cast<OC_INDEX>(floor(zslice_count*(lv.location.z-zrangemin)
                                    *zrangespanrecip));
      if(zslice<0)                  zslice=0;
      else if(zslice>=zslice_count) zslice=zslice_count-1;
      display_list.Append(Vf_DisplayVector<T>(lv.location,lv.value,
                                              shade,zslice));
    }
  } else {
    // Otherwise, center a maximal regular grid, with lattice steps
    // xstep_request, ystep_request, zstep_request, inside working box
    // region "work_range", and then use boxes.GetClosest3D to collect
    // samples from the box closest to the overlaid regular grid.
    const T fudge = 1 + 8* std::numeric_limits<T>::epsilon();
    /// Fudge factor, may help reduce display "banding" caused by rounding.

    T xstep   = fabs(xstep_request);
    T xextent = maxpt.x-minpt.x;
    /// An alternative is to use the datamin/max values for the
    /// framing, but be careful to keep the sample point requests
    /// inside min/maxpt as otherwise boxes.GetClosest3D_via_2D()
    /// will throw a conniption.
    if(xstep >= xextent) { // Special handling for big step requests
      xstep_request = xstep = xextent;
    }
    OC_INDEX ixcount = static_cast<OC_INDEX>(std::round(xextent/xstep));
    // NB: std::round() always rounds *.5 away from zero. To round *.5
    //     to even, use either std::rint() or std::nearbyint() with the
    //     default rounding mode FE_TONEAREST. Rounding away from 0 is
    //     probably more intuitive for users in this setting, as
    //     otherwise behavior differs between even and odd cases.
    T xmargin = (xextent-xstep*ixcount)/2.; // NB: May be negative
    xmargin += (xstep*fudge)/2; // Center first sample in cell center,
    // and scootch a bit to break ties that land at the exact midpoint
    // of regular samples.

    T ystep   = fabs(ystep_request);
    T yextent = maxpt.y-minpt.y;
    if(ystep >= yextent) { ystep_request = ystep = yextent; }
    OC_INDEX iycount = static_cast<OC_INDEX>(std::round(yextent/ystep));
    T ymargin = (yextent-ystep*iycount)/2.;
    ymargin += (ystep*fudge)/2;

    T zstep   = fabs(zstep_request);
    T zextent = maxpt.z-minpt.z;
    if(zstep >= zextent) { zstep_request = zstep = zextent; }
    OC_INDEX izcount = static_cast<OC_INDEX>(std::round(zextent/zstep));
    T zmargin = (zextent-zstep*izcount)/2.;
    zmargin += (zstep*fudge)/2;

    // NB: There is a parallel branch above corresponding to the
    //     whole list (not sub-sampled) case
    OC_INDEX ix,iy,iz; T x,y,z;
    OC_INT4m select_count;
    Nb_LocatedVector<T> lv;
    std::vector<T> locval;
    Nb_Vec3<T> pos(0.,0.,0.);
    for(iz=0, z=minpt.z+zmargin; iz<izcount; iz++, z+=zstep) {
      pos.z=z;
      for(iy=0, y=minpt.y+ymargin; iy<iycount; iy++, y+=ystep) {
        pos.y=y;
        for(ix=0, x=minpt.x+xmargin; ix<ixcount; ix++, x+=xstep) {
          pos.x=x;
          boxes.GetClosest3D_via_2D(pos,locval,select_count);
          if(select_count==1) {
            lv = locval;
            magsq=lv.value.MagSq();

            if(magsq<=minmagsq) continue; // Skip tiny vectors
            /// Note that minmagsq is at raw data scale, unless trimtiny
            /// is false, in which case minmagsq=0.0. Note: There are
            /// cases, particularly for scalar fields, where one would
            /// like magsq==0 pixels displayed. But it is not obvious how
            /// to discriminate between those situations and the far more
            /// common case where magsq==0 indicates an Ms==0 empty space
            /// that is more usefully left unpainted.

            if(fabs(wvscale)<1.0 && magsq>(FLT_MAX*wvscale)*wvscale) {
              // Vector will overflow floating point range; resize
              lv.value*=sqrt(FLT_MAX/magsq);
              magsq=FLT_MAX;
            } else {
              magsq*=wvmult; // NB: (wvmult*wvmult) might overflow,
              magsq*=wvmult; //  but (magsq*wvmult)*wvmult shouldn't.
              lv.value*=wvmult; // User specified data value scaling
            }

            switch(cq) {
            case GM3_STD:
              (*(cqattrib.fcn))(lv.value,shade);
              break;
            case GM3_ZSLICE:
              shade[0] = (lv.location.z-zrangemid)*zrangemult + 0.5;
              break;
            default:
              break;
            }

            // Make coloroffset and invert adjustments
            if(cqattrib.edge == Vf_ColorQuantity<T>::EdgeType::Periodic) {
              // Assume at this point that 0.0 <= shade[0] <= 1.0.
              if(coloroffset != 0.0) {
                // NB: If no coloroffset shift is requested, then don't change
                // shade[0] == 1.0 to 0.0.
                shade[0] += coloroffset;
                shade[0] -= floor(shade[0]);
              }
            } else { // Hard limit
              shade[0] += coloroffset;
              if(shade[0] > 1.0)      shade[0] = 1.0;
              else if(shade[0] < 0.0) shade[0] = 0.0;
            }
            if(invert) {
              shade[0] = 1.0f - shade[0];
              shade[1] = 1.0f - shade[1];
            }

            // Cut back (trim) overly large vectors
            if(magsq>1.0) {
              lv.value*=1.0/sqrt(magsq);
              magsq=1.0;
            }
            zslice =
              static_cast<OC_INDEX>(floor(zslice_count*(lv.location.z-zrangemin)
                                          *zrangespanrecip));
            if(zslice<0)                  zslice=0;
            else if(zslice>=zslice_count) zslice=zslice_count-1;
            display_list.Append(Vf_DisplayVector<T>(lv.location,lv.value,
                                                    shade,zslice));
          }  // for-select_count
        }  // for-ix
      }  // for-iy
    }  // for-iz
  }
  return display_list.GetSize();
#undef MEMBERNAME
}

template <typename T>
void Vf_GeneralMesh<T>::SetStepHints(const Nb_Vec3<T>& _step)
{
  Nb_Vec3<T> test;
  test=_step;

  // Some parts of the code behave poorly if some component of
  // step_hints is negative.  So protect against that.
  T a,b,c,t;
  a=test.x; b=test.y; c=test.z;
  if(a<b) { t=a; a=b; b=t; } // Sort, a biggest to c smallest
  if(b<c) { t=b; b=c; c=t; }
  if(a<b) { t=a; a=b; b=t; }
  if(a<=0.) return; // Reject step request
  if(c<=0.) {
    T minval=a;
    if(b>0.) minval=b;
    if(test.x<=0.) test.x=minval;
    if(test.y<=0.) test.y=minval;
    if(test.z<=0.) test.z=minval;
  }

  step_hints=test;
  UpdateRange();
}

template <typename T>
void Vf_GeneralMesh<T>::SetApproximateStepHints()
{ // We should have a sophisticated algorithm here that computes
  // and returns the average nearest neighbor distance, but for
  // now we'll just calculate some "average" cell dimensions.
  // (Side note: There might be a way to do this by sorting e.g.
  // all the x-coords and look for steps in the histogram.)
  // NOTE: This functions overwrites any pre-existing value in
  //       member variable step_hints, which may override a file
  //       specified value.  A client may want to check to see
  //       if step_hints.x==0 before calling this routine.
#define MEMBERNAME "SetApproximateStepHints"
  step_hints.Set(1.,1.,1.);
  OC_INDEX point_count=GetSize();
  if(point_count<2) return;  // Meaningless case

  T dx=data_range.GetWidth();
  T dy=data_range.GetHeight();
  T dz=data_range.GetDepth();

  int dim_count=0;
  if(dx>0) dim_count++;
  if(dy>0) dim_count++;
  if(dz>0) dim_count++;
  if(dim_count==0.0) return; // Meaningless case

  // "Cells" here really mean "cells" for display purposes, which are
  // centered about the sample nodes.  If the cells are assumed to
  // be cubes, then the edge length e is a root of
  //     dx.dy.dz + (dx.dy+dx.dz+dy.dz)*e + (dx+dy+dz)*e^2 - (n-1)*e^3
  // where n is the number of cells (i.e., point_count).

  T e = 1.0;
  if(dim_count==1) {
    // In this case the cubic above reduces to linear
    e = (dx+dy+dz)/(point_count-1);
  }
  else if(dim_count==2) {
    // In this case the cubic reduces to quadratic
    T a = static_cast<T>(point_count-1);
    T b = dx+dy+dz;
    T c = dx*dy+dx*dz+dy*dz;
    e = (b + sqrt(b*b+4*a*c))/(2*a);
  } else {
    // General cubic case.  Rather than solving exactly what is after
    // all probably only a crude approximation (in general, the cells
    // aren't cubes), just take a decent first guess,
    //            (dx.dy.dz/(n-1))^(1/3)
    // which is an underestimate, and apply a couple Newton steps.
    T d = dx*dy*dz;
    T c = dx*dy+dx*dz+dy*dz;
    T b = dx+dy+dz;
    T a = static_cast<T>(1 - point_count);

    T emin = pow(fabs(d/a),
                      static_cast<T>(1.)/static_cast<T>(3.));
    T emax = 2*emin; // Don't increase estimate by more than 100%
    e=emin;
    T y = ((a*e+b)*e+c)*e+d;
    T slope = (3*a*e+2*b)*e+c;  // Slope should e negative
    if(e*slope-y<=emax*slope) e  = emax;
    else                      e += -y/slope;
    y = ((a*e+b)*e+c)*e+d;
    slope = (3*a*e+2*b)*e+c;
    if(y<0 && slope<0) {
      // Overstepped.  This is the expected case given the curvature
      // of the cubic.
      if(e*slope-y>=emin*slope) e = emin;
      else                      e += -y/slope;
    } else if(y>0 && slope<0) {
      // Understepped
      if(e*slope-y<=emax*slope) e = emax;
      else                      e += -y/slope;
    }
    // NOTE: Because of the curvature of the cubic, this last e is
    // expected to still overshoot, i.e., y<0.  I'm not certain if this
    // is a good thing, or a bad thing.  If one prefers to undershoot,
    // one can replace the last Newton step with a secant fit, or
    // perhaps do a quadratic estimate instead of Newton's method.
  }

  step_hints.x=step_hints.y=step_hints.z=e;
  UpdateRange();
  return;
#undef MEMBERNAME
}

template <typename T>
void Vf_GeneralMesh<T>::SetBoundaryList
(const Nb_List< Nb_Vec3<T> >
 &boundary_list)
{
#define MEMBERNAME "SetBoundaryList"
  boundary_from_data=0;
  boundary=boundary_list;
  boundary_range.Reset();
  for(Nb_Vec3<T> *vp=boundary.GetFirst();vp!=NULL;
      vp=boundary.GetNext()) {
    boundary_range.ExpandWith(*vp);
  }
  UpdateRange();
#undef MEMBERNAME
}

template <typename T>
void Vf_GeneralMesh<T>::SetBoundaryList() {
  boundary_from_data=1;   // When boundary is generated from data,
  boundary.Clear();       // both boundary and boundary_range are
  boundary_range.Reset(); // generated as needed so that they will
  /// be up to date with data_range.
  UpdateRange();
}

template <typename T>
Nb_Vec3<T> Vf_GeneralMesh<T>::GetApproximateCellDimensions() const
{ // NOTE: This function is "conceptually const" as opposed to
  //  "bitwise const"; cf. p76-78 of Meyer's book, "Effective C++."
  //  As a result, we need to do some ugly un-const casting.
  //  This is dangerous, since it looses compiler checks against
  //  changes to ::SetApproximateStepHints that may destroy
  //  conceptual const-ness of this function.
#define MEMBERNAME "GetApproximateCellDimensions"
  Vf_GeneralMesh * const localThis = const_cast<Vf_GeneralMesh *>(this);
  if(step_hints.x==0) localThis->SetApproximateStepHints();
  if(step_hints.x==0) return Nb_Vec3<T>(1.,1.,1.);  // Nonsense case
  Nb_Vec3<T> temp;
  Convert(step_hints,temp);
  return temp;
#undef MEMBERNAME
}

// Vf_GeneralMesh specific functions
template <typename T>
void Vf_GeneralMesh<T>::ResetMesh()
{
#define MEMBERNAME "ResetMesh"
  boxes.ClearList();
  data_range.Reset();
  boundary.Clear();
  boundary_range.Reset();
  boundary_from_data=1;
  step_hints.Set(0.,0.,0.);
#undef MEMBERNAME
}

template <typename T>
void Vf_GeneralMesh<T>::ResetMesh(const char* newFilename)
{
#define MEMBERNAME "ResetMesh(const char*)"
  SetFilename(newFilename);
  ResetMesh();
#undef MEMBERNAME
}

template <typename T>
void Vf_GeneralMesh<T>::ResetMesh(const char* newFilename,
                                  const char* newTitle,
                                  const char* newDescription)
{
#define MEMBERNAME "ResetMesh(const char*,const char*)"
  SetTitle(newTitle);
  SetDescription(newDescription);
  ResetMesh(newFilename);
#undef MEMBERNAME
}

template <typename T>
void Vf_GeneralMesh<T>::AddPoint(const std::vector<T>& locval)
{
#define MEMBERNAME "AddPoint"
  assert(locval.size()>3);
  boxes.AddPoint(locval);
  Nb_Vec3<T> loc{locval[0],locval[1],locval[2]};
  data_range.ExpandWith(loc);
  range.ExpandWith(loc);
#undef MEMBERNAME
}


template <typename T>
void Vf_GeneralMesh<T>::SortPoints()
{
#define MEMBERNAME "SortPoints"
  // Guess at cell dimensions, if necessary
  if(step_hints.x==0) SetApproximateStepHints();

  // Make BoxList boxes bounding box big enough so that
  // refinement boxes will include all sampling points
  // we may ask of it.
  UpdateRange(); // Safety
  Nb_BoundingBox<T> tmp_range;
  GetRange(tmp_range);
  if(!tmp_range.IsEmpty()) {
    // NB: A box is empty iff bbmax is strictly smaller than bbmin for
    // at least one component. In particular, a box can have zero volume
    // (bbmin.x == bbmin.x, for example) and is nonetheless not empty.
    Nb_Vec3<T> min,max;
    tmp_range.GetExtremes(min,max);
    boxes.ExpandBoxRegion(min.x,min.y,max.x,max.y);
  }
  boxes.InflateBoxRegion(1.2,1.2);   // Add a 10% margin on all sides

  // OK, now do refinement
  // boxes.Refine(6);
  boxes.Refine(1024,2.,15.);

#ifndef NDEBUG
  ClassDebugMessage(STDDOC,"Mesh refinement stats:\n"
          "  Number of subboxes: %" OC_INDEX_MOD "d\n"
          "  Average number of points per box: %.2f\n"
          "  Average box list length:  %.2f\n",
          boxes.GetBoxCount(),boxes.GetAveInCount(),boxes.GetAveListCount());
#endif
#undef MEMBERNAME
}

template <typename T>
bool Vf_GeneralMesh<T>::GetFirstPt
(std::unique_ptr<Vf_Mesh_Index>& key_export,
 Nb_LocatedVector<T> &lv) const
{
  key_export = std::make_unique<Vf_GeneralMesh_Index>();
  return boxes.GetPoint(0,lv);
}

template <typename T>
bool Vf_GeneralMesh<T>::GetNextPt
(std::unique_ptr<Vf_Mesh_Index>& key_import,
 Nb_LocatedVector<T> &lv) const
{
  Vf_GeneralMesh_Index *key
    = dynamic_cast<Vf_GeneralMesh_Index *>(key_import.get());
  assert(key != nullptr);
  return boxes.GetPoint(++(key->index),lv);
}

template <typename T>
bool Vf_GeneralMesh<T>::GetFirstPt
(std::unique_ptr<Vf_Mesh_Index>& key_export,
 Nb_Vec3<T>& location,
 std::vector<T> &value) const
{
  key_export = std::make_unique<Vf_GeneralMesh_Index>();
  return boxes.GetPoint(0,location,value);
}

template <typename T>
bool Vf_GeneralMesh<T>::GetNextPt
(std::unique_ptr<Vf_Mesh_Index>& key_import,
 Nb_Vec3<T> &location,
 std::vector<T> &value) const
{
  Vf_GeneralMesh_Index *key
    = dynamic_cast<Vf_GeneralMesh_Index *>(key_import.get());
  assert(key != nullptr);
  return boxes.GetPoint(++(key->index),location,value);
}

template <typename T>
OC_BOOL Vf_GeneralMesh<T>::SetNodeValue
(const Vf_Mesh_Index* key_import,
 const Nb_Vec3<T>& value)
{ // For use by generic Vf_Mesh code for manipulation of
  // mesh node values (as opposed to node locations).
  // Returns 0 on success, 1 if the index is invalid
  // or out-of-bounds.
  const Vf_GeneralMesh_Index *key
    = dynamic_cast<const Vf_GeneralMesh_Index *>(key_import);
  assert(key != nullptr);
  return boxes.SetPointValue(key->index,value);
}

template <typename T>
OC_BOOL Vf_GeneralMesh<T>::SetNodeValue(const Vf_Mesh_Index* key_import,
                                          const std::vector<T>& value)
{ // For use by generic Vf_Mesh code for manipulation of
  // mesh node values (as opposed to node locations).
  // Returns 0 on success, 1 if the index is invalid
  // or out-of-bounds.
  const Vf_GeneralMesh_Index *key
    = dynamic_cast<const Vf_GeneralMesh_Index *>(key_import);
  assert(key != nullptr);
  return boxes.SetPointValue(key->index,value);
}

// ################ WIP : NB: THE GridVec version of Copy constructor with transform is also WIP

// Copy constructor with transform
template <typename T>
Vf_GeneralMesh<T>::Vf_GeneralMesh
(const Vf_Mesh<T>& import_mesh,
 T subsample,
 const char* flipstr,
 Nb_BoundingBox<T>& clipbox,
 OC_BOOL cliprange)
  : Vf_Mesh<T>(import_mesh), boxes(ValDim)
{
#define MEMBERNAME "Constructor_copy_with_transform"

  // Parameter value check
  if(subsample!=0.0 && subsample != 1.0) {
    OC_THROW(Oc_Exception(__FILE__,__LINE__,
                          "Vf_GeneralMesh","Vf_GeneralMesh",
                          VF_MESH_ERRBUFSIZE+200,
                          "Requested subsample value (%g) not supported; "
                          "subsampling not supported for this mesh type. "
                          "subsample must be 0 or 1",subsample));
  }

  // Interpret flipstr.  The transform procedure is to read data one
  // point at a time from import_mesh into source_pt, copy from
  // source_pt to target_pt through pointers lx, ly, lz, vx, vy, vz with
  // sign multipliers xsign, ysign, zsign on the first, second and third
  // components of source_pt, respectively.  For example, if the flipstr
  // is -z:y:x, then lx will point to target_pt.location.z and xsign
  // will be -1, so *lx = xsign*source_pt.location.x is actually
  //        target_pt.location.z = -1 * source_pt.location.x
  // as desired.
  const char* parsestr=" \t\n:";
  Nb_LocatedVector<T> source_pt, target_pt;
  int xsign=0,ysign=0,zsign=0;
  T *lx=NULL,*ly=NULL,*lz=NULL,*vx=NULL,*vy=NULL,*vz=NULL;
  std::vector<char> flipbuf(flipstr,flipstr + strlen(flipstr) + 1);
  char* nexttoken=flipbuf.data();
  // Component 1
  char *token = Nb_StrSep(&nexttoken,parsestr);
  OC_INDEX len=0;
  if(token==NULL || (len=static_cast<OC_INDEX>(strlen(token)))<1 || len>2
     || (token[len-1]!='x' && token[len-1]!='y' && token[len-1]!='z')
     || (len==2 && token[0]!='-' && token[0]!='+')) {
    NonFatalError(STDDOC,"Invalid transform flip string: %.200s",flipstr);
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_Vf_GeneralMesh",
                          "Vf_GeneralMesh",VF_MESH_ERRBUFSIZE+200,
                          "Invalid transform flip string: %.200s",flipstr));
  }
  xsign=1; if(len==2 && token[0]=='-') xsign=-1;
  if(token[len-1]=='x') {
    lx = &target_pt.location.x;
    vx = &target_pt.value.x;
  } else if(token[len-1]=='y') {
    lx = &target_pt.location.y;
    vx = &target_pt.value.y;
  } else if(token[len-1]=='z') {
    lx = &target_pt.location.z;
    vx = &target_pt.value.z;
  }
  // Component 2
  token = Nb_StrSep(&nexttoken,parsestr);
  if(token==NULL || (len=static_cast<OC_INDEX>(strlen(token)))<1 || len>2
     || (token[len-1]!='x' && token[len-1]!='y' && token[len-1]!='z')
     || (len==2 && token[0]!='-' && token[0]!='+')) {
    NonFatalError(STDDOC,"Invalid transform flip string: %.200s",flipstr);
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_Vf_GeneralMesh",
                          "Vf_GeneralMesh",VF_MESH_ERRBUFSIZE+200,
                          "Invalid transform flip string: %.200s",flipstr));
  }
  ysign=1; if(len==2 && token[0]=='-') ysign=-1;
  if(token[len-1]=='x') {
    ly = &target_pt.location.x;
    vy = &target_pt.value.x;
  } else if(token[len-1]=='y') {
    ly = &target_pt.location.y;
    vy = &target_pt.value.y;
  } else if(token[len-1]=='z') {
    ly = &target_pt.location.z;
    vy = &target_pt.value.z;
  }
  // Component 3
  token = Nb_StrSep(&nexttoken,parsestr);
  if(token==NULL || (len=static_cast<OC_INDEX>(strlen(token)))<1 || len>2
     || (token[len-1]!='x' && token[len-1]!='y' && token[len-1]!='z')
     || (len==2 && token[0]!='-' && token[0]!='+')) {
    NonFatalError(STDDOC,"Invalid transform flip string: %.200s",flipstr);
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_Vf_GeneralMesh",
                          "Vf_GeneralMesh",VF_MESH_ERRBUFSIZE+200,
                          "Invalid transform flip string: %.200s",flipstr));
  }
  zsign=1; if(len==2 && token[0]=='-') zsign=-1;
  if(token[len-1]=='x') {
    lz = &target_pt.location.x;
    vz = &target_pt.value.x;
  } else if(token[len-1]=='y') {
    lz = &target_pt.location.y;
    vz = &target_pt.value.y;
  } else if(token[len-1]=='z') {
    lz = &target_pt.location.z;
    vz = &target_pt.value.z;
  }
  if(Nb_StrSep(&nexttoken,parsestr)!=NULL ||
     lx==ly || lx==lz || ly==lz) {
    NonFatalError(STDDOC,"Invalid transform flip string: %.200s",flipstr);
    OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_Vf_GeneralMesh",
                          "Vf_GeneralMesh",VF_MESH_ERRBUFSIZE+200,
                          "Invalid transform flip string: %.200s",flipstr));
  }

  // Copy/setup supplementary data members
  import_mesh.GetDataRange(data_range);
  data_range.IntersectWith(clipbox);
  data_range.GetExtremes(source_pt.location,source_pt.value);
  *lx = xsign*source_pt.location.x;
  *ly = ysign*source_pt.location.y;
  *lz = zsign*source_pt.location.z;
  *vx = xsign*source_pt.value.x;
  *vy = ysign*source_pt.value.y;
  *vz = zsign*source_pt.value.z;
  data_range.SortAndSet(target_pt.location,target_pt.value);

  if(import_mesh.IsBoundaryFromData()) {
    // Boundary is generated as needed from data_range
    boundary_from_data=1;
    boundary.Clear();         // Safety
    boundary_range.Reset();   // Safety
    import_mesh.GetRange(boundary_range);
    if(cliprange) boundary_range.IntersectWith(clipbox);
    if(!boundary_range.IsEmpty()) {
      Nb_Vec3<T> minpt,maxpt;
      boundary_range.GetExtremes(minpt,maxpt);
      *vx = xsign * minpt.x;
      *vy = ysign * minpt.y;
      *vz = zsign * minpt.z;
      minpt = target_pt.value;
      *vx = xsign * maxpt.x;
      *vy = ysign * maxpt.y;
      *vz = zsign * maxpt.z;
      maxpt = target_pt.value;
      boundary_range.SortAndSet(minpt,maxpt);
    }
  } else {
    // Copy and transform boundary from import_mesh.
    boundary_from_data=0;
    Nb_List< Nb_Vec3<T> > tmpbdry;
    import_mesh.GetBoundaryList(tmpbdry);
    const Nb_Vec3<T> *vptr;
    Nb_List_Index< Nb_Vec3<T> > key;
    boundary.Clear();         // Safety
    boundary_range.Reset();   // Safety
    for(vptr=tmpbdry.GetFirst(key);vptr!=NULL;vptr=tmpbdry.GetNext(key)) {
      Nb_Vec3<T> tmpvec = *vptr;
      if(cliprange) clipbox.MoveInto(tmpvec);
      *vx = xsign * tmpvec.x;
      *vy = ysign * tmpvec.y;
      *vz = zsign * tmpvec.z;
      boundary.Append(target_pt.value);
      boundary_range.ExpandWith(target_pt.value);
    }
  }

  // Iterate through entire import mesh, transforming points
  // as we go.
  std::unique_ptr<Vf_Mesh_Index> key;
  if(import_mesh.GetFirstPt(key,source_pt)) {
    do {
      if(clipbox.IsIn(source_pt.location)) {
        *lx = xsign*source_pt.location.x;
        *ly = ysign*source_pt.location.y;
        *lz = zsign*source_pt.location.z;
        *vx = xsign*source_pt.value.x;
        *vy = ysign*source_pt.value.y;
        *vz = zsign*source_pt.value.z;
        AddPoint(std::vector<T>{
            target_pt.location.x,target_pt.location.y,target_pt.location.z,
            target_pt.value.x,target_pt.value.y,target_pt.value.z
          });
      }
    } while(import_mesh.GetNextPt(key,source_pt));
    SortPoints(); // Is this necessary?
  }

  // Setup step hints
  if(strcmp(import_mesh.GetMeshType(),"Vf_GridVec<T>")==0) {
    // Regular rectangular mesh
    Vf_GridVec<T>* mesh_rect=(Vf_GridVec<T>*)(&import_mesh);
    step_hints = mesh_rect->GetGridStep();
    *vx = step_hints.x; *vy = step_hints.y; *vz = step_hints.z;
    step_hints = target_pt.value;
  } else if(strcmp(import_mesh.GetMeshType(),"Vf_GeneralMesh")==0) {
    // Irregular mesh
    Vf_GeneralMesh* mesh_irreg=(Vf_GeneralMesh*)(&import_mesh);
    step_hints = mesh_irreg->GetStepHints();
    *vx = step_hints.x; *vy = step_hints.y; *vz = step_hints.z;
    step_hints = target_pt.value;
  } else {
    // Punt
    SetApproximateStepHints();
  }

  UpdateRange();

#undef MEMBERNAME
}

// Copy-ish constructor with column selection/reorder.
template <typename T>
Vf_GeneralMesh<T>::Vf_GeneralMesh
(const std::vector<int>& pick_columns,
 const Vf_GeneralMesh<T>& import_mesh)
  : Vf_Mesh<T>(pick_columns, // Sets ValDim, labels, and units
               import_mesh),
    boxes(ValDim)
{
#define MEMBERNAME "Constructor_copy_with_column_selection"
  // Note: The parent constructor checks the validity of pick_columns
  //       and sets up ValueLabels and ValueUnits.

  // Copy Vf_GeneralMesh specific structural data
  data_range         = import_mesh.data_range;
  range              = import_mesh.range;
  boundary_from_data = import_mesh.boundary_from_data;
  boundary_range     = import_mesh.boundary_range;
  boundary           = import_mesh.boundary;
  step_hints         = import_mesh.step_hints;

  // Copy selected data
  boxes.ClearList();
  Nb_Vec3<T> location;
  std::vector<T> import_value(import_mesh.ValDim);
  std::vector<T> data(3+ValDim); // Holds location and value
  const OC_INDEX ptcount = import_mesh.boxes.GetSize();
  for(OC_INDEX i=0; i<ptcount; ++i) {
    import_mesh.boxes.GetPoint(i,location,import_value);
    data.clear();
    data.push_back(location.x);
    data.push_back(location.y);
    data.push_back(location.z);
    for(auto col : pick_columns) {
      data.push_back(import_value[col]);
    }
    boxes.AddPoint(data); // NB: Spatial range is same as import_mesh,
    /// so there is no need to expand range or data_range as in
    /// Vf_GeneralMesh<T>::AddPoint()
  }
  SortPoints(); // Initialize boxes control structure
#undef MEMBERNAME
}



// Explicit template instantiations; without these undefined references
// occur at link time.  The alternative is to move all implementation
// into the header file.
template class Vf_Mesh<OC_REAL8>;
template class Vf_GridVec<OC_REAL8>;
template class Vf_GeneralMesh<OC_REAL8>;
