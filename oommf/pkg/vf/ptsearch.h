/* FILE: ptsearch.h                 -*-Mode: c++-*-
 *
 * Classes for searching unordered lists of points in space.
 *
 * Last modified on: $Date: 2013/05/22 07:15:38 $
 * Last modified by: $Author: donahue $
 */

#ifndef _VF_PTSEARCH
#define _VF_PTSEARCH

#include <limits>

#include "nb.h"

/* End includes */     // This is an optional directive to build.tcl,
                       // that excludes the remainder of the file from
                       // '#include ".*"' dependency building

#define VF_BOX_REFINELEVEL 5    // Default box refinement level.
/// 4**VF_BOX_REFINELEVEL >= # of search boxes, and probably closer to
/// = than to > :-)   NOTE: 4**5 = 1024

//////////////////////////////////////////////////////////////////////////
// Vf_BoxList component elements
template <typename T> class Vf_BoxList;  // Forward declaration

template <typename T>
class Vf_Box {
private:
  static const ClassDoc class_doc;
  // One might argue in favor of separate template parameters for
  // position and value variables, but it's not clear what practical
  // benefit that would bring and the costs would include splitting
  // in two wholelist in Vf_BoxList.
  T xmin,ymin,xmax,ymax;  // Box extents
  std::vector<const T*> compare_pts;  // List of pointers to 3-vector
                                  /// locations of pts in or near *this box.
  void FillList(const std::vector<const T*>& biglist); // Fills "compare_pts"
  /// with a refined version of biglist using both Sup & L2 norms;
  /// also sets incount.
  OC_INDEX incount;  // Number of compare_pts actually inside *this box
  OC_BOOL IsIn2D(T x,T y) const;
public:
  Vf_Box() : xmin(0.), ymin(0.), xmax(0.), ymax(0.), incount(0) {}
  ~Vf_Box() {}
  void InitNoRefine(T xmin_,T ymin_,T xmax_,T ymax_,
                    size_t locval_size, // 3 + ValDim
                    const std::vector<T>& wholelist);
  /// Used for initialization of the first box *only*.  Sets up pointers
  /// in compare_pts to the entire wholelist WITHOUT refinement.  Also
  /// sets incount. Be careful that compare_pts never point outside of
  /// wholelist, and that wholelist isn't deleted with active Vf_Box
  /// elements still floating around. DANGER WILL ROBINSON!!!

  void Init(T _xmin,T _ymin,T _xmax,T _ymax,const Vf_Box& bigbox);
  /// Called by Vf_BoxList::Refine(refinelevel), this routine clears
  /// compare_pts then copies those bigbox.compare_pts elements that
  /// could be "closest 2D position" to current box, as defined by above
  /// box extents.  Also sets incount.

  OC_BOOL IsIn2D(const Nb_Vec3<T>& pos) const; /// True if pos is inside box

  T GetBoxArea() const {
    if(xmax<=xmin || ymax<=ymin) { return 0.0; }
    return (xmax-xmin)*(ymax-ymin);
  }

  OC_INDEX InCount() const { return incount; }
  OC_INDEX ComparePtsSize() const {
    return static_cast<OC_INDEX>(compare_pts.size());
  }
  const T* GetClosest2D(const Nb_Vec3<T> &pos) const;
  const T* GetClosest3D_via_2D(const Nb_Vec3<T> &pos) const;
};

//////////////////////////////////////////////////////////////////////////
// Client interface to Vf_BoxList.
//
// Vf_BoxList is an object holding a vector of location+value elements
// (wholelist), and a vector of Vf_Box elements which partition the
// sample volume. Each Vf_Box element holds a vector of pointers into
// wholelist that contain the sublist of elements of wholelist closest
// to some point in the Vf_Box region. (The Vf_Box vector may not be
// tight.)
//
template <typename T>
class Vf_BoxList
{
private:
  static const ClassDoc class_doc;
  static constexpr T BoxEps = 16*std::numeric_limits<T>::epsilon();
  /// Box overlap to allow for roundoff errors

  const size_t ValDim;          // Value dimension
  OC_BOOL box_valid;            // True if current box refinement is
                                // valid. ANY changes to wholelist
                                // should mark this false.

