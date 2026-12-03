/* FILE: rectangularmesh.cc         -*-Mode: c++-*-
 *
 * Rectangular mesh, derived from Oxs_Mesh class.
 *
 */

#include <sstream>  // ostringstream

#include "nb.h"
#include "vf.h"
#include "atlas.h"
#include "meshvalue.h"
#include "oxsexcept.h"
#include "rectangularmesh.h"
#include "director.h"
#include "nb.h"
#include "energy.h"             // Needed to make MSVC++ 5 happy
#include "util.h"

// Oxs_Ext registration support
OXS_EXT_REGISTER(Oxs_RectangularMesh);
OXS_EXT_REGISTER(Oxs_PeriodicRectangularMesh);

/* End includes */

////////////////////////////////////////////////////////////////////////
/// Support for max angle routines.  See NOTES VI, 6-Sep-2012, p 71-73.
class OxsRectangularMeshAngle {
  // This (internal) class is used to store a representation of the
  // angle between two vectors.  It is designed so that setting and
  // order comparisons are quick; the radian angle (between 0 and pi)
  // can be extracted via the GetAngle() call, but GetAngle() is slow
  // and so shouldn't be called more often than necessary.
public:
  void Set(const ThreeVector& a, const ThreeVector& b) {
    OC_REAL8m dot = a*b;
    ThreeVector cross = a^b;
    sdotsq = dot * fabs(dot);
    crosssq = cross.MagSq();
  }
  void SetAngle(OC_REAL8m angle) {
    // Note: SetAngle(ang) == SetAngle(|ang|)
    OC_REAL8m dot = cos(angle);
    OC_REAL8m cross = sin(angle);
    sdotsq = dot*fabs(dot);
    crosssq = cross*cross;
  }
  OC_REAL8m GetAngle() {
    // Returns angle in radians, 0<= ang <= pi
    if(sdotsq < 0.0) {
      return Oc_Atan2(sqrt(crosssq),-1*sqrt(-1*sdotsq));
    }
    return Oc_Atan2(sqrt(crosssq),sqrt(sdotsq));
  }
  friend OC_BOOL operator<(const OxsRectangularMeshAngle&,
                           const OxsRectangularMeshAngle&);
  friend OC_BOOL operator>(const OxsRectangularMeshAngle&,
                           const OxsRectangularMeshAngle&);
  friend OC_BOOL operator==(const OxsRectangularMeshAngle&,
                            const OxsRectangularMeshAngle&);
  friend OC_BOOL operator!=(const OxsRectangularMeshAngle&,
                            const OxsRectangularMeshAngle&);
  // Constructors:
  OxsRectangularMeshAngle(const ThreeVector& a, const ThreeVector& b) {
    Set(a,b);
  }
  OxsRectangularMeshAngle(OC_REAL8m angle) {
    SetAngle(angle);
  }
  // Note: Use default destructor and assignment operator.
private:
  // For vectors a, b:
  OC_REAL8m crosssq;    // |axb|^2 (non-negative)
  OC_REAL8m sdotsq;   // (a*b).|a*b|  (signed)
};

OC_BOOL operator>(const OxsRectangularMeshAngle& a,
                  const OxsRectangularMeshAngle& b){
  return (a.crosssq * b.sdotsq > a.sdotsq * b.crosssq);
}
OC_BOOL operator<(const OxsRectangularMeshAngle& a,
                  const OxsRectangularMeshAngle& b){
  return (a.crosssq * b.sdotsq < a.sdotsq * b.crosssq);
}
OC_BOOL operator==(const OxsRectangularMeshAngle& a,
                 const OxsRectangularMeshAngle& b) {
  return (a.crosssq * b.sdotsq == a.sdotsq * b.crosssq);
}
OC_BOOL operator!=(const OxsRectangularMeshAngle& a,
                const OxsRectangularMeshAngle& b) {
  return !(a == b);
}

