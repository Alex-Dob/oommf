/* FILE: mesh.h                 -*-Mode: c++-*-
 *
 * Abstract mesh class and children
 *
 * Last modified on: $Date: 2016/02/24 20:34:19 $
 * Last modified by: $Author: donahue $
 */

#ifndef _VF_MESH
#define _VF_MESH

#include <algorithm>
#include <memory>
#include <array>

#include "oc.h"
#include "nb.h"

#include "ptsearch.h"

/* End includes */     /* Optional directive to build.tcl */

//////////////////////////////////////////////////////////////////////////
// Extension of LocatedVector class used for display purposes.

namespace Vf {
  struct ShadeVec {
  public:
    ShadeVec() : arr{{0.5,0.5}} {} // 0.5 is neutral value in [0,1]
    ShadeVec(OC_REAL8 a,OC_REAL8 b=0.5) : arr({a,b}) {}
    ShadeVec(const ShadeVec&) = default;
    ~ShadeVec() = default;
    OC_REAL8& operator[](int i) { return arr[i]; }
    OC_REAL8 operator[](int i) const { return arr[i]; }
  private:
    std::array<OC_REAL8,2> arr;
  };

  // Utility function for formatting a vector of character strings, such
  // as from mesh->GetValueUnits() or mesh->GetValueLabels().
  std::string TidyValues(std::vector<std::string> vals);

} // End namespace Vf

template <typename T>
struct Vf_DisplayVector
{
public:
  Nb_Vec3<T> location;
  Nb_Vec3<T> value;
  Vf::ShadeVec shadevec;

  OC_INDEX zslice;
  Vf_DisplayVector() :
    location(0.,0.,0.),value(0.,0.,0.), zslice(0) {}
  Vf_DisplayVector(const Nb_Vec3<T>& location_,
                   const Nb_Vec3<T>& value_,
                   const Vf::ShadeVec& shadevec_,
                   OC_INDEX zslice_)
    : location(location_), value(value_),
      shadevec(shadevec_), zslice(zslice_) {}
  Vf_DisplayVector(const Vf_DisplayVector& other) = default;
  Vf_DisplayVector& operator=(const Vf_DisplayVector& other) = default;
};


//////////////////////////////////////////////////////////////////////////
// Vf_Mesh (abstract) class

class Vf_Mesh_Index
{ // Index class used by Vf_Mesh::GetFirstPt() and ::GetNextPt().
  // Children of Vf_Mesh should define a compatible index class
  // as a child of this class.
public:
  virtual ~Vf_Mesh_Index() {}
};

template <typename T>
class Vf_Mesh
{
protected:
  const size_t ValDim; // Value dimension

private:
  std::string Filename;
  std::string Title;
  std::string Description;
  std::string MeshUnit;  // Measurement unit for grid; e.g., "m"
  std::vector<std::string> ValueUnits; // OVF 2.0 support
  std::vector<std::string> ValueLabels;
  T DisplayValueScale; // Value scaling relative to ValueMultiplier

  Vf_Mesh() = delete;                        // Default constructor
  Vf_Mesh& operator=(const Vf_Mesh &rhs) = delete; // Assignment op

protected:
  void SetFilename(const char* _Filename);
  void SetDescription(const char* _Description);
  void SetMeshUnit(const char* _MeshUnit);

  void SetValueUnits(const std::vector<std::string>& units) {
    if(units.size() != ValDim) {
      std::string errmsg = "Import units vector length ("
        + std::to_string(units.size())
        + ") not equal to value dimension ("
        + std::to_string(ValDim) + ")";
      OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_Mesh<T>","SetValueUnits",
                            errmsg));
    }
    ValueUnits = units;
  }
  void SetValueLabels(const std::vector<std::string>& labels) {
    if(labels.size() != ValDim) {
      std::string errmsg = "Import labels vector length ("
        + std::to_string(labels.size())
        + ") not equal to value dimension ("
        + std::to_string(ValDim) + ")";
      OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_Mesh<T>","SetValueLabels",
                            errmsg));
    }
    ValueLabels = labels;
  }

  T MinMagHint,MaxMagHint;  // Display hint values
  /// for min & max magnitude of all vectors in mesh.
  /// Any vector smaller than MinMagHint is set to 0
  /// length, and any larger than MaxMagHint is
  /// rescaled to have magnitude equal to MaxMagHint.
  /// Action can be effectively disabled by setting
  /// to GetMagValueSpan() results. These values
  /// are guaranteed non-negative (but may be zero!).

  T ValueMultiplier;  // Default value scaling

  // For use by generic Vf_Mesh code for manipulation of
  // mesh node values (as opposed to node locations).
  // Returns 0 on success, 1 if the index is invalid
  // or out-of-bounds. This interface is used, for example,
  // in the generic substract and cross product routines.
  virtual OC_BOOL SetNodeValue(const Vf_Mesh_Index* key,
                               const Nb_Vec3<T>& value) = 0;
  virtual OC_BOOL SetNodeValue(const Vf_Mesh_Index* key,
                               const std::vector<T>& value) = 0;

  void FillDataBoundaryList
  (Nb_List< Nb_Vec3<T> > &boundary_list) const;
  /// Uses GetDataRange to produce a rectangular boundary about the
  /// data.

  // Generic version of GetVecShade that can be used by non-trivial
  // meshes. (This differs from the "default" implementation that
  // simply returns a "non-available" marker.)
  Vf::ShadeVec
  GenericGetVecShade(const char* colorquantity,
                     OC_REAL8 coloroffset,
                     OC_BOOL invert,
                     const Nb_Vec3<T>& v) const;

