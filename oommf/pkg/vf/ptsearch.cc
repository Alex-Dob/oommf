/* FILE: ptsearch.cc                 -*-Mode: c++-*-
 *
 * Classes for searching unordered lists of points in space.
 *
 * Last modified on: $Date: 2013/05/22 07:15:38 $
 * Last modified by: $Author: donahue $
 */

////////////////////////////////////////////////////////////////////////
//  These classes/routines are modification of those in magdat2out.cc,
// which is some code I (mjd) wrote up in Aug/Sep 1996 to extract point
// subsets out of the 1st muMag standard problem submissions, for which
// the points are not required to lie on regular grids.
//  This current code has several flaws (inherited from its predecessor),
// chiefly:
//        1) This is a 2D code;  Although 3D position vectors are
//            required, the z component is ignored.
//        2) The subbox refinement process is fixed a priori, i.e., it is
//            not data driven.  (On refinement the box dimensions are
//            exactly halved;  typically both x and y extents are divided
//            at each step, though if one is substantially longer than
//            the other then only the longer extent will be cut.)
//        3) Does not handle closest point searching for points outside
//            the originally designated region.

#include <cmath>
#include <cstring>

#include <algorithm>
#include <string>
#include <limits>

#include "ptsearch.h"

//////////////////////////////////////////////////////////////////////////
// class Vf_Box: Vf_BoxList region element
template <typename T>
OC_BOOL Vf_Box<T>::IsIn2D(T x,T y) const
{
  // True if (x,y) is inside box
  if(x<xmin || x>xmax || y<ymin || y>ymax) return 0;
  return 1;
}
template <typename T>
OC_BOOL Vf_Box<T>::IsIn2D(const Nb_Vec3<T> &pos) const
{
  // True if pos is inside box
  return IsIn2D(pos.x,pos.y);
}