/////////////////////////////////////////////////////////////////////
// Oxs_CommonRectangularMesh
void Oxs_CommonRectangularMesh::InitScaling(const Oxs_Box& box)
{ // Constructor helper function.  Assumes cellsize is already set.
  if(cellsize.x<=0.0 || cellsize.y<=0.0 || cellsize.z<=0.0) {
    std::string msg = std::string("Invalid MIF input block detected for object ")
      + std::string(InstanceName());
    throw Oxs_ExtError(msg.c_str());
  }

  cellvolume=cellsize.x*cellsize.y*cellsize.z;

  OC_REAL8m xrange = box.GetMaxX() - box.GetMinX();
  OC_REAL8m yrange = box.GetMaxY() - box.GetMinY();
  OC_REAL8m zrange = box.GetMaxZ() - box.GetMinZ();
  if(xrange<=0. || yrange<=0. || zrange<=0.) {
    std::string msg = std::string("Invalid atlas range detected for object ")
      + std::string(InstanceName());
    throw Oxs_ExtError(msg.c_str());
  }

  base = ThreeVector(box.GetMinX()+cellsize.x/2.,
                     box.GetMinY()+cellsize.y/2.,
                     box.GetMinZ()+cellsize.z/2.);

  xdim = static_cast<OC_INDEX>(OC_ROUND(xrange/cellsize.x));
  ydim = static_cast<OC_INDEX>(OC_ROUND(yrange/cellsize.y));
  zdim = static_cast<OC_INDEX>(OC_ROUND(zrange/cellsize.z));
  if(xdim<1 || ydim<1 || zdim<1) {
    std::string msg
      = std::string("Invalid MIF input block detected for object ")
      + std::string(InstanceName())
      + std::string("; minimum range smaller than cell dimension.");
    throw Oxs_ExtError(msg.c_str());
  }

  // Overflow test; restrict to signed value range
  OC_INDEX testval = OC_INDEX((OC_UINDEX(1)<<(sizeof(OC_INDEX)*8-1))-1);
  /// Maximum allowed value; Assumes 2's complement arithmetic
  testval /= xdim;
  testval /= ydim;
  testval /= zdim;
  if(testval<1) {
    char buf[1024];
    Oc_Snprintf(buf,sizeof(buf),"Requested mesh size (%ld x %ld x %ld)"
                " has too many elements",(long)xdim,
                (long)ydim,(long)zdim);
    throw Oxs_ExtError(this,buf);
  }

  xydim = xdim*ydim;
  elementcount = xydim*zdim;

  if( fabs(xdim*cellsize.x - xrange) > 0.01*cellsize.x ||
      fabs(ydim*cellsize.y - yrange) > 0.01*cellsize.y ||
      fabs(zdim*cellsize.z - zrange) > 0.01*cellsize.z   ) {
    std::ostringstream msg;
    msg << std::string("Invalid MIF input block detected for object ")
        << std::string(InstanceName())
        << std::string(": range is not an integral multiple of cellsize.")
        << "\nxrange=" << xrange  << ", dx=" << cellsize.x
        << ", ratio=" << xrange/cellsize.x
        << "\nyrange=" << yrange  << ", dy=" << cellsize.y
        << ", ratio=" << yrange/cellsize.y
        << "\nzrange=" << zrange  << ", dz=" << cellsize.z
        << ", ratio=" << zrange/cellsize.z;
    throw Oxs_ExtError(msg.str());
  }

}

// Main constructor, for use by Specify command in MIF input file
Oxs_CommonRectangularMesh::Oxs_CommonRectangularMesh
(const char* name,     // Child instance id
 Oxs_Director* newdtr, // App director
 const char* argstr)   // MIF input block parameters
  : Oxs_Mesh(name,newdtr,argstr)
{
  // Process arguments
  cellsize = GetThreeVectorInitValue("cellsize");

  Oxs_OwnedPointer<Oxs_Atlas> atlas;
  OXS_GET_INIT_EXT_OBJECT("atlas",Oxs_Atlas,atlas);

  Oxs_Box box;
  atlas->GetWorldExtents(box);
  InitScaling(box);
}

// Secondary constructor; provides a function-level API
// for use by other Oxs_Ext objects.
Oxs_CommonRectangularMesh::Oxs_CommonRectangularMesh
(const char* name,     // Child instance id
 Oxs_Director* newdtr, // App director
 const char* argstr,   // MIF input block parameters
 const ThreeVector& in_cellsize,
 const Oxs_Box& range_box)
  : Oxs_Mesh(name,newdtr,argstr)
{
  cellsize = in_cellsize;
  InitScaling(range_box);
}


/////////////////////////////////////////////////////////////////////
// Constructor for internal use by MakeRefinedMesh member function.
Oxs_CommonRectangularMesh::Oxs_CommonRectangularMesh
(const char* name,     // Child instance id
 Oxs_Director* newdtr, // App director
 const ThreeVector& in_base,
 const ThreeVector& in_cellsize,
 OC_INDEX in_xdim,OC_INDEX in_ydim,OC_INDEX in_zdim)
  : Oxs_Mesh(name,newdtr),
    base(in_base),cellsize(in_cellsize),
    xdim(in_xdim),ydim(in_ydim),zdim(in_zdim)
{
  if(cellsize.x<=0.0 || cellsize.y<=0.0 || cellsize.z<=0.0) {
    std::string msg = std::string("Invalid cellsize data in constructor of"
                        " refined rectangular mesh object ")
      + std::string(InstanceName());
    throw Oxs_ExtError(msg.c_str());
  }
  cellvolume=cellsize.x*cellsize.y*cellsize.z;

  if(xdim<1 || ydim<1 || zdim<1) {
    std::string msg = std::string("Invalid x/y/zdim data in constructor of"
                        " refined rectangular mesh object ")
      + std::string(InstanceName());
    throw Oxs_ExtError(msg.c_str());
  }

  // Overflow test; restrict to signed value range
  OC_INDEX testval = OC_INDEX((OC_UINDEX(1)<<(sizeof(OC_INDEX)*8-1))-1);
  /// Maximum allowed value; Assumes 2's complement arithmetic
  testval /= xdim;
  testval /= ydim;
  testval /= zdim;
  if(testval<1) {
    char buf[1024];
    Oc_Snprintf(buf,sizeof(buf),"Requested refined mesh size"
                " (%lu x %lu x %lu)"
                " has too many elements",(unsigned long)xdim,
                (unsigned long)ydim,(unsigned long)zdim);
    throw Oxs_ExtError(this,buf);
  }

  xydim = xdim*ydim;
  elementcount = xydim*zdim;
}