public:
  const char* GetName() const;
  const char* GetTitle() const;
  const char* GetDescription() const;
  void SetTitle(const char* _Title);
  // NOTE: "Filename", "Title" & "Description" are owned and managed
  // by class Vf_Mesh, and the returned address will become invalid if
  // SetFilename/Title/Descripion is called or if the mesh is
  // destroyed. Calling routines will want to copy the returned
  // string into local memory if it is needed for an extended time.

  const char* GetMeshUnit() const;

  size_t GetValueDimension() const { return ValDim; }
  std::vector<std::string> GetValueUnits()  const { return ValueUnits; }
  std::vector<std::string> GetValueLabels() const { return ValueLabels; }

  T GetValueMultiplier() const { return ValueMultiplier; }
  T GetDisplayValueScale() const { return DisplayValueScale; }
  OC_BOOL SetDisplayValueScale(T newscale) {
    if(newscale<=0.0) return 1;  // Bad value
    DisplayValueScale=newscale;
    return 0;
  }

  // EXPLANATION OF VARIOUS SCALING TERMS
  //  Note: This is an after-the-fact (11-Sept-2002) reconstruction
  // of the original intent, but at least it can hopefully provide
  // a consistent ruleset for future work.
  //
  //  ValueUnit, ValueMultiplier: When the values as stored in
  //        the mesh are multiplied by ValueMultiplier, then
  //        the resulting values are in ValueUnit units. The
  //        ValueMultiplier setting should not be changed except
  //        in association with a corresponding change to the
  //        magnitude of all vectors stored in the mesh.
  //        Incidentally, the file input code in vecfile.cc
  //        typically divides all data vectors on input by
  //        the ValueRangeMaxMag value specified in the file,
  //        and adjusts ValueMultiplier accordingly.
  // DisplayValueScale: This is used *only* by output DisplayList
  //        functions, to scale display output. It is a relative,
  //        non-dimensional quantity.
  //
  // MinMagHint, MaxMagHint: On display output, any magnitude
  //        larger than MaxMagHint is truncated to MaxMagHint,
  //        and any value smaller than MinMagHint is set to 0.
  //
  // Thus, given a vector v in the mesh, the "real" represented
  // vector is ValueMultiplier*v, which is in units ValueUnits
  // (e.g., A/m). For display purposes, this may be additionally
  // scaled by the relative DisplayValueScale, i.e., the conceptual
  // display vector is DisplayValueScale*ValueMultiplier*v. This
  // may be further adjusted by MinMagHint and MaxMagHint, as
  // described above. The MagHint's are also in ValueUnits.
  //    There is then still an additional scaling when the vectors
  // are rendered onto the screen. This is the responsiblity of
  // the rendering code (i.e., Not My Problem).

  OC_BOOL SetMagHints(T minmag,T maxmag) {
    if(maxmag<minmag || minmag<0.) return 0; // Error: Bad input values
    MinMagHint=minmag; MaxMagHint=maxmag;
    return 1;
  }
  void GetMagHints(T& minmag,T& maxmag) const {
    minmag=MinMagHint; maxmag=MaxMagHint;
  }

  void GetValueMagSpan(Nb_Vec3<T>& min_pos,std::vector<T>& min_val,
                       T& min_mag,
                       Nb_Vec3<T>& max_pos,std::vector<T>& max_val,
                       T& max_mag) const;
  void GetValueMagSpan(T &min_mag,T &max_mag) const;
  /// Returns smallest and largest magnitude across all value vectors in
  /// mesh. This does *not* include DisplayValueScale scaling, but does
  /// include ValueMultiplier. The vector version returns the (or, in
  /// case of duplicates, an example of) location and vector values
  /// having the extremal values.

  void GetNonZeroValueMagSpan(Nb_Vec3<T>& min_pos,std::vector<T>& min_val,
                              T& min_mag,
                              Nb_Vec3<T>& max_pos,std::vector<T>& max_val,
                              T& max_mag) const;
  void GetNonZeroValueMagSpan(T &min_mag,T &max_mag) const;
  /// Same as GetValueMagSpan, but excluding zero vectors.

  void GetValueMean(std::vector<T>& meanvalue) const;
  /// Compute vector mean value. Each node is weighted equally. The
  /// value does *not* include DisplayValueScale scaling, but does
  /// include ValueMultiplier.

  T GetValueRMS() const;
  /// Compute the Root mean square (RMS) of the norm of the node
  /// vectors. Each node is weighted equally. The value does *not*
  /// include DisplayValueScale scaling, but does include
  /// ValueMultiplier.

  T GetValueL1() const;
  /// Computes \sum_i (|x_i| + |y_i| + |z_i|)/N, where i=1..N.
  /// Each node is weighted equally. The value does *not* include
  /// DisplayValueScale scaling, but does include ValueMultiplier.

  virtual const char* GetMeshType() const =0;

  virtual void GetRange(Nb_BoundingBox<T> &range) const =0;
  /// Data + boundary range. Tightness not required, but should
  /// be close.

  virtual void GetDataRange(Nb_BoundingBox<T> &range) const =0;
  /// Data range only, no boundary. Tightness not required, but
  /// should be close.

  virtual void GetBoundaryList(Nb_List< Nb_Vec3<T> > &boundary_list) const =0;
  /// Used to draw outline polygon in display. Should probably enclose
  /// all data points.

  virtual OC_BOOL IsBoundaryFromData() const =0; // Should return 0
  /// if boundary was explicitly specified, 1 if it was generated
  /// by the mesh from data.

  virtual Nb_Vec3<T>  GetApproximateCellDimensions() const =0;
  /// This should be an "average" distance between nearest
  /// neighbor points. Used to size arrows in display.

  virtual T GetSubsampleGrit() const =0;
  /// Used to set increment on subsample scale widget in display
  /// control window. Units are RELATIVE to cellsize. For regular
  /// grids it doesn't make sense to sample at a rate smaller than the
  /// grid lattice spacing, so this value should be 1 but for
  /// irregular meshes, a smaller value may make perfect sense.
  /// GetSubsampleGrit() should return a value >0 and <=1.

  virtual OC_INDEX ColorQuantityTypes(Nb_List<Nb_DString> &types) const {
    types.Clear();
    return 0;
  }
  /// List of strings detailing color quantities supported. Return
  /// value is the number of elements in the list. Non-trivial meshes
  /// should support at least "x", "y", "z", "mag", and "none".

  // The next function is an aid for external routines working with
  // transformations and Vf_Mesh::GetDisplayList. Return value is 1
  // if a change occurred, 0 othersize.
  virtual OC_BOOL ColorQuantityTransform
  (const Nb_DString /* flipstr */,
   const Nb_DString& quantity_in,OC_REAL8 coloroffset_in,OC_BOOL invert_in,
   Nb_DString& quantity_out,OC_REAL8& coloroffset_out,
   OC_BOOL& invert_out) const {
    quantity_out=quantity_in;
    coloroffset_out=coloroffset_in;
    invert_out=invert_in;
    return 0;
  }

  virtual
  Vf::ShadeVec
  GetVecShade(const char* /* colorquantity */,
              OC_REAL8 /* coloroffset */,
              OC_BOOL /* invert */,
              const Nb_Vec3<T>& /* v */) const {
    Vf::ShadeVec sv; sv[0]=-1.0;
    return sv;
  }
  /// Given a vector and a plotting quantity, returns the "shade" that vector
  /// would be colored. The return value is between 0. and 1. if the plotting
  /// quantity is computable for a single vector, or -1. if colorquantity is
  /// unrecognized or not computable. This routine is intended to be used for
  /// coloring coordinate axes, and makes sense if colorquantity is "x", "y"
  /// or "z". For a quantity like "div" there is no logical coloring of a
  /// single vector, and so -1. will be returned. "none" should also return
  /// -1.
  /// NOTE: The input vector v is assumed to be pre-scaled, i.e., no
  ///  DisplayValueScale or ValueMultiplier is applied inside this routine.
  ///  MagHints are used, however.
  ///  NB: Unlike GetDisplayList which is required to return a value in [0.,1.]
  /// for each element of the display_list, this routine has the option of
  /// returning -1. The caller can convert -1. to 0.5 if consistency with
  /// GetDisplayList is required.


  /// TODO: Multi-dimensionalize???
  virtual OC_INDEX GetDisplayList
  (T &xstep_request,T &ystep_request,T &zstep_request,
   const Nb_BoundingBox<T> &range,const char* colorquantity,
   OC_REAL8 coloroffset,OC_BOOL invert, OC_BOOL trimtiny,
   Nb_List< Vf_DisplayVector<T> > &display_list) =0;
  ///   Use ?step_request=0 to remove constraint on that axis, e.g., if
  /// xstep_request=ystep_request=zstep_request=0, then this routine places
  /// all points inside "range" into display_list.
  ///   Return value is number of points in display_list. This is conceptually
  /// a const function, but isn't if the underlying representation stores the
  /// mesh values internally in a Nb_List<> structure, and uses the Nb_List<>
  /// iterator to access the elements (the iterator has an internal pointer
  /// that gets incremented with each access). One might want to add a
  /// Nb_List<> "header" copy routine to the Nb_List<> template definition, to
  /// allow for efficient local iterators. Then this function could be made
  /// const.
  ///   Note: All returned elements of display_list have a shade value in
  /// [0.,1.]. If colorquantity is unknown or can't be computed for some
  /// reason, then shade will be set to 0.5.
  ///   Note 2: The value size and shade values are dependent on the
  /// settings of MinMagHints and MaxMagHints. If you want full scale
  /// output without truncation, set the hint values to the output of
  /// GetMagValueSpan().

  virtual void GetZslice(T zlow,T zhigh,
                         OC_INDEX& islicelow,OC_INDEX& islicehigh) =0;
  // Returns the zslice value that would be associated with the
  // import depth 'z' ranging between zlow and zhigh, in a
  // Vf_DisplayVector structure. The exports should be interpreted
  // as including islicelow, and everything above up to but not
  // including islicehigh.

  virtual OC_INDEX GetZsliceCount() =0;
  // Zslice values range from 0 up through GetZsliceCount()-1

  void GetZslice(T zlow,T zhigh,T& zslicelow,T& zslicehigh);
  // Calls (virtual) islice-version of GetZslice, but converts
  // from integer back to mesh coordinates. Useful for emulating
  // slice-based display in non-slice-based code. Note that
  // this function in non-virtual; it is implemented in the base
  // class using other, virtual function calls.

  virtual void GetZsliceParameters(T& zslicebase,T& zstep) =0;

  virtual OC_BOOL FindClosest(const Nb_Vec3<T> &pos,
                              Nb_LocatedVector<T> &lv) =0;
  // Finds closest vector in mesh to location loc;  The return value
  // is non-zero on error, which probably means the point is outside
  // the range of the mesh. NOTE: This routine is likely not optimized
  // for repeated access. For tight, time-critical loops, try to
  // access the underlying mesh using a mesh-specific lower level method.
  // NOTE 2: The return lv.value is the value as stored in the mesh.
  // To get the "true" value in ValueUnit's, multipy by ValueMultiplier.

  // Base constructor
  Vf_Mesh(size_t ValDim_,
          const char* Filename_,
          const char* Title_=nullptr,
          const char* Description_=nullptr,
          const char* MeshUnit_=nullptr)
    : ValDim(ValDim_),
      Filename(Filename_ ? Filename_ : ""),
      Title(Title_ ? Title_ : ""),
      Description(Description_ ? Description_ : ""),
      MeshUnit(MeshUnit_ ? MeshUnit_ : ""),
      ValueUnits(ValDim_,""),
      ValueLabels(ValDim_,""),
      DisplayValueScale(1.0),
      MinMagHint(0.),
      MaxMagHint(0.),
      ValueMultiplier(1.) {}

  // File constructor
  Vf_Mesh(size_t ValDim_,
          const char* Filename_,
          const char* Title_,
          const char* Description_,
          const char* MeshUnit_,
          const std::vector<std::string>& valueunits_,
          const std::vector<std::string>& valuelabels_,
          T valuemultiplier_)
    : ValDim(ValDim_),
      Filename(Filename_ ? Filename_ : ""),
      Title(Title_ ? Title_ : ""),
      Description(Description_ ? Description_ : ""),
      MeshUnit(MeshUnit_ ? MeshUnit_ : ""),
      ValueUnits(valueunits_),
      ValueLabels(valuelabels_),
      DisplayValueScale(1.0),
      MinMagHint(0.),
      MaxMagHint(0.),
      ValueMultiplier(valuemultiplier_) {}

  // Copy constructor
  Vf_Mesh(const Vf_Mesh& other)
    : ValDim(other.ValDim),
      Filename(other.Filename),
      Title(other.Title),
      Description(other.Description),
      MeshUnit(other.MeshUnit),
      ValueUnits(other.ValueUnits),
      ValueLabels(other.ValueLabels),
      DisplayValueScale(other.DisplayValueScale),
      MinMagHint(other.MinMagHint),
      MaxMagHint(other.MaxMagHint),
      ValueMultiplier(other.ValueMultiplier) {}

  // Copy constructor with component select. This
  // sets ValDim to the length of pick_columns
  // and reorders/selects ValueUnits and ValueLabels
  // appropriately. Everything else is copied straight
  // over from Vf_Mesh& other.
  Vf_Mesh(const std::vector<int>& pick_columns, const Vf_Mesh& other)
    : ValDim(pick_columns.size()),
      Filename(other.Filename),
      Title(other.Title),
      Description(other.Description),
      MeshUnit(other.MeshUnit),
      DisplayValueScale(other.DisplayValueScale),
      MinMagHint(other.MinMagHint),
      MaxMagHint(other.MaxMagHint),
      ValueMultiplier(other.ValueMultiplier) {
    // Data imported from OVF 1.x and other non-OVF 2 sources don't
    // have valuelabels, and have a single "valueunit" rather than a
    // "valueunits" list. Paper over these differences as best we can.
    std::vector<std::string> other_units  = other.ValueUnits;
    std::vector<std::string> other_labels = other.ValueLabels;
    if(other_units.size() == 1) {
      const std::string common_unit = other_units[0];
      other_units.resize(other.ValDim,common_unit);
    }
    other_units.resize(other.ValDim,std::string(""));
    other_labels.resize(other.ValDim,std::string(""));
    for(auto col : pick_columns) {
      if(col < 0 || static_cast<size_t>(col) >= other_labels.size()) {
        std::string errmsg = "Component selection request "
          + std::to_string(col)
          + " is outside reference mesh range [0,"
          + std::to_string(other_labels.size()-1)
          + "]";
        OC_THROW(Oc_Exception(__FILE__,__LINE__,"Vf_Mesh<T>",
                              "Copy constructor with component select",
                              errmsg));
      }
      ValueUnits.push_back(other_units[col]);
      ValueLabels.push_back(other_labels[col]);
    }
  }

  virtual OC_INDEX GetSize() const =0;

  virtual ~Vf_Mesh() {}

  // Use these to iterate through entire mesh. The GetFirstPt() routine
  // constructs an appropriate Vf_Mesh_Index pointer, and returns the
  // address in 'key'. Subsequent calls use this key to get the next
  // element from the mesh. The return value of GetFirstPt and GetNextPt
  // is 0 if there are no more elements, 1 othersize. The calling routine
  // is responsible for calling the destructor on 'key' when finished.
  virtual bool
  GetFirstPt(std::unique_ptr<Vf_Mesh_Index>& key,
             Nb_LocatedVector<T>& /* locval */) const {
    key.reset();
    return false;
  }
  virtual bool
  GetNextPt(std::unique_ptr<Vf_Mesh_Index>& key,
            Nb_LocatedVector<T>& /* locval */) const {
    key.reset();
    return false;
  }

  virtual bool
  GetFirstPt(std::unique_ptr<Vf_Mesh_Index>& key,
             Nb_Vec3<T>& /* loc */, std::vector<T>& /* val */) const {
    key.reset();
    return false;
  }
  virtual bool
  GetNextPt(std::unique_ptr<Vf_Mesh_Index>& key,
            Nb_Vec3<T>& /* loc */, std::vector<T>& /* val */) const {
    key.reset();
    return false;
  }

  // Subtracts the values in specified mesh from *this. Returns 0 on
  // success. Returns 1 if meshes aren't compatible.
  virtual OC_BOOL SubtractMesh(const Vf_Mesh& other);

  // Computes *this x other -> *this, where 'x' is the pointwise vector
  // (cross) product. Returns 0 on success. Returns 1 if meshes aren't
  // compatible. If the value dimension != 3 for either *this or other,
  // then truncates or zero pads as necessary to create 3-vectors,
  // computes the cross product, and stores the smaller of 3 or *this
  // value dimension in *this.
  // NB: The meshes must have the same length, but the node locations
  //     are otherwise ignored.
  virtual OC_BOOL CrossProductMesh(const Vf_Mesh& other);

};