template <typename T>
void Vf_Box<T>::FillList
(const std::vector<const T*>& biglist)
{ // Each element of biglist should point to a sub-array of three T
  // elements representing a 3D position. This routine fills
  // "compare_pts" with a refined version of biglist using both Sup & L2
  // norms, selecting only those points in biglist that are potentially
  // nearest points to some point in the *this region. IOW, given a
  // point P in *this region, to find the closest point in biglist to
  // P it suffice to check the refined list.
  //   This routine also sets incount to the number of points in the
  // refined list that are actually inside *this region.
  //
  // Description of algorithm:
  //    First we find, by exhaustive search, the point Q in biglist that
  // is closest to the box center C.  We then set "slack" to the maximum
  // of the distances from Q to the box corners.  (This is a refinement
  // on the parent code in magdat2out, which sets "slack" to ||Q-C||_2+
  // ||C-box_rad||_2, where box_rad is the L2 distance from C to the box
  // corners.)
  //    Now, by the convexity of the box, we know that any point inside
  // the box is no farther than "slack" from Q wrt L2 norm.  The second
  // stage of the algorithm is to weed out of biglist any point which is
  // farther than "slack" from _all_ points in the box.  This is done in
  // two steps.  The first step thins out any point which is farther
  // than "slack" from box wrt to Sup norm.  The Sup norm bounding
  // region is an easy calculation (just form an enclosing box with a
  // margin on all sides of width "slack"), and majorizes the L2 norm.
  //    Any points that pass the Sup norm check are then compared against
  // an L2 norm check.  The L2 bounding region is the same as the Sup
  // norm bounding region, but with rounded corners.  To test this in a
  // tight fashion, one would have to first determine if a candidate
  // point P was in a corner region, and if so then calculate its
  // distance from the associated corner.  Rather than this, the current
  // code makes a weaker test: it tests to see if candidate P is farther
  // from C than slack+box_rad (wrt L2).  If the box aspect is far from
  // square, then the latter test is a poor bound on the proper test,
  // but in this case the corner "rounded area" is small wrt to the
  // total slack region, so we probably don't include too many extra
  // points in this case.  For a square box with "slack" large, this
  // weaker L2 test is nearly identical with the precise test.  (Another
  // point: the weaker test can reuse the distance calculations done to
  // find the closest point from biglist to C.)
  //    In the end, this gives a refined list that includes all points
  // from biglist that are closer to _some_ point inside the box than
  // any other point from biglist, and also a few additional not needed
  // points.  If one wants to improve the refinement, one could tighten
  // the L2 check described in the last paragraph, but that probably
  // won't buy much.  A better improvement can probably be had by
  // replacing the single pair distance Q-C above with a point
  // collection. For example, one could find the minimum distance from
  // the points of biglist to the 5 point collection of C + box corners.
  // Then set "slack" equal to this distance + effective_rad, where
  // effective_rad is the maximum distance from any point inside the box
  // to the 5 point collection.  This distance will be > box_rad/2 and
  // <= box_rad/sqrt(2) (box_rad as above), the upper limit being
  // attained iff the box is square.  An alternative to this 5 point
  // comparison would be to introduce 9 points: C, the 4 corners, and
  // the midpoints of the 4 sides.  This seems to have the flavor of
  // being halfway to the next refinement.
  //                                                    -mjd, 7-Sep-1997
#define MEMBERNAME "FillList"
  incount=0;
  compare_pts.clear();
  if(biglist.size()<1) {
    NonFatalError(STDDOC,"Empty biglist import");
    return;
  }

  // Find point Q from biglist closest to box center C.
  Nb_Vec3<T> box_center((xmin+xmax)/2.,(ymin+ymax)/2.,0.);
  const T* Q = nullptr;
  T qdistsq = std::numeric_limits<T>::max();
  for(const T* ptr : biglist) {
    T xoff = ptr[0] - box_center.x;
    T yoff = ptr[1] - box_center.y;
    T distsq = xoff*xoff + yoff*yoff;
    if(distsq<qdistsq) {
      qdistsq = distsq;  Q = ptr;
    }
  }

  // Set slack variables;  See discussion in function preamble.
  T xdelta=xmax-xmin;      T ydelta=ymax-ymin;
  T box_rad=sqrt(xdelta*xdelta+ydelta*ydelta)/4.;
  T xtemp = fabs(Q[0]-box_center.x)+xdelta;
  T ytemp = fabs(Q[1]-box_center.y)+ydelta;
  T slack = sqrt(xtemp*xtemp+ytemp*ytemp);

  // Sup norm bounding region
  T sup_xmin=xmin-slack;   T sup_xmax=xmax+slack;
  T sup_ymin=ymin-slack;   T sup_ymax=ymax+slack;

  // L2 norm bounding radius
  T l2_rad=slack+box_rad;  T l2_radsq=l2_rad*l2_rad;

  // Biglist weeding
  for(const T* ptr : biglist) {
    // First do Sup norm check
    T px = ptr[0];
    if(px<sup_xmin || px>sup_xmax) continue;
    T py = ptr[1];
    if(py<sup_ymin || py>sup_ymax) continue;

    // If the above pass, then do L2 check
    T xoff = px - box_center.x;
    T yoff = py - box_center.y;
    if(xoff*xoff + yoff*yoff>l2_radsq) continue;

    // Include point in refined list
    compare_pts.push_back(ptr);

    // Increment incount if element is actually inside box extents.
    // Since any such point is automatically in the refined list,
    // we could make this the first check; But I would guess that
    // the majority of points from biglist will be outside the box
    // extents, so the present test ordering is probably faster.
    if(IsIn2D(px,py)) ++incount;
  }
#undef  MEMBERNAME
}

template <typename T>
void Vf_Box<T>::InitNoRefine
(T xmin_, T ymin_, T xmax_, T ymax_,
 size_t locval_size,
 const std::vector<T>& wholelist)
{
#define MEMBERNAME "InitNoCheck"
  assert(locval_size >= 4);
  if(xmin_>xmax_ || ymin_>ymax_) {
    std::string errmsg = "Illegal box corner input: ("
      + std::to_string(xmin_) + "," + std::to_string(ymin_)
      + ") not <= ("
      + std::to_string(xmax_) + "," + std::to_string(ymax_)
      + ")";
    throw(Oc_Exception(-1,STDDOC,errmsg));
  }
  xmin=xmin_; ymin=ymin_; xmax=xmax_; ymax=ymax_;
  compare_pts.clear();
  compare_pts.reserve(wholelist.size()/locval_size);
  for(size_t i=0;i<wholelist.size();i+=locval_size) {
    compare_pts.push_back(wholelist.data()+i);
  }
  incount=0;
  for(const T* ptr : compare_pts) {
    if(IsIn2D(ptr[0],ptr[1])) ++incount;
  }
#undef  MEMBERNAME
}