void Oxs_CommonRectangularMesh::GetBoundingBox(Oxs_Box& bbox) const
{
  bbox.Set(base.x-cellsize.x/2., base.x-cellsize.x/2.+xdim*cellsize.x,
           base.y-cellsize.y/2., base.y-cellsize.y/2.+ydim*cellsize.y,
           base.z-cellsize.z/2., base.z-cellsize.z/2.+zdim*cellsize.z);
}

void
Oxs_CommonRectangularMesh::Center(OC_INDEX index,ThreeVector &location) const
{
#ifndef NDEBUG
  if(index>elementcount) {
    std::string msg = std::string("Index out of range "
      "(Oxs_CommonRectangularMesh::Location(OC_INDEX) const)");
    throw Oxs_ExtError(msg.c_str());
  }
#endif
  OC_INDEX iz = index/(xdim*ydim);  index -= iz*xdim*ydim;
  OC_INDEX iy = index/xdim;         index -= iy*xdim;
  OC_INDEX ix = index;
  location.Set(base.x+ix*cellsize.x,
               base.y+iy*cellsize.y,
               base.z+iz*cellsize.z);
  return;
}

OC_INDEX
Oxs_CommonRectangularMesh::FindNearestIndex(const ThreeVector& location) const
{ // Note: This code assumes cellsize.{x,y,z} are all > 0.
  ThreeVector pt = location - base;

  OC_INDEX ix=0;
  if(pt.x>0) {
    ix = static_cast<OC_INDEX>(OC_ROUND(pt.x / cellsize.x));
    if(ix>=xdim) ix = xdim-1;
  }

  OC_INDEX iy=0;
  if(pt.y>0) {
    iy = static_cast<OC_INDEX>(OC_ROUND(pt.y / cellsize.y));
    if(iy>=ydim) iy = ydim-1;
  }

  OC_INDEX iz=0;
  if(pt.z>0) {
    iz = static_cast<OC_INDEX>(OC_ROUND(pt.z / cellsize.z));
    if(iz>=zdim) iz = zdim-1;
  }

  return Index(ix,iy,iz);
}


OC_BOOL
Oxs_CommonRectangularMesh::GetNeighborPoint
(const ThreeVector& pt,
 OC_INDEX ngbr_index,
 ThreeVector& ngbr_pt) const
{ // Fills ngbr_pt with location of neighbor element indexed
  // by "ngbr_index", relative to pt.  Returns 1 if
  // ngbr_pt < number of neighbors (currently 6); otherwise
  // 0 is returned, in which case ngbr_pt is unchanged.
  // NB: ngbr_index is 0-based.
  if(ngbr_index>5) return 0;
  int sign = 1 - 2*(ngbr_index%2); // 0,2,4 => +1, 1,3,5 => -1
  ngbr_pt = pt;
  switch(ngbr_index/2) {
    case 0:  ngbr_pt.x += sign*cellsize.x; break;
    case 1:  ngbr_pt.y += sign*cellsize.y; break;
    default: ngbr_pt.z += sign*cellsize.z; break;
  }
  return 1;
}