//////////////////////////////////////////////////////////////////////////
// Empty mesh
template <typename T>
class Vf_EmptyMesh:public Vf_Mesh<T>
{
private:
  Nb_BoundingBox<T> empty_range;
  Nb_List< Nb_Vec3<T> > empty_boundary_list;

  // The following functions are left undefined on purpose
  Vf_EmptyMesh& operator=(const Vf_EmptyMesh &rhs) = delete; // Assignment op
  Vf_EmptyMesh(const Vf_EmptyMesh&) = delete;             // Copy constructor

protected:
  // For use by generic Vf_Mesh code for manipulation of
  // mesh node values (as opposed to node locations).
  // Returns 0 on success, 1 if the index is invalid
  // or out-of-bounds.
  virtual OC_BOOL SetNodeValue(const Vf_Mesh_Index*,
                               const Nb_Vec3<T>&) {
    return 1; // All indexes are out-of-bounds
  }
  virtual OC_BOOL SetNodeValue(const Vf_Mesh_Index*,
                               const std::vector<T>&) {
    return 1; // All indexes are out-of-bounds
  }

public:
  virtual const char* GetMeshType() const { return "Vf_EmptyMesh"; }

  Vf_EmptyMesh():Vf_Mesh<T>(0,"<empty>") {}

  void GetRange(Nb_BoundingBox<T> &range) const {
    range=empty_range;
  }
  void GetDataRange(Nb_BoundingBox<T> &range) const {
    range=empty_range;
  }
  void
  GetBoundaryList(Nb_List< Nb_Vec3<T> > &boundary_list) const {
    boundary_list=empty_boundary_list;
  }