template <typename T>
void Vf_Box<T>::Init
(T xmin_, T ymin_, T xmax_, T ymax_,
 const Vf_Box<T>& bigbox)
{ // Called by Vf_BoxList::Refine(refinelevel), this sets the box
  // extents and then fills compare_pts with a refinement of
  // bigbox.compare_pts via FillList() (which also sets incount).
#define MEMBERNAME "Init"
  if(xmin_>xmax_ || ymin_>ymax_) {
    std::string errmsg = "Illegal box corner input: ("
      + std::to_string(xmin_) + "," + std::to_string(ymin_)
      + ") not <= ("
      + std::to_string(xmax_) + "," + std::to_string(ymax_)
      + ")";
    throw(Oc_Exception(-1,STDDOC,errmsg));
  }
  xmin=xmin_; ymin=ymin_; xmax=xmax_; ymax=ymax_;
  FillList(bigbox.compare_pts);
#undef  MEMBERNAME
}

template <typename T>
const T* Vf_Box<T>::GetClosest2D(const Nb_Vec3<T> &pos) const
{ // Find point Q in compare_pts closest to pos wrt 2D L2.
  // (Note: Returns nullptr if compare_pts is empty)
#define MEMBERNAME "GetClosest2D"
  if(!IsIn2D(pos)) {
    std::string errmsg = "Point request ("
      + std::to_string(pos.x)
      + "," + std::to_string(pos.y)
      + "," + std::to_string(pos.z)
      + ") outside box ("
      + std::to_string(xmin)
      + "," + std::to_string(ymin)
      + ",*)x("
      + std::to_string(xmax)
      + "," + std::to_string(ymax)
      + ",*)";
    throw(Oc_Exception(-1,STDDOC,errmsg));
  }
  const T* Q = nullptr;
  T qdistsq = std::numeric_limits<T>::max();
  for(const T* ptr : compare_pts) {
    T xoff = ptr[0] - pos.x;
    T yoff = ptr[1] - pos.y;
    T distsq = xoff*xoff + yoff*yoff;
    if(distsq<qdistsq) {
      qdistsq = distsq;  Q = ptr;
    }
  }
  return Q;
#undef  MEMBERNAME
}

template <typename T>
const T* Vf_Box<T>::GetClosest3D_via_2D(const Nb_Vec3<T> &pos) const
{ // Find point Q in compare_pts closest to pos wrt 3D L2.
  // (Note: Returns nullptr if compare_pts is empty)
#define MEMBERNAME "GetClosest3D_via_2D"
  if(!IsIn2D(pos)) {
    std::string errmsg = "Point request ("
      + std::to_string(pos.x)
      + "," + std::to_string(pos.y)
      + "," + std::to_string(pos.z)
      + ") outside box ("
      + std::to_string(xmin)
      + "," + std::to_string(ymin)
      + ",*)x("
      + std::to_string(xmax)
      + "," + std::to_string(ymax)
      + ",*)";
    throw(Oc_Exception(-1,STDDOC,errmsg));
  }
  const T* Q = nullptr;
  T qdistsq = std::numeric_limits<T>::max();
  for(const T* ptr : compare_pts) {
    T xoff = ptr[0] - pos.x;
    T yoff = ptr[1] - pos.y;
    T zoff = ptr[2] - pos.z;
    T distsq = xoff*xoff + yoff*yoff + zoff*zoff;
    if(distsq<qdistsq) {
      qdistsq = distsq;  Q = ptr;
    }
  }
  return Q;
#undef  MEMBERNAME
}


//////////////////////////////////////////////////////////////////////////
// class Vf_BoxList: Client interface to an object holding a vector of
// location+value elements (wholelist), and a vector of Vf_Box elements which
// partition the sample volume. Each Vf_Box element contains a vector
// of pointers into wholelist consisting of the sublist of elements which
// are closest to some point in the Vf_Box region.

template <typename T>
void Vf_BoxList<T>::MakeBoxValid() {
#define MEMBERNAME "MakeBoxValid"
  if(box_valid) return;
  Refine();
#undef MEMBERNAME
}