OC_INDEX
Oxs_CommonRectangularMesh::BoundaryList
(const Oxs_Atlas& atlas,
 const std::string& region_name,
 const Oxs_ScalarField& bdry_surface,
 OC_REAL8m bdry_value,
 const std::string& bdry_side,
 std::vector<OC_INDEX> &BoundaryIndexList) const
{ // Boundary extraction.  Returns list (technically, an STL vector) of
  // indices for those elements inside base_region that have a neighbor
  // (in the 6 nearest ngbr sense) such that the first element lies on
  // one side (the "inside") of the surface specified by the
  // Oxs_ScalarField bdry_surface + bdry_value, and the neighbor lies on
  // the other (the "outside").  If the bdry_side argument is "<" or
  // "<=", then the "inside" of the surface is the set of those points x
  // for which bdry_surface.Value(x) < or <= (resp.) bdry_value. The
  // bdry_side arguments ">" and ">=" are treated analogously. For
  // backwards compatibility, "-" and "+" are accepted as synonyms for
  // <= and >=, respectively.
  // Return value is the number of entries in the export list.
  // NB: The tested neighbors may lie outside the mesh proper, allowing
  // elements on the edge of the mesh to be specified.
  BoundaryIndexList.clear();

  Oxs_Box world_box,work_box;
  GetBoundingBox(world_box);
  const OC_INDEX region_id = atlas.GetRegionId(region_name);
  if(region_id<0) {
    std::string msg=std::string("Region name ")
      + region_name
      + std::string(" not recognized by atlas ")
      + std::string(atlas.InstanceName())
      + std::string(" (Oxs_CommonRectangularMesh::BoundaryList() in object")
      + std::string(InstanceName())
      + std::string(").");
    msg += std::string("  Known regions:");
    std::vector<std::string> regions;
    atlas.GetRegionList(regions);
    for(unsigned int j=0;j<regions.size();++j) {
      msg += std::string("\n ");
      msg += regions[j];
    }
    throw Oxs_ExtError(msg);
  }
  atlas.GetRegionExtents(region_id,work_box);
  work_box.Intersect(world_box); // work_box contains extents of
  /// base_region contained inside mesh
  OC_INDEX ixstart = OC_INDEX(ceil((work_box.GetMinX()-base.x)/cellsize.x));
  OC_INDEX iystart = OC_INDEX(ceil((work_box.GetMinY()-base.y)/cellsize.y));
  OC_INDEX izstart = OC_INDEX(ceil((work_box.GetMinZ()-base.z)/cellsize.z));
  OC_INDEX ixstop = OC_INDEX(floor((work_box.GetMaxX()-base.x)/cellsize.x))+1;
  OC_INDEX iystop = OC_INDEX(floor((work_box.GetMaxY()-base.y)/cellsize.y))+1;
  OC_INDEX izstop = OC_INDEX(floor((work_box.GetMaxZ()-base.z)/cellsize.z))+1;

  // Check sign
  enum BdrySide { INVALID, LT, LE, GE, GT };
  BdrySide side_check = INVALID;
  if(bdry_side.compare("<")==0)       side_check = LT;
  else if(bdry_side.compare("<=")==0) side_check = LE;
  else if(bdry_side.compare(">=")==0) side_check = GE;
  else if(bdry_side.compare(">")==0)  side_check = GT;
  else if(bdry_side.compare("+")==0)  side_check = GE;
  else if(bdry_side.compare("-")==0)  side_check = LE;
  else {
    std::string msg=std::string("Invalid boundary side representation: ")
      + bdry_side
      + std::string("  Should be one of <, <=, >=, or >.")
      + std::string(" (Oxs_CommonRectangularMesh::BoundaryList() in object")
      + std::string(InstanceName())
      + std::string(")");
    throw Oxs_ExtError(msg.c_str());
  }
  const int check_sign = (side_check == LT || side_check == LE ? -1 : 1);
  const int equal_check = (side_check == LE || side_check == GE ?  1 : 0);

  OC_INDEX ixsize = ixstop-ixstart;
  for(OC_INDEX iz=izstart;iz<izstop;iz++) {
    for(OC_INDEX iy=iystart;iy<iystop;iy++) {
      OC_INDEX row_index = Index(ixstart,iy,iz);
      ThreeVector pt;
      Center(row_index,pt);
      for(OC_INDEX i=0; i<ixsize; ++i,pt.x+=cellsize.x) {
        if(check_sign*(bdry_surface.Value(pt)-bdry_value)<0 ||
           (!equal_check && bdry_surface.Value(pt) == bdry_value)) {
          continue; // basept on wrong side of boundary
        }
        if(atlas.GetRegionId(pt) != region_id) {
          continue; // Point not in specified region
        }
        OC_INDEX ngbr_index=0;
        ThreeVector ngbr_pt;
        while(GetNeighborPoint(pt,ngbr_index++,ngbr_pt)) {
          if(check_sign*(bdry_surface.Value(ngbr_pt)-bdry_value)<0 ||
             (!equal_check && bdry_surface.Value(ngbr_pt) == bdry_value)) {
            // Neighbor on "other" side of boundary
            BoundaryIndexList.push_back(row_index+i);
            break;  // Don't include pt more than once
          }
        }
      }
    }
  }
  return static_cast<OC_INDEX>(BoundaryIndexList.size());
}


////////////////////////////////////////////////////////////////////
// Geometry string from common rectangular mesh interface.
std::string Oxs_CommonRectangularMesh::GetGeometryString() const {
  char buf[1024];
  Oc_Snprintf(buf,sizeof(buf),"%ld x %ld x %ld = %ld cells",
              (long)xdim,(long)ydim,(long)zdim,(long)Size());
  return std::string(buf);
}