  OC_BOOL IsBoundaryFromData() const { return 0; }

  Nb_Vec3<T>  GetApproximateCellDimensions() const {
    return Nb_Vec3<T>(1,1,1);
  }
  T GetSubsampleGrit() const { return 1; }
  OC_INDEX GetDisplayList(T &,T &,T &,
                       const Nb_BoundingBox<T>&,
                       const char *,T,OC_BOOL,OC_BOOL,
                       Nb_List< Vf_DisplayVector<T> > &display_list) {
    display_list.Clear();
    return 0;
  }

  virtual void GetZslice(T /* zlow */,T /* zhigh */,
                         OC_INDEX& islicelow,OC_INDEX& islicehigh)
  { islicelow=0; islicehigh=1; }

  virtual OC_INDEX GetZsliceCount() { return 1; }

  virtual void GetZsliceParameters(T& zslicebase,T& zstep) {
    zslicebase=0.0; zstep=1.0;
  }

  virtual OC_BOOL FindClosest(const Nb_Vec3<T> &,
                              Nb_LocatedVector<T> &) {
    return 1;  // Not supported.
  }
  virtual OC_INDEX GetSize() const { return 0; }
};

//////////////////////////////////////////////////////////////////////////
// Regular 3D grid
class Vf_OvfFileInput; // Forward reference

class Vf_GridVec_Index:public Vf_Mesh_Index
{
public:
  OC_INDEX i,j,k;
  Vf_GridVec_Index() : i(0),j(0),k(0) {}
};

template <typename T>
class Vf_GridVec : public Vf_Mesh<T>
{ // NOTE: dim1,dim2,dim3 of grid should be thought of in the order
  // z,y,x (or k,j,i), because in applications typically z-dim (k)
  // will be smallest, x-dim (i) will be largest, so the data is
  // stored arr[k][j][i]. This is why we overload the () operator
  // to map (i,j,k) -> [k][j][i].
  //   IN PARTICULAR, efficient loops will increment the innermost loop
  // on i. SO, KEEP THIS STRAIGHT: (i,j,k) coming in to member functions
  // should access grid[k][j][i], or (better) use GridVec(i,j,k).

  // Allow Vf_OvfFileInput::NewMesh direct access to grid
  friend  Vf_OvfFileInput;

private:
  static const ClassDoc class_doc;

  //////////////////////////////////////////////////////////////////////
  ////////////// GridVal support code //////////////////////////////////

  // GridVal is a wrapper around std::vector<T> supporting elementwise
  // arithmetic operations.

  struct ConstGridValRef {
    ConstGridValRef() = delete;
    ConstGridValRef(size_t dim_,const T* arr_) : dim(dim_), arr(arr_) {}
    const size_t dim;
    const T* arr;
    const T& operator[](size_t i) const {
      assert(i<dim);
      return arr[i];
    }
  };

  struct GridValRef {
    GridValRef() = delete;
    GridValRef(size_t dim_,T* arr_) : dim(dim_), arr(arr_) {}
    GridValRef(const GridValRef& other) = delete;
    const size_t dim;
    T* arr;
    T& operator[](size_t i) {
      assert(i<dim);
      return arr[i];
    }
    T operator[](size_t i) const {
      assert(i<dim);
      return arr[i];
    }
    GridValRef& operator=(const GridValRef& rhs) = delete;
    GridValRef& operator=(const ConstGridValRef& rhs) = delete;
    void Set(const ConstGridValRef& rhs) {
      assert(dim == rhs.dim);
      if(arr != rhs.arr) {
        for(size_t i=0;i<dim;++i) arr[i] = rhs.arr[i];
      }
    }
  };