template <typename T>
void Vf_BoxList<T>::InitBox()
{
#define MEMBERNAME "InitBox"
  if(box.size()!=0) {
    throw(Oc_Exception(-1,STDDOC,"*box structure already in place"));
  }
  Nx=Ny=1;
  xdelta=xmax-xmin;
  ydelta=ymax-ymin;
  Vf_Box<T> firstbox;
  firstbox.InitNoRefine(xmin,ymin,xmax,ymax,ValDim+3,wholelist);
  avelistcount = static_cast<T>(wholelist.size()/(ValDim+3));
  aveincount = static_cast<T>(firstbox.InCount());
  box.push_back(firstbox);
  box_valid=1;
#undef MEMBERNAME
}

template <typename T>
void Vf_BoxList<T>::ClearList() {
#define MEMBERNAME "ClearList"
  Nx=Ny=0;
  xmin=ymin=xmax=ymax=0.0;
  xdelta=ydelta=0.0;
  aveincount=avelistcount=0.0;
  box.clear(); // Don't forget that box.compare_pts point into wholelist!
  wholelist.clear();
  select_count_list.clear();
  box_valid=1;
#undef MEMBERNAME
}

template <typename T>
void Vf_BoxList<T>::AddPoint(const std::vector<T>& locval)
{
#define MEMBERNAME "AddPoint"
#undef MEMBERNAME
  assert(locval.size() == ValDim + 3);
  box_valid=0;  // Any existing refinement is out-of-date
  const T loc_x = locval[0];
  const T loc_y = locval[1];

  // Update bounding box
  if(GetSize()==0) {
    xmin=xmax=loc_x;
    ymin=ymax=loc_y;
  } else {
    if(loc_x<xmin) xmin=loc_x;   if(loc_x>xmax) xmax=loc_x;
    if(loc_y<ymin) ymin=loc_y;   if(loc_y>ymax) ymax=loc_y;
  }

  // Append point
  wholelist.insert(wholelist.end(), locval.begin(), locval.end());
  select_count_list.push_back(0);
#undef MEMBERNAME
}

template <typename T>
void Vf_BoxList<T>::RefineOnce()
{
#define MEMBERNAME "RefineOnce"
{ // Refines list of boxes by halving cell dimension(s)
  OC_INDEX newNx=Nx,newNy=Ny,bxstep=1,bystep=1;
  T newxdelta=xdelta,newydelta=ydelta;
  if(xdelta>1.5*ydelta) { // Cut x dimension
    newNx*=2; newxdelta/=2; bxstep=2;
  }
  else if(ydelta>1.5*xdelta) { // Cut y dimension
    newNy*=2; newydelta/=2; bystep=2;
  }
  else { // Cut both x and y
    newNx*=2; newxdelta/=2; bxstep=2;
    newNy*=2; newydelta/=2; bystep=2;
  }
  // NOTE: For large Nx & Ny (bigger than maybe 256?), it is probably
  //       better to always cut only one (either x *or* y) dimension,
  //       but my tests with smaller Nx and Ny built faster when both
  //       xdelta and ydelta were cut (provided xdelta \approx ydelta).
  //
  // NOTE 2: It is important to not call this routine too many times,
  //       because the length of the box array grows exponentially.
  //
  // NOTE 3: The 2D box array, size=Nx*Ny is ordered
  //      (i(=x), j(=y)) -> j*Nx + i.
  //      Historical note: Prior to 8-July-2026 the ordering was
  //      (i,j) -> i*Ny + j.


  std::vector< Vf_Box<T> > newbox;
  newbox.reserve(newNx*newNy);

  // Initialize new boxes
  OC_INDEX intotal=0,listtotal=0; // Tmps storing box incounts and listcounts
  OC_INDEX oldbox_index = 0;
  T y1 = ymin;
  for(OC_INDEX j=0;j<newNy;j++) {
    T y2 = ymin+(j+1)*newydelta; // Minimize roundoff error
    T x1 = xmin;
    for(OC_INDEX i=0;i<newNx;i++) {
      T x2 = xmin+(i+1)*newxdelta; // Minimize roundoff error
      // Include a small overlap to allow for roundoff error.
      Vf_Box<T> tmpbox;
      tmpbox.Init(x1-BoxEps,y1-BoxEps,
                  x2+BoxEps,y2+BoxEps,box[oldbox_index]);
      intotal   += tmpbox.InCount();
      listtotal += tmpbox.ComparePtsSize();
      newbox.push_back(tmpbox);
      x1=x2;
      if((i+1) % bxstep == 0) {
        ++oldbox_index;
      }
    }
    y1=y2;
    oldbox_index = (j/bystep)*Nx;
  }

  // Release old box list, and save newbox as box
  box=newbox;
  Nx=newNx; Ny=newNy;
  xdelta=newxdelta; ydelta=newydelta;
  avelistcount = static_cast<T>(listtotal)/static_cast<T>(Nx*Ny);
  aveincount   =   static_cast<T>(intotal)/static_cast<T>(Nx*Ny);
  /// For distinct boxes, this value is computable; But there is a small
  /// chance that an input point falls on the exact bdry of two boxes,
  /// and so gets included in both boxes. We might want to rework this
  /// so the left/bottom sides are included, and top/right are excluded.
  /// NOTE: The ave* values will be wrong if Nx*Ny overflows an OC_INDEX.

  box_valid=1;
}

#undef MEMBERNAME
}