/////////////////////////////////////////////////////////////////
// Vf_Ovf20_MeshNodes interface function DumpGeometry.
void Oxs_CommonRectangularMesh::DumpGeometry
(Vf_Ovf20FileHeader& header,
 Vf_Ovf20_MeshType type) const
{
  if(type == Vf_Ovf20_MeshType::vf_ovf20mesh_irregular) {
    DumpIrregGeometry(header);
    header.xstepsize.Set(cellsize.x);
    header.ystepsize.Set(cellsize.y);
    header.zstepsize.Set(cellsize.z);
    if(!header.IsValidGeom()) {
      std::string msg=std::string("Invalid header (irregular mesh type) in"
                        " Oxs_CommonRectangularMesh::DumpGeometry()"
                        " in object ")
        + std::string(InstanceName());
      throw Oxs_ExtError(msg.c_str());
    }
    return;
  }

  if(type != Vf_Ovf20_MeshType::vf_ovf20mesh_rectangular) {
    std::string msg=std::string("Unrecognized mesh type request in"
                      " Oxs_CommonRectangularMesh::DumpGeometry()"
                      " in object ")
      + std::string(InstanceName());
    throw Oxs_ExtError(msg.c_str());
  }

  header.meshtype.Set(Vf_Ovf20_MeshType::vf_ovf20mesh_rectangular);
  header.meshunit.Set(std::string("m"));

  { // Include mesh description, if any. For periodic meshes this
    // indicates the periodic directions.
    std::string mesh_description = GetMeshDescription();
    if(mesh_description.size()>0) {
      header.desc.Set(mesh_description);
    }
  }

  Oxs_Box bbox;
  GetBoundingBox(bbox);
  header.xmin.Set(bbox.GetMinX());
  header.ymin.Set(bbox.GetMinY());
  header.zmin.Set(bbox.GetMinZ());
  header.xmax.Set(bbox.GetMaxX());
  header.ymax.Set(bbox.GetMaxY());
  header.zmax.Set(bbox.GetMaxZ());

  header.xbase.Set(base.x);
  header.ybase.Set(base.y);
  header.zbase.Set(base.z);
  header.xnodes.Set(xdim);
  header.ynodes.Set(ydim);
  header.znodes.Set(zdim);
  header.xstepsize.Set(cellsize.x);
  header.ystepsize.Set(cellsize.y);
  header.zstepsize.Set(cellsize.z);

  if(!header.IsValidGeom()) {
    std::string msg=std::string("Invalid header (rectangular mesh type) in"
                      " Oxs_CommonRectangularMesh::DumpGeometry()"
                      " in object ")
      + std::string(InstanceName());
    throw Oxs_ExtError(msg.c_str());
  }
}

//////////////////////////////////////////////////////////////////////
// Conversion routines from Vf_Mesh to Oxs_MeshValue<ThreeVector>.
// IsCompatible returns true iff vfmesh is a Vf_GridVec with
//   dimensions identical to those of *this.
// NB: IsCompatible only compares the mesh dimensions, not the
//   underlying physical scale, or the cell aspect ratios.  Do
//   we want to include such a check?, or is it more flexible
//   to leave it out?
// FillMeshValueExact copies the vector field held in vfmesh to the
//   export Oxs_MeshValue<ThreeVector> vec.  This routine throws
//   an exception on error, the primary cause of which is that
//   vfmesh is not compatible with *this.  In other words, if you
//   don't want to catch the exception, call IsCompatible first.
//   The "Exact" in the name refers to the requirement that the
//   dimensions on vfmesh exactly match those of *this.

OC_BOOL Oxs_CommonRectangularMesh::IsCompatible(const Vf_Mesh<OC_REAL8>* vfmesh) const
{
  const Vf_GridVec<OC_REAL8>* gridmesh
    = dynamic_cast< const Vf_GridVec<OC_REAL8>* >(vfmesh);
  if(gridmesh==nullptr) return 0;

  OC_INDEX isize,jsize,ksize;
  gridmesh->GetSpatialDimensions(isize,jsize,ksize);
  if(xdim != isize ||
     ydim != jsize ||
     zdim != ksize   ) {
    return 0;
  }

  return 1;
}

void Oxs_CommonRectangularMesh::FillMeshValueExact
(const Vf_Mesh<OC_REAL8>* vfmesh,
 Oxs_MeshValue<ThreeVector>& vec) const
{
  const Vf_GridVec<OC_REAL8>* gridmesh
    = dynamic_cast<const Vf_GridVec<OC_REAL8>*>(vfmesh);
  if(gridmesh==NULL || !IsCompatible(vfmesh)) {
    throw Oxs_ExtError(this,
        "Incompatible Vf_Mesh import to"
        " FillMeshValue(const Vf_Mesh*,"
        " Oxs_MeshValue<ThreeVector>&)");
  }
  vec.AdjustSize(this);

  // Both Oxs_CommonRectangularMesh and Vf_GridVec access with the
  // x-dimension index changing fastest, z-dimension index changing
  // slowest.
  OC_INDEX i,j,k;
  OC_REAL8m scale = gridmesh->GetValueMultiplier();
  if(scale==1.0) { // Common case?
    for(k=0;k<zdim;++k) for(j=0;j<ydim;++j) for(i=0;i<xdim;++i) {
      const Nb_Vec3<OC_REAL8> nbvec = gridmesh->FetchThree(i,j,k);
      vec[Index(i,j,k)].Set(nbvec.x,nbvec.y,nbvec.z);
    }
  } else {
    for(k=0;k<zdim;++k) for(j=0;j<ydim;++j) for(i=0;i<xdim;++i) {
      const Nb_Vec3<OC_REAL8> nbvec = gridmesh->FetchThree(i,j,k);
      vec[Index(i,j,k)].Set(scale*nbvec.x,
                            scale*nbvec.y,
                            scale*nbvec.z);
    }
  }
}