  struct GridVal {
  public:
    std::vector<T> arr;
    GridVal() = delete;
    GridVal(size_t dim_) : arr(dim_) {}
    GridVal(size_t dim_,T val_) : arr(dim_,val_) {}
    /// NB: Setting val_ to "0" is ambiguous because "0" could refer to
    /// a nullptr, in which case GridVal(size_t,T*) would be called
    /// instead of GridVal(size_t,T). One workaround is to use "0.0"
    /// instead of "0".
    GridVal(size_t dim_,const T* arr_) {
      arr.reserve(dim_);
      for(size_t i=0;i<dim_;++i) arr.push_back(arr_[i]);
    }
    GridVal(const GridValRef& rhs) {
      arr.reserve(rhs.dim);
      for(size_t i=0;i<rhs.dim;++i) arr.push_back(rhs.arr[i]);
    }
    GridVal(const ConstGridValRef& rhs) {
      arr.reserve(rhs.dim);
      for(size_t i=0;i<rhs.dim;++i) arr.push_back(rhs.arr[i]);
    }

    explicit operator ConstGridValRef() const {
      return ConstGridValRef(arr.size(),arr.data());
    }
    /// There is probably no need for a potentially dangerous non-const
    /// GridValRef cast, right? In particular, we generally wouldn't
    /// want to write into a temporary value.

    T& operator[](size_t i) {
      // Note: Import "i" is on the dimension axis, and so
      // should not be large.
      assert(i<arr.size());
      return arr[i];
    }
    T operator[](size_t i) const {
      // Note: Import "i" is on the dimension axis, and so
      // should not be large.
      assert(i<arr.size());
      return arr[i];
    }

    GridVal& operator=(const ConstGridValRef& rhs) {
      assert(arr.size() == rhs.dim);
      for(size_t i=0;i<rhs.dim;++i) arr[i] = rhs.arr[i];
      return *this;
    }
    GridVal& operator=(const GridValRef& rhs) {
      assert(arr.size() == rhs.dim);
      for(size_t i=0;i<rhs.dim;++i) arr[i] = rhs.arr[i];
      return *this;
    }

    GridVal& operator+=(const GridVal& other) {
      if(arr.size() != other.arr.size()) { throw("Incompatible GridVal+="); }
      for(size_t i=0;i<arr.size();++i) arr[i] += other.arr[i];
        return *this;

    }
    GridVal& operator-=(const GridVal& other) {
      if(arr.size() != other.arr.size()) { throw("Incompatible GridVal-="); }
      for(size_t i=0;i<arr.size();++i) arr[i] -= other.arr[i];
        return *this;

    }
    GridVal& operator*=(const GridVal& other) {
      if(arr.size() != other.arr.size()) { throw("Incompatible GridVal*="); }
      for(size_t i=0;i<arr.size();++i) arr[i] *= other.arr[i];
      return *this;
    }
    GridVal& operator*=(T scale) {
      for(size_t i=0;i<arr.size();++i) arr[i] *= scale;
      return *this;
    }

    GridVal operator+(const GridVal& rhs)  {
      if(arr.size() != rhs.arr.size()) { throw("Incompatible GridVal+"); }
      GridVal result(*this);
      return result += rhs;
    }
    GridVal operator-(const GridVal& rhs)  {
      if(arr.size() != rhs.arr.size()) { throw("Incompatible GridVal-"); }
      GridVal result(*this);
      return result -= rhs;
    }
    GridVal operator*(const GridVal& rhs)  {
      if(arr.size() != rhs.arr.size()) { throw("Incompatible GridVal*"); }
      GridVal result(*this);
      return result *= rhs;
    }
    GridVal operator*(T scale)  {
      GridVal result(*this);
      return result *= scale;
    }

    // Two argument operator functions must global. Declaring a function
    // 'friend' makes it global.
    friend GridVal operator*
    (T scale,const  GridVal& rhs) {
      GridVal result(rhs);
      return result *= scale;
    }
  };

  ////////////// GridVal support code //////////////////////////////////
  //////////////////////////////////////////////////////////////////////

  using GridSpatialDims = std::array<OC_INDEX,3>;

  OC_INDEX grid_dimx,grid_dimy,grid_dimz;
  std::vector<T> grid;
  void SetDimens(OC_INDEX newi,OC_INDEX newj,OC_INDEX newk) {
    grid_dimx = newi;  grid_dimy = newj;  grid_dimz = newk;
    grid.resize(grid_dimz*grid_dimy*grid_dimx*ValDim);
  }
  GridSpatialDims GetSpatialDimensions() const {
    return GridSpatialDims{grid_dimx,grid_dimy,grid_dimz};
  }

  // Several grubby, low-level access routines for class-internal
  // use only.
  inline OC_INDEX Offset(OC_INDEX i,OC_INDEX j,OC_INDEX k) const {
    return ((k*grid_dimy+j)*grid_dimx+i)*ValDim;
  }
  inline OC_INDEX Offset(GridSpatialDims dims,
                         OC_INDEX i,OC_INDEX j,OC_INDEX k) const {
    return ((k*dims[1]+j)*dims[0]+i)*ValDim;
  }
  inline ConstGridValRef GetVal(const std::vector<T>& some_grid,
                                GridSpatialDims grid_dims,
                                OC_INDEX i,OC_INDEX j,OC_INDEX k) {
    return ConstGridValRef(ValDim,&(some_grid[Offset(grid_dims,i,j,k)]));
  }

  // TODO: Replace Nb_Vec3<T> with std::array<T,3>?
  //       Replace Nb_List<Nb_Vec3<T>> with std::vector<std::array<T,3>>?

  Nb_BoundingBox<T> range; // Spatial range of data + boundary
  Nb_BoundingBox<T> data_range; // Spatial range of data alone
  Nb_List< Nb_Vec3<T> > boundary;
  OC_BOOL boundary_from_data; // If false, the "boundary" came as input,
  /// either from the input file specifying the vector field, or else
  /// from another grid via the copy constructor. If true, then
  /// the boundary was generated by this current instance based on
  /// the range data.
  Nb_Vec3<T> coords_base,coords_step;
  Nb_Vec3<T>
  NodalToProblemCoords(Nb_Vec3<T> const &w_nodal) const;
  Nb_Vec3<T>
  ProblemToNodalCoords(Nb_Vec3<T> const &v_problem) const;
  /// The conversion from nodes to problem coordinates is
  ///    (i,j,k) -> base+(i*step.x,j*step.y,k*step.z).
  /// NOTE 1: The grid vector access functions, e.g., operator(), access
  ///   via the integral "nodal" coordinates, *not* in terms of the
  ///   (real valued) problem coordinates.
  /// NOTE 2: The values in coords_step are guaranteed to be !=0,
  ///   but may be negative!  However, GetStdStep() (below), returns
  ///   a value >0.
  /// NOTE 3: The coords conversion routines don't preserve order
  ///   if step.? is negative, e.g., say (min.x,min.y) < (max.x,max.y)
  ///   going in, but step.x is negative. Then after conversion,
  ///   min.y~ will still be < max.y~, but now min.x~>max.x~.

  T GetStdStep() const;

  // Assignment is undefined on purpose
  Vf_GridVec<T>& operator=(const Vf_GridVec<T>& rhs)=delete;