template <typename T>
void Vf_BoxList<T>::DeleteRefinement()
{
#define MEMBERNAME "DeleteRefinement"
  box.clear();
  Nx=Ny=0;
  xdelta=ydelta=0.0;
  box_valid=0;
#undef MEMBERNAME
}


template <typename T>
OC_INDEX Vf_BoxList<T>::Refine(OC_INDEX refinelevel)
{
#define MEMBERNAME "Refine(OC_INDEX)"
  if(!box_valid && box.size()>0) {
    // Current refinement is invalid, so we pitch any existing refinement.
#if DEBUGLVL>9
    NonFatalError(STDDOC,"Automatic Vf_Box box structure deletion");
#endif
    DeleteRefinement();
  }
  if(box.size()==0) InitBox();  // Start from scratch!
  while( refinelevel-- > 0 ) RefineOnce();
  return Nx*Ny;
#undef MEMBERNAME
}

template <typename T>
OC_INDEX Vf_BoxList<T>::Refine
(OC_INDEX boxcount,
 T ave_incount,
 T ave_listcount)
{ // An adaptive interface to the RefineOnce routine.  Does successive
  // refinements until one of the following conditions is met:
  //        number of boxes (=Nx*Ny) >= import boxcount
  //   or        average box incount <  import ave_incount
  //   or      average box listcount <  import ave_listcount
  // Note that each refinement step increases the number of boxes
  // by a factor or 2 or 4, so the number of boxes may be up to
  // 4 times larger than the import boxcount on return.  This can
  // be reduced to a factor of 2 by judicious choice of boxcount.
  // Example: If boxcount<=1024, then your are guaranteed of getting
  // at most 2048 boxes, but if boxcount=1025, then you may get as
  // many as 4096.
  //   You may turn off any of these checks by setting the
  // corresponding import to 0.  Setting all 3 to 0 raises an error.
  //   The return value is final boxcount (=Nx*Ny).
#define MEMBERNAME "Refine(OC_INDEX,T,T)"
  if(boxcount<=0 && ave_incount<=0. && ave_listcount) {
    throw(Oc_Exception(-1,STDDOC,
                       "At least one termination check must be activated"));
  }
  if(!box_valid && box.size()>0) {
    // Current refinement is invalid, so we pitch any existing refinement.
#if DEBUGLVL>9
    NonFatalError(STDDOC,"Automatic Vf_Box *box structure deletion");
#endif
    DeleteRefinement();
  }
  if(box.size()==0) InitBox();  // Start from scratch!
  while(1) {
    if(boxcount>0 && (GetBoxCount()>=boxcount)) break;
    if(GetAveInCount()<ave_incount)             break;
    if(GetAveListCount()<ave_listcount)         break;
    RefineOnce();
  }
  return GetBoxCount();
#undef MEMBERNAME
}