//////////////////////////////////////////////////////////////////////
// Volume summing routines.  This have advantage over the generic
// in that for Oxs_CommonRectangularMesh all cells have same volume.
OC_REAL8m Oxs_CommonRectangularMesh::VolumeSum
(const Oxs_MeshValue<OC_REAL8m>& scalar) const
{
  if(!scalar.CheckMesh(this)) {
    throw Oxs_ExtError(this,
                         "Incompatible scalar array import to"
                         " VolumeSum(const Oxs_MeshValue<OC_REAL8m>&)");
  }
  const OC_INDEX size=Size();
  OC_REAL8m sum=0.0;
  for(OC_INDEX i=0;i<size;i++) sum += scalar[i];
  sum *= cellvolume;
  return sum;
}

ThreeVector Oxs_CommonRectangularMesh::VolumeSum
(const Oxs_MeshValue<ThreeVector>& vec) const
{
  if(!vec.CheckMesh(this)) {
    throw Oxs_ExtError(this,
                         "Incompatible import array to"
                         " VolumeSum(const Oxs_MeshValue<ThreeVector>&)");
  }
  const OC_INDEX size=Size();
  ThreeVector sum(0.,0.,0.);
  for(OC_INDEX i=0;i<size;i++) sum += vec[i] ;
  sum *= cellvolume;
  return sum;
}

ThreeVector Oxs_CommonRectangularMesh::VolumeSum
(const Oxs_MeshValue<ThreeVector>& vec,
 const Oxs_MeshValue<OC_REAL8m>& scale
 ) const
{
  if(!vec.CheckMesh(this) || !scale.CheckMesh(this)) {
    throw Oxs_ExtError(this,
                         "Incompatible import array to"
                         " VolumeSum(const Oxs_MeshValue<ThreeVector>&,"
                         " const Oxs_MeshValue<OC_REAL8m>& scale)");
  }
  const OC_INDEX size=Size();
  ThreeVector sum(0.,0.,0.);
  for(OC_INDEX i=0;i<size;i++) {
    sum +=  scale[i] * vec[i];
  }
  sum *= cellvolume;
  return sum;
}


OC_REAL8m Oxs_CommonRectangularMesh::VolumeSumXp
(const Oxs_MeshValue<OC_REAL8m>& scalar) const
{
  if(!scalar.CheckMesh(this)) {
    throw Oxs_ExtError(this,
                         "Incompatible scalar array import to"
                         " VolumeSumXp(const Oxs_MeshValue<OC_REAL8m>&)");
  }

  Nb_Xpfloat sum=0.;
  const OC_INDEX size=Size();
  for(OC_INDEX i=0;i<size;i++) sum += scalar[i];
  sum *= cellvolume;
  return sum.GetValue();
}

ThreeVector Oxs_CommonRectangularMesh::VolumeSumXp
(const Oxs_MeshValue<ThreeVector>& vec) const
{
  if(!vec.CheckMesh(this)) {
    throw Oxs_ExtError(this,
                         "Incompatible import array to"
                         " VolumeSumXp(const Oxs_MeshValue<ThreeVector>&)");
  }

  Nb_Xpfloat sum_x=0.,sum_y=0.,sum_z=0.;
  const OC_INDEX size=Size();
  for(OC_INDEX i=0;i<size;i++) {
    sum_x += vec[i].x;
    sum_y += vec[i].y;
    sum_z += vec[i].z;
  }
  sum_x *= cellvolume;
  sum_y *= cellvolume;
  sum_z *= cellvolume;
  return ThreeVector(sum_x.GetValue(),sum_y.GetValue(),sum_z.GetValue());
}