  OC_INDEX Nx,Ny;               // Subbox counts, x & y
  T xmin,ymin,xmax,ymax;        // Whole box region
  T xdelta,ydelta;              // Box cell dimensions
  T aveincount,avelistcount;    // Box averages; set by ::Refine()

  std::vector<T> wholelist;     // Size = N * (3+ValDim)

  std::vector<OC_INT4m> select_count_list; // Parallel to wholelist, tracks
  /// the number of times the corresponding element in wholelist has been
  /// selected via GetClosest* calls since the last ClearSelectCounts()
  /// call. This is used to eliminate repetitions of points in a selection
  /// sublist. Note: The size of select_count_list should always be
  ///       wholelist.size()/(3+ValDim);

  std::vector< Vf_Box<T> > box; // Array, size=Nx*Ny. This
  /// is a 2D array ordered with (i(=x),j(=y)) -> j*Nx + i.
  /// Historical note: Prior to 8-July-2026 the ordering was
  /// (i,j) -> i*Ny + j.
  /// The compare_pts lists in box[] point to the 3-vector position
  /// portions inside wholelist.
  /// WARNING: The compare_pts vectors in the Vf_Box elements hold
  ///   pointers directed into wholelist. Therefore, any change to
  ///   wholelist that triggers reallocation will invalidate the
  ///   compare_pts pointers.

  void MakeBoxValid();          // Convenience routine.  Does nothing
  /// if box_valid is true.  Otherwise, calls ::Refine(), and if
  /// DEBUGLVL is large enough then issues a warning message.
  void RefineOnce();            // Called as needed from ::Refine()
  void InitBox();               // Should only be called when box==NULL
public:
  void ClearList();  // Empties box, wholelist, select_count_list
                    /// and zeros member variables
  Vf_BoxList() = delete;
  Vf_BoxList(size_t ValDim_)
    : ValDim(ValDim_) { ClearList(); }
  ~Vf_BoxList() {}

  OC_INDEX GetSize() const {
    return static_cast<OC_INDEX>(wholelist.size()/(ValDim+3));
  }
  T GetAveInCount()   { MakeBoxValid(); return aveincount; }
  T GetAveListCount() { MakeBoxValid(); return avelistcount; }
  OC_INDEX GetBoxCount() const { return Nx*Ny; }

  void AddPoint(const std::vector<T>& locval);
  /// The import locval is a vector of length 3 + ValDim,
  /// where the first three elements are the 3D location
  /// of the point and the remainder is the value.
  ///   Vf_BoxList forms an internal list (wholelist) holding each
  /// locval passed in. A corresponding entry is created in
  /// select_count_list and initialized to 0.
  ///   The GetClosest* calls and Vf_Box compare_pts elements point into
  /// wholelist. The GetClosest* and GetPoint calls increment the
  /// select_count_list (and are hence non-const).
  ///   NOTE: AddPoint automatically enlarges the box region as
  /// necessary to include the new point.  The client can call
  /// SetBoxRegion after calls to AddPoint if it desires different
  /// behavior.

  // The following GetPoint routines are used to implement GetFirstPt()
  // and GetNextPt() members in Vf_GeneralMesh, and thus must be
  // const. Therefore, these routines do not adjust select_count_list.
  OC_BOOL GetPoint(const OC_INDEX i,Nb_LocatedVector<T>& lv) const {
    size_t j = size_t(i)*(3+ValDim);
    const size_t jstop = j+(3+ValDim);
    if(i<0 || jstop > wholelist.size()) { return 0; }
    lv.location.x = wholelist[j];
    lv.location.y = wholelist[++j];
    lv.location.z = wholelist[++j];
    lv.value.x = (ValDim>0 ? wholelist[++j] : 0.0); // Copy up to
    lv.value.y = (ValDim>1 ? wholelist[++j] : 0.0); // three value
    lv.value.z = (ValDim>2 ? wholelist[++j] : 0.0); // components.
    return 1;
  }

  OC_BOOL GetPoint(const OC_INDEX i,Nb_Vec3<T>& location,
                   std::vector<T>& value) const {
    const size_t jstart = size_t(i)*(3+ValDim);
    const size_t jstop  = jstart+(3+ValDim);
    if(i<0 || jstop > wholelist.size()) { return 0; }
    location.x = wholelist[jstart];
    location.y = wholelist[jstart+1];
    location.z = wholelist[jstart+2];
    value.clear();
    value.insert(value.begin(),
                 wholelist.begin()+jstart+3,wholelist.begin()+jstop);
    return 1;
  }