  void Set(OC_INDEX i,OC_INDEX j,OC_INDEX k,const ConstGridValRef& rhs) {
    GridValRef dummy(ValDim,&(grid[Offset(i,j,k)]));
    /// Reference into grid of length ValDim
    dummy.Set(rhs);
  }
  inline const ConstGridValRef
  operator()(OC_INDEX i,OC_INDEX j,OC_INDEX k) const {
    return ConstGridValRef(ValDim,&(grid[Offset(i,j,k)]));
  }

  void SetNodeValue(OC_INDEX i,OC_INDEX j,OC_INDEX k,
                    const std::vector<T>& value) {
    // Copies from import value to grid. This is a private
    // function, so only class members and friends have
    // access --- BE CAREFUL that import value has the
    // proper size!
    assert(value.size() == ValDim);
    const OC_INDEX base_offset = Offset(i,j,k);
    for(size_t m=0; m<ValDim; ++m) {
      grid[base_offset + m] = value[m];
    }
  }

protected:
  // For use by generic Vf_Mesh code for manipulation of
  // mesh node values (as opposed to node locations).
  // Returns 0 on success, 1 if the index is invalid
  // or out-of-bounds.
  virtual OC_BOOL SetNodeValue(const Vf_Mesh_Index* key,
                               const Nb_Vec3<T>& value);
  virtual OC_BOOL SetNodeValue(const Vf_Mesh_Index* key,
                               const std::vector<T>& value);

  // Templated child classes don't look into parent classes to resolve
  // unqualified lookups. So if a child B wants access to a member foo
  // (variable or function) in its parent A, it needs to use one of
  //
  //    A<T>::foo
  //       B::foo
  //    this->foo
  //
  // The first disables virtual dispatch, so don't use for virtual
  // functions. AFAICT the third "this->foo" option is the recommended
  // solution. A fourth option, used here, is to bring the parent member
  // into scope via a "using" statement. NB --- the "using" statement
  // needs to be at class scope, not buried inside a child member
  // function.
  using Vf_Mesh<T>::FillDataBoundaryList;
  using Vf_Mesh<T>::GenericGetVecShade;
  using Vf_Mesh<T>::GetDisplayValueScale;
  using Vf_Mesh<T>::GetMagHints;
  using Vf_Mesh<T>::MaxMagHint;
  using Vf_Mesh<T>::MinMagHint;
  using Vf_Mesh<T>::SetDescription;
  using Vf_Mesh<T>::SetDisplayValueScale;
  using Vf_Mesh<T>::SetFilename;
  using Vf_Mesh<T>::SetMeshUnit;
  using Vf_Mesh<T>::SetTitle;
  using Vf_Mesh<T>::SetValueUnits;
  using Vf_Mesh<T>::SetValueLabels;
  using Vf_Mesh<T>::ValueMultiplier;
  using Vf_Mesh<T>::ValDim;

public:
  void GetSpatialDimensions
  (OC_INDEX &isize,OC_INDEX &jsize,OC_INDEX &ksize) const {
    isize = grid_dimx;  jsize = grid_dimy;  ksize = grid_dimz;
  }
  virtual OC_INDEX GetSize() const { return grid_dimz*grid_dimy*grid_dimx; }

  // Default (empty) constructor not supported because ValDim
  // must be declared at intialization.
  Vf_GridVec() = delete;

  // Minimalist constructor, specifying ValDim_ only. Provided for
  // convenience for mesh arrays. The usual follow-on is a call to one
  // of the "Copy" routines.
  Vf_GridVec(size_t ValDim_)
    : Vf_Mesh<T>(ValDim_,"Vf_GridVec"),
      grid_dimx(0), grid_dimy(0), grid_dimz(0),
      boundary_from_data(0) {}

  // The following constructor should be called from file input functions.
  Vf_GridVec(size_t ValDim_,
             const char *filename,const char *title,const char *desc,
             const char *meshunit,
             const std::vector<std::string>& valueunits,
             const std::vector<std::string>& valuelabels,
             T valuemultiplier,
             OC_INDEX newi,OC_INDEX newj,OC_INDEX newk,
             const Nb_Vec3<T> &basept,
             const Nb_Vec3<T> &gridstep,
             const Nb_BoundingBox<T> &newdatarange,
             const Nb_BoundingBox<T> &newrange,
             const Nb_List< Nb_Vec3<T> > *newboundary);
  /// Note: If newboundary==NULL, then default rectangular boundary is
  /// constructed based on range data.

  Nb_Vec3<T> GetBasePoint() const { return coords_base; }
  Nb_Vec3<T> GetGridStep()  const { return coords_step; }

  virtual const char* GetMeshType() const { return class_doc.classname; }

  Vf_GridVec(const Vf_GridVec<T> &import_mesh)
    : Vf_Mesh<T>(import_mesh) {
    // Copy constructor
    grid = import_mesh.grid;
    data_range=import_mesh.data_range;
    range=import_mesh.range;
    boundary=import_mesh.boundary;
    coords_base=import_mesh.coords_base;
    coords_step=import_mesh.coords_step;
  }

  // Copy constructor with transform.
  // NOTE: At present, only integer values for "subsample" are
  // supported.
  Vf_GridVec(const Vf_GridVec<T>& import_mesh,
             T subsample,const char* flipstr,
             Nb_BoundingBox<T>& clipbox,
             OC_BOOL cliprange);

  // Copy constructor with periodic translation.
  Vf_GridVec(const Vf_GridVec<T>& import_mesh,
             OC_INDEX ioff,OC_INDEX joff,OC_INDEX koff);

  // Copy-ish constructor with column selection/reorder.
  Vf_GridVec(const std::vector<int>& pick_columns,
             const Vf_GridVec<T>& import_mesh);

  // Copy with resampling from another mesh. The new mesh has extent
  // described by import newrange. The number of cells along the x, y,
  // and z axes are icount, jcount, and kcount, respectively. The method
  // order specifies the interpolation method; it should be either 0
  // (nearest), 1 (trilinear) or 3 (tricubic).  Note: This routine
  // supports import_mesh == *this.
  void ResampleCopy(const Vf_GridVec<T>& import_mesh,
                    const Nb_BoundingBox<T> &newrange,
                    OC_INDEX icount,OC_INDEX jcount,OC_INDEX kcount,
                    int method_order);

  // ResampleCopyAverage is similar to ResampleCopy, except rather than
  // resampling through samples on a fit curve, instead each resampled
  // value is the average value from the cells in source mesh lying in
  // the footprint of the resample cell.
  // Note: This routine supports import_mesh == *this.
  void ResampleCopyAverage(const Vf_GridVec<T>& import_mesh,
                    const Nb_BoundingBox<T> &newrange,
                    OC_INDEX icount,OC_INDEX jcount,OC_INDEX kcount);

  // TODO: Are Nb_Vec3 interfaces SetNodeValue & FetchThree needed?
  void SetNodeValue(OC_INDEX i,OC_INDEX j,OC_INDEX k,
                    const Nb_Vec3<T>& value);