template <typename T>
OC_INT4m Vf_BoxList<T>::GetClosest2D
(const Nb_Vec3<T>& pos,
 std::vector<T>& locval,
 OC_INT4m& select_count)
{
#define MEMBERNAME "GetClosest2D"
  if(!box_valid) {
    throw(Oc_Exception(-1,STDDOC,
          "Point request (%e,%e,%e) made with invalid box refinement",
          double(pos.x),double(pos.y),double(pos.z)));
  }
  if(GetSize()<1) {
    // We could make this non-fatal, and return an error,
    // but the way this is currently (6/2001) used, this
    // shouldn't happen at all.
    throw(Oc_Exception(-1,STDDOC,"Point request (%e,%e,%e) made to empty box",
                       double(pos.x),double(pos.y),double(pos.z)));
  }
  const OC_INDEX i=(xdelta>0.0 ? (OC_INDEX)floor((pos.x-xmin)/xdelta) : 0);
  const OC_INDEX j=(ydelta>0.0 ? (OC_INDEX)floor((pos.y-ymin)/ydelta) : 0);
  if(i<0 || i>=Nx || j<0 || j>=Ny) {
    // Cf. note to preceding error message.
    throw(Oc_Exception(-1,STDDOC,"Input point outsize refinement boundary:\n"
                       " Pt: (%e,%e), Box extents: (%e,%e) to (%e,%e)",
                       double(pos.x),double(pos.y),
                       double(xmin),double(ymin),double(xmax),double(ymax)));
  }
  const T* tmp = box[j*Nx+i].GetClosest2D(pos);
  locval.clear();
  for(size_t k=0;k<ValDim+3;++k) {
    locval.push_back(tmp[k]);
  }
  std::ptrdiff_t whole_list_offset = tmp - wholelist.data();
  OC_INDEX select_count_offset = whole_list_offset / (3+ValDim);
  assert(select_count_offset * OC_INDEX(3+ValDim) == whole_list_offset);
  assert(0 <= select_count_offset
         && size_t(select_count_offset) < select_count_list.size());
  select_count = ++select_count_list[select_count_offset];
  return 0;
#undef MEMBERNAME
}

template <typename T>
OC_INT4m Vf_BoxList<T>::GetClosest3D_via_2D
(const Nb_Vec3<T>& pos,
 std::vector<T>& locval,
 OC_INT4m& select_count)
{
#define MEMBERNAME "GetClosest3D_via_2D"
  if(!box_valid) {
    throw(Oc_Exception(-1,STDDOC,
          "Point request (%e,%e,%e) made with invalid box refinement",
                       double(pos.x),double(pos.y),double(pos.z)));
  }
  if(GetSize()<1) {
    // We could make this non-fatal, and return an error,
    // but the way this is currently (6/2001) used, this
    // shouldn't happen at all.
    throw(Oc_Exception(-1,STDDOC,"Point request (%e,%e,%e) made to empty box",
                       double(pos.x),double(pos.y),double(pos.z)));
  }
  const OC_INDEX i=(xdelta>0.0 ? (OC_INDEX)floor((pos.x-xmin)/xdelta) : 0);
  const OC_INDEX j=(ydelta>0.0 ? (OC_INDEX)floor((pos.y-ymin)/ydelta) : 0);
  if(i<0 || i>=Nx || j<0 || j>=Ny) {
    // Cf. note to preceding error message.
    throw(Oc_Exception(-1,STDDOC,"Input point outsize refinement boundary:\n"
                       " Pt: (%e,%e), Box extents: (%e,%e) to (%e,%e)",
                       double(pos.x),double(pos.y),
                       double(xmin),double(ymin),double(xmax),double(ymax)));
  }
  const T* tmp = box[j*Nx+i].GetClosest3D_via_2D(pos);
  locval.clear();
  for(size_t k=0;k<ValDim+3;++k) {
    locval.push_back(tmp[k]);
  }
  std::ptrdiff_t whole_list_offset = tmp - wholelist.data();
  OC_INDEX select_count_offset = whole_list_offset / (3+ValDim);
  assert(select_count_offset * OC_INDEX(3+ValDim) == whole_list_offset);
  assert(0 <= select_count_offset
         && size_t(select_count_offset) < select_count_list.size());
  select_count = ++select_count_list[select_count_offset];
  return 0;
#undef MEMBERNAME
}

// Explicit template instantiations; without these undefined references
// occur at link time.  The alternative is to move all implementation
// into the header file.
template class Vf_Box<OC_REAL8>;
template class Vf_BoxList<OC_REAL8>;