ThreeVector Oxs_CommonRectangularMesh::VolumeSumXp
(const Oxs_MeshValue<ThreeVector>& vec,
 const Oxs_MeshValue<OC_REAL8m>& scale
 ) const
{
  if(!vec.CheckMesh(this) || !scale.CheckMesh(this)) {
    throw Oxs_ExtError(this,
                         "Incompatible import array to"
                         " VolumeSumXp(const Oxs_MeshValue<ThreeVector>&,"
                         " const Oxs_MeshValue<OC_REAL8m>& scale)");
  }

  Nb_Xpfloat sum_x=0.,sum_y=0.,sum_z=0.;
  const OC_INDEX size=Size();
  for(OC_INDEX i=0;i<size;i++) {
    OC_REAL8m wgt = scale[i];
    sum_x += wgt*vec[i].x;
    sum_y += wgt*vec[i].y;
    sum_z += wgt*vec[i].z;
  }
  sum_x *= cellvolume;
  sum_y *= cellvolume;
  sum_z *= cellvolume;
  return ThreeVector(sum_x.GetValue(),sum_y.GetValue(),sum_z.GetValue());
}



/////////////////////////////////////////////////////////////////////
// Oxs_RectangularMesh  (non-periodic)

// Main constructor, for use by Specify command in MIF input file
Oxs_RectangularMesh::Oxs_RectangularMesh
(const char* name,     // Child instance id
 Oxs_Director* newdtr, // App director
 const char* argstr)   // MIF input block parameters
  : Oxs_CommonRectangularMesh(name,newdtr,argstr)
{
  VerifyAllInitArgsUsed();
}

void Oxs_RectangularMesh::MakeRefinedMesh
(const char* name,
 OC_INDEX refine_x,OC_INDEX refine_y,OC_INDEX refine_z,
 Oxs_OwnedPointer<Oxs_RectangularMesh>& out_mesh) const
{
  if(refine_x<1 || refine_y<1 || refine_z<1) {
    char buf[1024];
    Oc_Snprintf(buf,sizeof(buf),"Invalid refinment request:"
                " (%lu x %lu x %lu)"
                " All refinement values must be >=1;"
                " Error in MakeRefinedMesh function in"
                " rectangular mesh object ",
                (unsigned long)refine_x,
                (unsigned long)refine_y,
                (unsigned long)refine_z);
    std::string msg = std::string(buf) + std::string(InstanceName());
    throw Oxs_ExtError(msg.c_str());
  }
  ThreeVector new_cellsize = GetCellsize();
  new_cellsize.x /= static_cast<OC_REAL8m>(refine_x);
  new_cellsize.y /= static_cast<OC_REAL8m>(refine_y);
  new_cellsize.z /= static_cast<OC_REAL8m>(refine_z);

  ThreeVector new_base = GetBase();
  new_base.Accum(-0.5,GetCellsize());
  new_base.Accum( 0.5,new_cellsize);

  Oxs_RectangularMesh *refined_mesh
    = new Oxs_RectangularMesh(name,director,new_base,new_cellsize,
                              refine_x*DimX(),
                              refine_y*DimY(),
                              refine_z*DimZ());

  out_mesh.SetAsOwner(refined_mesh);
}

// Max angle routine.  This routine returns the maximum angle
// between neighboring vectors across the mesh, for all
// those vectors for which the corresponding entry in zero_check
// is non-zero.
OC_REAL8m Oxs_RectangularMesh::MaxNeighborAngle
(const Oxs_MeshValue<ThreeVector>& vec,
 const Oxs_MeshValue<OC_REAL8m>& zero_check,
 OC_INDEX node_start,OC_INDEX node_stop) const
{
  if(!vec.CheckMesh(this)) {
    throw Oxs_ExtError(this,
                  "Incompatible import array to"
                  " MaxNeighborAngle(const Oxs_MeshValue<ThreeVector>&,"
                  " const Oxs_MeshValue<OC_REAL8m>& scale)");
  }
  if(Size()<2) return 0.0;

  OxsRectangularMeshAngle maxangX(0.0); // 0.0 is min possible angle
  OxsRectangularMeshAngle maxangY(0.0);
  OxsRectangularMeshAngle maxangZ(0.0);

  const OC_INDEX dimx = DimX();  // For convenience
  const OC_INDEX dimy = DimY();  // For convenience
  const OC_INDEX dimz = DimZ();  // For convenience
  const OC_INDEX dimxy = dimx*dimy;

  OC_INDEX ix,iy,iz;
  GetCoords(node_start,ix,iy,iz);

  for(OC_INDEX index=node_start;index<node_stop;++index) {
    if(zero_check[index]!=0.0) {
      if(ix+1<dimx && zero_check[index+1]!=0.0) {
        OxsRectangularMeshAngle test(vec[index],vec[index+1]);
        if(test>maxangX) maxangX = test;
      }
      if(iy+1<dimy && zero_check[index+dimx]!=0.0) {
        OxsRectangularMeshAngle test(vec[index],vec[index+dimx]);
        if(test>maxangY) maxangY = test;
      }
      if(iz+1<dimz && zero_check[index+dimxy]!=0.0) {
        OxsRectangularMeshAngle test(vec[index],vec[index+dimxy]);
        if(test>maxangZ) maxangZ = test;
      }
    }
    if(++ix >= dimx) {
      ix=0;
      if(++iy >= dimy) {
        iy=0; ++iz;
      }
    }
  }

  if(maxangY > maxangX) maxangX = maxangY;
  if(maxangZ > maxangX) maxangX = maxangZ;

  return maxangX.GetAngle();
}