  Nb_Vec3<T> FetchThree(OC_INDEX i,OC_INDEX j,OC_INDEX k) const {
    Nb_Vec3<T> val;
    OC_INDEX offset = Offset(i,j,k);
    val.x = (ValDim>0 ? grid[offset]   : 0.0); // Copy first three
    val.y = (ValDim>1 ? grid[offset+1] : 0.0); // value components
    val.z = (ValDim>2 ? grid[offset+2] : 0.0);
    return val;
  }

  void GetNodeValue(OC_INDEX i,OC_INDEX j,OC_INDEX k,
                    std::vector<T>& value) const {
    const OC_INDEX base_offset = Offset(i,j,k);
    value.assign(grid.begin()+base_offset,grid.begin()+base_offset+ValDim);
  }

  Nb_Vec3<T> Position(OC_INDEX i,OC_INDEX j,OC_INDEX k) const {
    return NodalToProblemCoords(Nb_Vec3<T>(T(i),T(j),T(k)));
  }
  void GetRange(Nb_BoundingBox<T> &myrange) const;
  void GetDataRange(Nb_BoundingBox<T> &myrange) const;
  virtual void GetBoundaryList(Nb_List< Nb_Vec3<T> >
                               &boundary_list) const {
    boundary_list=boundary;
  }

  OC_BOOL IsBoundaryFromData() const { return boundary_from_data; }

  Nb_Vec3<T>  GetApproximateCellDimensions() const {
    return Nb_Vec3<T>(T(fabs(coords_step.x)),
                      T(fabs(coords_step.y)),
                      T(fabs(coords_step.z)));
  }
  T GetSubsampleGrit() const { return 1.0; }
  virtual OC_INDEX ColorQuantityTypes(Nb_List<Nb_DString> &types) const;
  virtual OC_BOOL ColorQuantityTransform
  (const Nb_DString flipstr,
   const Nb_DString& quantity_in,OC_REAL8 coloroffset_in,OC_BOOL invert_in,
   Nb_DString& quantity_out,OC_REAL8& coloroffset_out,
   OC_BOOL& invert_out) const;
  virtual Vf::ShadeVec
  GetVecShade(const char* colorquantity,
              OC_REAL8 coloroffset,OC_BOOL invert,
              const Nb_Vec3<T>& v) const {
    return GenericGetVecShade(colorquantity,coloroffset,invert,v);
  }
  virtual OC_INDEX GetDisplayList
  (T &xstep_request,T &ystep_request,T &zstep_request,
   const Nb_BoundingBox<T> &dsprange,const char* colorquantity,
   OC_REAL8 coloroffset,OC_BOOL invert, OC_BOOL trimtiny,
   Nb_List< Vf_DisplayVector<T> > &display_list);

  virtual void GetZslice(T zlow,T zhigh,
                         OC_INDEX& islicelow,OC_INDEX& islicehigh);

  virtual OC_INDEX GetZsliceCount() {
    return grid_dimz;
  }

  virtual void GetZsliceParameters(T& zslicebase,T& zstep);

  virtual OC_BOOL FindClosest(const Nb_Vec3<T> &pos,
                              Nb_LocatedVector<T> &lv);
  virtual ~Vf_GridVec() {}

  virtual bool
  GetFirstPt(std::unique_ptr<Vf_Mesh_Index>& key,
             Nb_LocatedVector<T> &lv) const;
  virtual bool
  GetNextPt(std::unique_ptr<Vf_Mesh_Index>& key,
            Nb_LocatedVector<T> &lv) const;

  virtual bool
  GetFirstPt(std::unique_ptr<Vf_Mesh_Index>& key,
             Nb_Vec3<T> &,std::vector<T> &) const;
  virtual bool
  GetNextPt(std::unique_ptr<Vf_Mesh_Index>& key,
            Nb_Vec3<T> &,std::vector<T> &) const;

  void ResetBasePoint();
  /// Resets basepoint and reorders data so all steps are >= 0

  void ShiftBasePoint(Nb_Vec3<T> newbase);
  /// Shifts basepoint (and full mesh) to newbase

};

//////////////////////////////////////////////////////////////////////////
// General (non-regular) 3D mesh of Nb_Vec3<T>'s
//
class Vf_GeneralMesh_Index:public Vf_Mesh_Index
{
public:
  OC_INDEX index;
  Vf_GeneralMesh_Index() : index(0) {}
};

template <typename T>
class Vf_GeneralMesh : public Vf_Mesh<T>
{
private:
  static const ClassDoc class_doc;

  static const OC_INDEX zslice_count;  // Number of zslices.
  Vf_BoxList<T> boxes;
  Nb_BoundingBox<T> data_range;  // Minimal spatial box containing data pts
  Nb_BoundingBox<T> range;       // Total spatial range, data + bdry.
  void UpdateRange();  // Should be called by any member function
  /// that affects effective total range, e.g., data, boundary,
  /// or step hints (which determine the margin). See UpdateRange()
  /// function body for complete list.

  // If boundary_from_data is false, then boundary holds vertex list
  // that was externally specified, and boundary_range has been set
  // to properly enclose that list. If boundary_from_data is true,
  // then the boundary list and boundary_range change each time a new
  // point is added. Therefore, both boundary_range and boundary
  // should be ignored, and associated data should be generated from
  // data_range and step_hints as needed.
  OC_BOOL boundary_from_data;
  Nb_BoundingBox<T> boundary_range;
  Nb_List< Nb_Vec3<T> > boundary;    // 2D boundary vertices

  Nb_Vec3<T> step_hints;        // Hints on grid structure
  /// Also affects boundary if boundary_from_data is true.

  // The following constructors are not defined on purpose
  Vf_GeneralMesh& operator=(const Vf_GeneralMesh& rhs) = delete;
  Vf_GeneralMesh(const Vf_GeneralMesh&) = delete;

  // Provided for convenience for mesh arrays.
  Vf_GeneralMesh(size_t ValDim_)
    : Vf_Mesh<T>(ValDim_,"Vf_GeneralMesh"), boxes(ValDim_) {}

protected:
  // For use by generic Vf_Mesh code for manipulation of
  // mesh node values (as opposed to node locations).
  // Returns 0 on success, 1 if the index is invalid
  // or out-of-bounds. This interface is used, for example,
  // in the generic substract and cross product routines.
  virtual OC_BOOL SetNodeValue(const Vf_Mesh_Index* key,
                               const Nb_Vec3<T>& value);
  virtual OC_BOOL SetNodeValue(const Vf_Mesh_Index* key,
                               const std::vector<T>& value);

  // Templated child classes don't look into parent classes to resolve
  // unqualified lookups. So if a child B wants access to a member foo
  // (variable or function) in its parent A, it needs to use one of
  //
  //    A<T>::foo
  //       B::foo
  //    this->foo
  //
  // The first disables virtual dispatch, so don't use for virtual
  // functions. AFAICT the third "this->foo" option is the recommended
  // solution. A fourth option, used here, is to bring the parent member
  // into scope via a "using" statement. NB --- the "using" statement
  // needs to be at class scope, not buried inside a child member
  // function.
  using Vf_Mesh<T>::FillDataBoundaryList;
  using Vf_Mesh<T>::GenericGetVecShade;
  using Vf_Mesh<T>::GetDisplayValueScale;
  using Vf_Mesh<T>::MinMagHint;
  using Vf_Mesh<T>::MaxMagHint;
  using Vf_Mesh<T>::SetDescription;  // const char*
  using Vf_Mesh<T>::SetFilename;     // const char*
  using Vf_Mesh<T>::SetTitle;        // const char*
  using Vf_Mesh<T>::SetValueLabels;
  using Vf_Mesh<T>::SetValueUnits;
  using Vf_Mesh<T>::ValueMultiplier;