  // The SetPointValue routines do not adjust select_count_list, but
  // could if a reason is found to do so.
  OC_BOOL SetPointValue(const OC_INDEX i,const std::vector<T>& value) {
    // Required by the generic Vf_Mesh::SetNodeValue() routines. Note
    // that this affects the VALUE portion at index i only; the location
    // is unchanged.
    // NB: Returns 0 on success, 1 on failure.
    const size_t jstart = size_t(i)*(3+ValDim);
    const size_t jmid   = jstart + 3 + std::min(ValDim,value.size());
    const size_t jstop  = jstart+(3+ValDim);
#ifndef NDEBUG
    if(i<0 || jstop > wholelist.size()) { return 1; }
#endif
    size_t j = jstart + 3; // Skip over location
    for(size_t k=0; j<jmid; ++j, ++k) {
      wholelist[j] = value[k];
    }
    while(j<jstop) { wholelist[j++] = 0.0; }
    return 0;
  }

  OC_BOOL SetPointValue(const OC_INDEX i,const Nb_Vec3<T>& vec_value) {
    // Nb_Vec3 version of the preceding.
    constexpr size_t vecdim = 3;
    const size_t jstart = size_t(i)*(3+ValDim);
    const size_t jmid   = jstart + 3 + std::min(ValDim,vecdim);
    const size_t jstop  = jstart+(3+ValDim);
#ifndef NDEBUG
    if(i<0 || jstop > wholelist.size()) { return 1; }
#endif
    std::array<T,vecdim> value = vec_value.CopyArray();
    size_t j = jstart + 3; // Skip over point location data
    for(size_t k=0; j<jmid; ++j, ++k) {
      wholelist[j] = value[k];
    }
    while(j<jstop) { wholelist[j++] = 0.0; }
    return 0;
  }

  void GetBoxRegion(T& xmin_,T& ymin_,T& xmax_,T& ymax_) const {
    xmin_=xmin; xmax_=xmax; ymin_=ymin; ymax_=ymax;
  }
  void AddMarginBoxRegion(T xmargin,T ymargin) {
    xmin-=xmargin; xmax+=xmargin; ymin-=ymargin; ymax+=ymargin;
    box_valid=0;
  }
  void InflateBoxRegion(T xscale,T yscale) {
    T xoldsize=xmax-xmin;
    T xnewsize=xoldsize*xscale;
    T yoldsize=ymax-ymin;
    T ynewsize=yoldsize*yscale;
    AddMarginBoxRegion((xnewsize-xoldsize)/2.,(ynewsize-yoldsize)/2.);
  }
  void SetBoxRegion(T xmin_,T ymin_,T xmax_,T ymax_) {
    xmin=xmin_; xmax=xmax_; ymin=ymin_; ymax=ymax_;
    box_valid=0;
  }
  void ExpandBoxRegion(T xmin_,T ymin_,T xmax_,T ymax_) {
    if(xmin_ < xmin) xmin=xmin_;
    if(xmax_ > xmax) xmax=xmax_;
    if(ymin_ < ymin) ymin=ymin_;
    if(ymax_ > ymax) ymax=ymax_;
    box_valid=0;
  }

  void DeleteRefinement();
  /// Pitches any existing *box array, and marks box_valid=0.

  OC_INDEX Refine(OC_INDEX refinelevel=VF_BOX_REFINELEVEL);
  ///  If box_valid=1, then refines existing *box structure refinelevel
  /// times.  This will usually increase the number of boxes in *box by
  /// a factor of 4**refinelevel.
  ///  If box_valid=0, then ::Refine first throws away any existing *box
  /// array, and issues a warning message (for DEBUGLVL sufficiently
  /// large) to aid program efficiency development.
  ///  In all cases, box_valid is set to 1 upon exit.
  /// The return value is the total number of boxes Nx*Ny, which with
  /// luck will fit inside an OC_INDEX.  Overflow of a 4-byte index
  /// will likely occur at refinelevel of about 16, at which point you
  /// are probably out of memory; if not, everything will break down
  /// as the indexing into box[] fails.

