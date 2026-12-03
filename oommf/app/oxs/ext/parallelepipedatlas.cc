/* FILE: parallelepipedatlas.cc            -*-Mode: c++-*-
 *
 * Atlas class derived from Oxs_Atlas that defines a parallelepiped
 * that is not required to be parallel to the coordinate axes.
 */

#include <algorithm> // std::min/max
#include <cmath>     // std::floor,ceil
#include <vector>

#include "nb.h"
#include "director.h"
#include "parallelepipedatlas.h"

// Oxs_Ext registration support
OXS_EXT_REGISTER(Oxs_ParallelepipedAtlas);

/* End includes */


// Constructor
Oxs_ParallelepipedAtlas::Oxs_ParallelepipedAtlas
( const char* name,     // Child instance id
  Oxs_Director* newdtr, // App director
  const char* argstr    // MIF block argument string
  ) : Oxs_Atlas(name,newdtr,argstr)
{
  // Process input string
  corner = GetThreeVectorInitValue("corner");
  ThreeVector u = GetThreeVectorInitValue("u");
  ThreeVector v = GetThreeVectorInitValue("v");
  ThreeVector w = GetThreeVectorInitValue("w");
  std::string instance_tail = ExtractInstanceTail(InstanceName());
  region_name = GetStringInitValue("name",instance_tail);
  bbox = ComputeParallelepipedExtents(corner,u,v, w);
  /// Here bbox is the exact full extent of the parallelepiped.
  /// This extent may be reduced once x/y/zrange is determined.

  // A point P is inside the parallelepiped if
  //
  //     P = corner + au.u + av.v + aw.w
  //
  // with scalars au, av, and aw each in [0,1]. The scalars
  // can be computed via
  //
  //    au = (P-corner).(v x w) / [u . (v x w)]
  //
  // and similar for av and aw. See NOTES IX 12-Mar-2025 (p99)
  // for details.

  // Pre-compute (v x w)/[u . (v x w)] and similar. Note that
  // the triple product u.(vxw) = [u,v,w] = [v,w,u] = [w,u,v]
  // equals the (signed) volume.
  ThreeVector uxv = u ^ v;
  ThreeVector wxu = w ^ u;
  ThreeVector vxw = v ^ w;

  OC_REAL8m tp = u * vxw;
  if(std::abs(tp) < 32*OC_REAL8_EPSILON*bbox.GetVolume()) {
    throw Oxs_ExtError(this,"Parallelepiped has zero volume"
     " (input vectors u, v, w are co-planar).");
  }
  OC_REAL8m itp = 1.0/tp;

  uproj = itp*vxw;
  vproj = itp*wxu;
  wproj = itp*uxv;

  // Atlas range. If "autorange {xcellsize ycellsize zcellsize}" is
  // declared, set range to tightly fit parallelepiped, expanded as
  // necessary to make dimensions an integral multiple of the
  // specified cell sizes. If the simulation window is being set by
  // the parallelepiped then this adjustment ensures the corners of
  // the parallelepiped are not clipped by the simulation window.
  std::vector<OC_REAL8m> xrange{bbox.GetMinX(),bbox.GetMaxX()};
  std::vector<OC_REAL8m> yrange{bbox.GetMinY(),bbox.GetMaxY()};
  std::vector<OC_REAL8m> zrange{bbox.GetMinZ(),bbox.GetMaxZ()};
  if(HasInitValue("autorange")) {
    std::vector<OC_REAL8m> autovec;
    GetRealVectorInitValue("autorange",autovec);
    if(autovec.size()!=3 && autovec.size()!=6) {
      std::string errmsg = "autorange option takes 3 or 6 values, not "
        + std::to_string(autovec.size());
      throw Oxs_ExtError(this,errmsg);
    }
    ThreeVector autocell(autovec[0],autovec[1],autovec[2]);
    if(autocell.x<=0 || autocell.y<=0 || autocell.z<=0) {
      throw Oxs_ExtError(this,"autorange cell values must be >0");
    }
    if(autovec.size()==3) { // Lattice not specified
      OC_REAL8m xsize = bbox.GetMaxX() - bbox.GetMinX();
      OC_REAL8m ysize = bbox.GetMaxY() - bbox.GetMinY();
      OC_REAL8m zsize = bbox.GetMaxZ() - bbox.GetMinZ();
      OC_REAL8m xadj = 0.5*(autocell.x*ceil(xsize/autocell.x) - xsize);
      OC_REAL8m yadj = 0.5*(autocell.y*ceil(ysize/autocell.y) - ysize);
      OC_REAL8m zadj = 0.5*(autocell.z*ceil(zsize/autocell.z) - zsize);
      xrange[0]-=xadj; xrange[1]+=xadj;
      yrange[0]-=yadj; yrange[1]+=yadj;
      zrange[0]-=zadj; zrange[1]+=zadj;
    } else { // Lattice aligned
      // NB 1: The +/-0.5 trims cells with centers outside bbox, even if
      //       part of the cell is inside the bbox. Such cells would
      //       sample as outside the region, and so including them would
      //       introduce inactive cells to the simulation. The user can
      //       override this with explicit x/y/zrange settings if desired.
      //
      // NB 2: Even with the NB 1 adjustment, sharp corners can still slip
      //       through between cell center sample points, yielding not
      //       fully tight discretized bounding boxes. See NOTES IX
      //       11-Apr-2025 p102 for details.
      ThreeVector autopt(autovec[3],autovec[4],autovec[5]);
      OC_REAL8m xn0 = std::floor((bbox.GetMinX() - autopt.x)/autocell.x + 0.5);
      OC_REAL8m xn1 =  std::ceil((bbox.GetMaxX() - autopt.x)/autocell.x - 0.5);
      xrange[0] = autopt.x + xn0*autocell.x;
      xrange[1] = autopt.x + xn1*autocell.x;
      OC_REAL8m yn0 = std::floor((bbox.GetMinY() - autopt.y)/autocell.y + 0.5);
      OC_REAL8m yn1 =  std::ceil((bbox.GetMaxY() - autopt.y)/autocell.y - 0.5);
      yrange[0] = autopt.y + yn0*autocell.y;
      yrange[1] = autopt.y + yn1*autocell.y;
      OC_REAL8m zn0 = std::floor((bbox.GetMinZ() - autopt.z)/autocell.z + 0.5);
      OC_REAL8m zn1 =  std::ceil((bbox.GetMaxZ() - autopt.z)/autocell.z - 0.5);
      zrange[0] = autopt.z + zn0*autocell.z;
      zrange[1] = autopt.z + zn1*autocell.z;
    }
  }

  // Allow override
  if(HasInitValue("xrange")) {
    GetRealVectorInitValue("xrange",2,xrange);
  }
  if(HasInitValue("yrange")) {
    GetRealVectorInitValue("yrange",2,yrange);
  }
  if(HasInitValue("zrange")) {
    GetRealVectorInitValue("zrange",2,zrange);
  }
  if(!world.CheckOrderSet(xrange[0],xrange[1],
			  yrange[0],yrange[1],
			  zrange[0],zrange[1])) {
    throw Oxs_ExtError(this,"One of [xyz]range in Specify block"
			 " is improperly ordered.");
  }
  bbox.Intersect(world); // Clip bbox as needed to fit inside world.
  VerifyAllInitArgsUsed();
}