  using Vf_Mesh<T>::ValDim;

public:

  ////////////// Generic Mesh functions ///////////////////

  virtual const char* GetMeshType() const { return class_doc.classname; }

  Vf_GeneralMesh(size_t ValDim_,
                 const char* filename,const char* title,
                 const char* desc,
                 const char* meshunit,
                 const std::vector<std::string>& valunits,
                 const std::vector<std::string>& vallabels,
                 T valmult)
    : Vf_Mesh<T> (ValDim_, filename,title,desc,meshunit,
                  valunits,vallabels,valmult),
      boxes(ValDim_), boundary_from_data(1) {}
  /// The preceding constructor should be called from file input
  /// functions.

  // Copy constructor with transform.
  // NOTE: At present, "subsample" not supported.
  Vf_GeneralMesh(const Vf_Mesh<T>& import_mesh,
                 T subsample,const char* flipstr,
                 Nb_BoundingBox<T>& clipbox,
                 OC_BOOL cliprange);

  // Copy-ish constructor with column selection/reorder.
  // The ValDim of the mesh is set to pick_columns.size().
  Vf_GeneralMesh(const std::vector<int>& pick_columns,
                 const Vf_GeneralMesh<T>& import_mesh);

  void SetMeshTitle(const char* title) { Vf_Mesh<T>::SetTitle(title); }
  void SetMeshDescription(const char* desc) {
    Vf_Mesh<T>::SetDescription(desc);
  }

  virtual ~Vf_GeneralMesh() {}

  OC_INDEX GetSize() const { return boxes.GetSize();  }

  void GetRange(Nb_BoundingBox<T> &myrange) const;
  void GetDataRange(Nb_BoundingBox<T> &myrange) const;
  virtual void GetBoundaryList(Nb_List< Nb_Vec3<T> >
                               &boundary_list) const;
  OC_BOOL IsBoundaryFromData() const { return boundary_from_data; }

  Nb_Vec3<T>  GetApproximateCellDimensions() const;

  T GetSubsampleGrit() const { return T(0.1); }
  /// This is suppose to be a sensible lower bound on the sampling
  /// period relative to cellsize. This should probably be set to the
  /// smallest neighbor distance in the mesh, but for now we'll just
  /// use 0.1.
  virtual OC_INDEX ColorQuantityTypes(Nb_List<Nb_DString> &types) const;
  virtual OC_BOOL ColorQuantityTransform
  (const Nb_DString flipstr,
   const Nb_DString& quantity_in,OC_REAL8 coloroffset_in,OC_BOOL invert_in,
   Nb_DString& quantity_out,OC_REAL8& coloroffset_out,
   OC_BOOL& invert_out) const;
  virtual Vf::ShadeVec
  GetVecShade(const char* colorquantity,
              OC_REAL8 coloroffset,OC_BOOL invert,
              const Nb_Vec3<T>& v) const {
    return GenericGetVecShade(colorquantity,coloroffset,invert,v);
  }
  virtual OC_INDEX GetDisplayList
  (T& xstep_request,T& ystep_request,T& zstep_request,
   const Nb_BoundingBox<T> &range_request,const char* colorquantity,
   OC_REAL8 coloroffset,OC_BOOL invert, OC_BOOL trimtiny,
   Nb_List< Vf_DisplayVector<T> > &display_list);

  virtual void GetZslice(T zlow,T zhigh,
                         OC_INDEX& islicelow,OC_INDEX& islicehigh);

  virtual OC_INDEX GetZsliceCount() { return zslice_count; }

  virtual void GetZsliceParameters(T& zslicebase,T& zstep);

  virtual OC_BOOL FindClosest(const Nb_Vec3<T> &pos,
                              Nb_LocatedVector<T> &lv);

  ////////////// Vf_GeneralMesh specific functions ///////////////////
  void ResetMesh(); // Resets data w/o changing filename, title or desc.
  void ResetMesh(const char* newFilename); // Resets data & filename
  void ResetMesh(const char* newFilename,const char* newTitle,
                 const char* newDescription);
  /// Resets data, filename, title and description.

  void AddPoint(const std::vector<T>& locval);

  void SortPoints();   // Post point import processing, for efficient
  // accessing. Will be called automatically by GetDisplayList() if needed,
  // but client access provided to allow this processing to be scheduled,
  // since this may take more than a few CPU cycles.

  // There are two SetBoundaryList calls. The first explicitly
  // sets the boundary list, and sets boundary_from_data false.
  // The second sets boundary_from_data true, and subsequent requests
  // for boundary or range data are generated on the fly; this allows
  // them to stay up-to-date with data_range and step_hints.
  void SetBoundaryList(const Nb_List< Nb_Vec3<T> > &boundary_list);
  void SetBoundaryList();


  // SetBoundaryRange sets boundary_range without adjusting either
  // boundary_list or boundary_from_data. This is intended for use
  // by file input functions, and should otherwise be used only with
  // extreme caution.
  void SetBoundaryRange(const Nb_BoundingBox<T> &newrange) {
    boundary_range = newrange;
    UpdateRange();
  }

  void SetApproximateStepHints();
  void SetStepHints(const Nb_Vec3<T> &_step);
  Nb_Vec3<T> GetStepHints() const { return step_hints; }
  virtual bool
  GetFirstPt(std::unique_ptr<Vf_Mesh_Index>& key,
             Nb_LocatedVector<T> &lv) const;
  virtual bool
  GetNextPt(std::unique_ptr<Vf_Mesh_Index>& key,
            Nb_LocatedVector<T> &lv) const;

  virtual bool
  GetFirstPt(std::unique_ptr<Vf_Mesh_Index>& key,
             Nb_Vec3<T> &,std::vector<T> &) const;
  virtual bool
  GetNextPt(std::unique_ptr<Vf_Mesh_Index>& key,
            Nb_Vec3<T> &,std::vector<T> &) const;
};

// Template static variable "definitions". This is done in the header so
// all clients have it, and the compiler template handling ensures that
// there is exactly one instance for each type.
template <typename T>
const ClassDoc Vf_GridVec<T>::class_doc("Vf_GridVec",
                    "Michael J. Donahue (michael.donahue@nist.gov)",
                    "2.0.0","11-Dec-1996/10-Jun-2026");
template <typename T>
const ClassDoc Vf_GeneralMesh<T>::class_doc("Vf_GeneralMesh",
                    "Michael J. Donahue (michael.donahue@nist.gov)",
                    "1.0.0","4-Jul-2026");
template <typename T>
const OC_INDEX Vf_GeneralMesh<T>::zslice_count=100;  // Number of zslices.

#endif  // _VF_MESH