/////////////////////////////////////////////////////////////////////
// Oxs_PeriodicRectangularMesh

// Main constructor, for use by Specify command in MIF input file
Oxs_PeriodicRectangularMesh::Oxs_PeriodicRectangularMesh
(const char* name,     // Child instance id
 Oxs_Director* newdtr, // App director
 const char* argstr)   // MIF input block parameters
  : Oxs_CommonRectangularMesh(name,newdtr,argstr),
    xperiodic(0),yperiodic(0),zperiodic(0)
{
  // Periodic boundary selection.
  std::string periodic = GetStringInitValue("periodic");
  int badbits=0;
  for(size_t i=0;i<periodic.size();++i) {
    switch(tolower(periodic[i])) {
    case 'x': xperiodic=1; break;
    case 'y': yperiodic=1; break;
    case 'z': zperiodic=1; break;
    default:  ++badbits; break;
    }
  }
  if(badbits>0) {
    std::string msg=std::string("Invalid periodic request string: ")
      + periodic
      + std::string("\n Should be a non-empty subset of \"xyz\".");
    throw Oxs_ExtError(this,msg.c_str());
  }
  if(xperiodic+yperiodic+zperiodic==0) {
    std::string msg=std::string("Invalid periodic request string ---"
                      " no periodic directions requested. "
                      " For non-periodic systems use"
                      " Oxs_RectangularMesh.");
    throw Oxs_ExtError(this,msg.c_str());
  }

  VerifyAllInitArgsUsed();
}

// Max angle routine.  This routine returns the maximum angle
// between neighboring vectors across the mesh, for all
// those vectors for which the corresponding entry in zero_check
// is non-zero.
OC_REAL8m Oxs_PeriodicRectangularMesh::MaxNeighborAngle
(const Oxs_MeshValue<ThreeVector>& vec,
 const Oxs_MeshValue<OC_REAL8m>& zero_check,
 OC_INDEX node_start,OC_INDEX node_stop) const
{
  if(!vec.CheckMesh(this)) {
    throw Oxs_ExtError(this,
                  "Incompatible import array to"
                  " MaxNeighborAngle(const Oxs_MeshValue<ThreeVector>&,"
                  " const Oxs_MeshValue<OC_REAL8m>& scale)");
  }
  if(Size()<2) return 0.0;

  OxsRectangularMeshAngle maxangX(0.0); // 0.0 is min possible angle
  OxsRectangularMeshAngle maxangY(0.0);
  OxsRectangularMeshAngle maxangZ(0.0);

  const OC_INDEX dimx = DimX();  // For convenience
  const OC_INDEX dimy = DimY();  // For convenience
  const OC_INDEX dimz = DimZ();  // For convenience
  const OC_INDEX dimxy = dimx*dimy;
  const OC_INDEX zwrap = (dimz-1)*dimxy;

  OC_INDEX ix,iy,iz;
  GetCoords(node_start,ix,iy,iz);

  for(OC_INDEX index=node_start;index<node_stop;++index) {
    if(zero_check[index]!=0.0) {
      if(ix+1<dimx) {
        if(zero_check[index+1]!=0.0) {
          OxsRectangularMeshAngle test(vec[index],vec[index+1]);
          if(test>maxangX) maxangX = test;
        }
      } else if(xperiodic && zero_check[index+1-dimx]!=0) {
        OxsRectangularMeshAngle test(vec[index],vec[index+1-dimx]);
        if(test>maxangX) maxangX = test;
      }
      if(iy+1<dimy) {
        if(zero_check[index+dimx]!=0.0) {
          OxsRectangularMeshAngle test(vec[index],vec[index+dimx]);
          if(test>maxangY) maxangY = test;
        }
      } else if(yperiodic && zero_check[index+dimx-dimxy]!=0) {
        OxsRectangularMeshAngle test(vec[index],vec[index+dimx-dimxy]);
        if(test>maxangY) maxangY = test;
      }
      if(iz+1<dimz) {
        if(zero_check[index+dimxy]!=0.0) {
          OxsRectangularMeshAngle test(vec[index],vec[index+dimxy]);
          if(test>maxangZ) maxangZ = test;
        }
      } else if(zperiodic && zero_check[index-zwrap]!=0) {
        OxsRectangularMeshAngle test(vec[index],vec[index-zwrap]);
        if(test>maxangZ) maxangZ = test;
      }
    }
    if(++ix >= dimx) {
      ix=0;
      if(++iy >= dimy) {
        iy=0; ++iz;
      }
    }
  }
  if(maxangY > maxangX) maxangX = maxangY;
  if(maxangZ > maxangX) maxangX = maxangZ;
  return maxangX.GetAngle();
}