Oxs_Box Oxs_ParallelepipedAtlas::ComputeParallelepipedExtents
(ThreeVector corner, ThreeVector u, ThreeVector v, ThreeVector w)
{
  OC_REAL8m xmin
    = corner.x + std::min(0.,u.x) + std::min(0.,v.x) + std::min(0.,w.x);
  OC_REAL8m ymin
    = corner.y + std::min(0.,u.y) + std::min(0.,v.y) + std::min(0.,w.y);
  OC_REAL8m zmin
    = corner.z + std::min(0.,u.z) + std::min(0.,v.z) + std::min(0.,w.z);

  OC_REAL8m xmax
    = corner.x + std::max(0.,u.x) + std::max(0.,v.x) + std::max(0.,w.x);
  OC_REAL8m ymax
    = corner.y + std::max(0.,u.y) + std::max(0.,v.y) + std::max(0.,w.y);
  OC_REAL8m zmax
    = corner.z + std::max(0.,u.z) + std::max(0.,v.z) + std::max(0.,w.z);

  Oxs_Box box;
  box.Set(xmin,xmax,ymin,ymax,zmin,zmax);
  return box;
}

OC_BOOL Oxs_ParallelepipedAtlas::GetRegionExtents
(OC_INDEX id,Oxs_Box &mybox) const
{ // If id is 0, sets mybox to world and returns 1.
  // if id is 1, sets mybox to  bbox and returns 1.
  // If id > 1, leaves mybox untouched and returns 0.
  if(id>=GetRegionCount()) return 0;
  if(id==0) {
    mybox = world;
  } else {
    mybox = bbox;
  }
  return 1;
}

OC_INDEX Oxs_ParallelepipedAtlas::GetRegionId
(const ThreeVector& point) const
{ // Returns the id number for the region containing point.
  // The return value is 0 if the point is not contained in
  // the parallelepiped, i.e., belongs to the "universe" region.
  ThreeVector offset = point - corner;
  OC_REAL8m au = offset * uproj;
  if(au<0 || au>1) return 0;  // Outside parallelepiped
  OC_REAL8m av = offset * vproj;
  if(av<0 || av>1) return 0;
  OC_REAL8m aw = offset * wproj;
  if(aw<0 || aw>1) return 0;
  return 1; // Inside parallelepiped.
}

OC_INDEX Oxs_ParallelepipedAtlas::GetRegionId
(const std::string& name) const
{ // Given a region id string (name), returns
  // the corresponding region id index.  If
  // "name" is not included in the atlas, then
  // -1 is returned.  Note: If name == "universe",
  // then the return value will be 0.
  if(name.compare(region_name)==0) return 1;
  if(name.compare("universe")==0) return 0;
  return -1;
}

OC_BOOL Oxs_ParallelepipedAtlas::GetRegionName
(OC_INDEX id,std::string& name) const
{ // Given an id number, fills in "name" with
  // the corresponding region id string.  Returns
  // 1 on success, 0 if id is invalid.  If id is 0,
  // then name is set to "universe", and the return
  // value is 1.
  name.erase();
  if(id>=GetRegionCount()) return 0;
  if(id==0) name = "universe";
  else      name = region_name;
  return 1;
}