  OC_INDEX Refine(OC_INDEX boxcount,
                  T ave_incount,T ave_listcount);
  /// An adaptive interface to the RefineOnce routine.  Does successive
  /// refinements until one of the following conditions is met:
  ///        number of boxes (=Nx*Ny) >= import boxcount
  ///   or        average box incount <  import ave_incount
  ///   or      average box listcount <  import ave_listcount
  /// Note that each refinement step increases the number of boxes
  /// by a factor or 2 or 4, so the number of boxes may be up to
  /// 4 times larger than the import boxcount on return.  This can
  /// be reduced to a factor of 2 by judicious choice of boxcount.
  /// Example: If boxcount<=1024, then your are guaranteed of getting
  /// at most 2048 boxes, but if boxcount=1025, then you may get as
  /// many as 4096.
  ///   You may turn off any of these checks by setting the
  /// corresponding import to 0.  Setting all 3 to 0 raises an error.
  ///   The return value is Nx*Ny.

  OC_INT4m ClearSelectCounts() {
    for(auto& elt : select_count_list) { elt = 0; }
    return 0;
  }
  OC_INT4m GetClosest2D(const Nb_Vec3<T> &pos,std::vector<T> &locval,
                        OC_INT4m &select_count);
  /// Given position pos, returns in lv the element of the wholelist
  /// that is closest to pos, ignoring the z component.  The value of
  /// selected_count is the number of times this element has been
  /// selected (via calls to GetClosest2D) since the last call to
  /// ::ClearSelectCounts, including this one.  In particular, each call
  /// to this function will increment the select_count field of one
  /// Vf_BoxElt, and the parameter select_count will always return >=1.
  ///  NOTE: If GetClosest2D is called at a time when box_valid is
  ///        false, then ::Refine() will be called, using the default
  ///        VF_BOX_REFINELEVEL value.  A warning message will be raised
  ///        in this case if DEBUGLVL is large enough.  Client routines
  ///        are encouraged to explicitly call ::Refine() as necessary.
  ///        The ::Refine() call is time consuming, so it is best if the
  ///        programmer is fully aware of when it is called.

  OC_INT4m GetClosest3D_via_2D(const Nb_Vec3<T> &pos,std::vector<T> &locval,
                               OC_INT4m &select_count);
  /// Same as GetClosest2D except tracks all three (x, y, z) components.
  /// The volume decomposition is the same 2D method, so is sub-optimal
  /// for volumes with z-range comparable or larger than x- and y-ranges.
  /// NOTE: IT SEEMS THIS ROUTINE IS NOT USED ANYWHERE???
};

// USUAL Vf_BoxList USAGE:
//     // Initialize boxlist
//     Vf_BoxList boxlist;
//     LOOP1:
//       < Generate std::vector<T> locval >
//       boxlist.AddPoint(locval);
//       < More points?  Yes -> goto LOOP1 >
//     boxlist.InflateBoxRegion(1.2,1.2);   // Add a 10% margin on all sides
//     Refine();
//     ...
//     // Use boxlist to generate a sub-sampled list of points
//     std::vector< std::vector<T> > sublist;
//     boxlist.ClearSelectCounts();  // Not required for first access

//     LOOP2:
//       < Generate sample location Nb_Vec3<OC_REAL8> pos >
//       boxlist.GetClosest2D(pos,locval,count);
//       if(count==1) sublist.push_back(locval);
//       < More sample points?  Yes -> goto LOOP2 >
//     < Use sublist as desired >
//     ...
//     < Sublist has a copy of locval's,
//       so boxlist can be deleted as desired >
//

// Template static variable "definitions". This is done in the header so
// all clients have it, and the compiler template handling ensures that
// there is exactly one instance for each type.
template <typename T>
const ClassDoc Vf_Box<T>::class_doc("Vf_Box",
                    "Michael J. Donahue (michael.donahue@nist.gov)",
                    "2.0.0","5-Sep-1997/5-Jul-2026");
template <typename T>
const ClassDoc Vf_BoxList<T>::class_doc("Vf_BoxList",
                      "Michael J. Donahue (michael.donahue@nist.gov)",
                      "2.0.0","5-Sep-1997/8-Jul-2026");

#endif // _VF_PTSEARCH
