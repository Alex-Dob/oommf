/* FILE: mesh.cc                 -*-Mode: c++-*-
 *
 * Abstract Oxs_Mesh class, derives from Oxs_Ext and Oxs_Lock classes.
 *
 */

#include <string>

#include "mesh.h"
#include "meshvalue.h"
#include "oxsexcept.h"
#include "vf.h"

/* End includes */


////////////////////////////////////////////////////////////////////////
// Oxs_Mesh (generic mesh) class

// Constructors
Oxs_Mesh::Oxs_Mesh
( const char* name,     // Child instance id
  Oxs_Director* newdtr  // App director
  ) : Oxs_Ext(name,newdtr)
{}

Oxs_Mesh::Oxs_Mesh
( const char* name,     // Child instance id
  Oxs_Director* newdtr, // App director
  const char* argstr    // MIF block argument string
  ) : Oxs_Ext(name,newdtr,argstr)
{}

///////////////////////////////////////////////////////////////////////
// DEPRECATED DEPRECATED DEPRECATED DEPRECATED DEPRECATED DEPRECATED //
// WriteOvfFile is deprecated. New code should use                   //
// Oxs_MeshValueOutputField() instead.                               //
void Oxs_Mesh::WriteOvfFile
(const char* filename,  // Name of output file
 OC_BOOL headers,          // If false, then output only raw data
 const char* title,     // Long filename or title
 const char* desc,      // Description to embed in output file
 const char* valueunit, // Field units, such as "A/m".
 const char* meshtype,  // Either "rectangular" or "irregular"
 const char* datatype,  // Either "binary" or "text"
 const char* precision, // For binary, "4" or "8";
 ///  for text, a printf-style format
 const Oxs_MeshValue<ThreeVector>* vec) const
{
  std::vector<std::string> vf_labels(3,std::string(""));
  std::vector<std::string> vf_units(3,std::string(valueunit));
  Vf_Ovf20_MeshType vf_meshtype = Vf_Ovf20_MeshType::vf_ovf20mesh_invalid;
  if(strcmp(meshtype,"rectangular")==0) {
    vf_meshtype = Vf_Ovf20_MeshType::vf_ovf20mesh_rectangular;
  } else if(strcmp(meshtype,"irregular")==0) {
    vf_meshtype = Vf_Ovf20_MeshType::vf_ovf20mesh_irregular;
  } else {
    OXS_THROW(Oxs_BadCode,"Unrecognized MeshType");
  }

  Vf_OvfDataStyle vf_datastyle = Vf_OvfDataStyle::vf_oinvalid;
  const char* textfmt = nullptr; // Active iff datastyle==vf_oascii
  if(strcmp(datatype,"binary")==0) {
    if(precision == nullptr) {
      std::string emsg = "Oxs_Mesh::WriteOvfFile:"
        " Requested binary output precision"
        " is a nullptr.  Should be one of"
        " \"8\" or \"4\"";
      OXS_THROW(Oxs_BadUserInput,emsg);
    }
    if(strcmp(precision,"4")==0) {
      vf_datastyle = Vf_OvfDataStyle::vf_obin4;
    } else if(strcmp(precision,"8")==0) {
      vf_datastyle = Vf_OvfDataStyle::vf_obin8;
    } else {
      std::string emsg = "Oxs_Mesh::WriteOvfFile:"
        " Requested binary output format type \"";
      emsg += precision;
      emsg += "\" is not recognized.  Should be one of"
              " \"8\" or \"4\"";
      OXS_THROW(Oxs_BadUserInput,emsg);
    }
  } else if(strcmp(datatype,"text")==0) {
    if(precision == nullptr || strlen(precision)==0) {
      textfmt = "%.16e";  // Default format string
    } else {
      textfmt = precision;
    }
  } else {
    std::string emsg = std::string("Oxs_Mesh::WriteOvfFile:"
                                   " Requested output format type \"")
      + datatype
      + std::string("\" is not recognized.  Should be either"
                    " \"binary\" or \"text\"");
    OXS_THROW(Oxs_BadUserInput,emsg);
  }
  Vf_OvfFileVersion ovf_version = Vf_OvfFileVersion::vf_ovf_10;

  Oxs_MeshValueOutputField(filename,headers,title,desc,
                           vf_labels,vf_units,vf_meshtype,
                           vf_datastyle,textfmt,this,
                           vec,ovf_version);
}
// WriteOvfFile is deprecated. New code should use                   //
// Oxs_MeshValueOutputField() instead.                               //
// DEPRECATED DEPRECATED DEPRECATED DEPRECATED DEPRECATED DEPRECATED //
///////////////////////////////////////////////////////////////////////


/////////////////////////////////////////////////////////////////
// Helper function for Vf_Ovf20_MeshNodes interface function
// DumpGeometry.
void Oxs_Mesh::DumpIrregGeometry(Vf_Ovf20FileHeader& header) const
{
  header.meshtype.Set(Vf_Ovf20_MeshType::vf_ovf20mesh_irregular);
  header.meshunit.Set(std::string("m"));

  Oxs_Box bbox;
  GetBoundingBox(bbox);
  header.xmin.Set(bbox.GetMinX());
  header.ymin.Set(bbox.GetMinY());
  header.zmin.Set(bbox.GetMinZ());
  header.xmax.Set(bbox.GetMaxX());
  header.ymax.Set(bbox.GetMaxY());
  header.zmax.Set(bbox.GetMaxZ());

  header.pointcount.Set(Size());

  if(!header.IsValidGeom()) {
    throw Oxs_ExtError(this,"Invalid header");
  }
}

////////////////////////////////////////////////////////////////////
// Default geometry string from generic Oxs_Mesh interface.
std::string Oxs_Mesh::GetGeometryString() const {
  char buf[1024];
  Oc_Snprintf(buf,sizeof(buf),"%ld cells",(long)Size());
  return std::string(buf);
}

////////////////////////////////////////////////////////////////////
// Default volume summing routines using generic Oxs_Mesh interface.
OC_REAL8m
Oxs_Mesh::VolumeSum(const Oxs_MeshValue<OC_REAL8m>& scalar) const
{
  if(!scalar.CheckMesh(this)) {
    throw Oxs_ExtError(this,
			 "Incompatible scalar array import to"
			 " VolumeSum(const Oxs_MeshValue<OC_REAL8m>&)");
  }
  const OC_INDEX size=Size();
  OC_REAL8m sum=0.0;
  for(OC_INDEX i=0;i<size;i++) {
    sum += scalar[i] * Volume(i);
  }
  return sum;
}

ThreeVector
Oxs_Mesh::VolumeSum(const Oxs_MeshValue<ThreeVector>& vec) const
{
  if(!vec.CheckMesh(this)) {
    throw Oxs_ExtError(this,
			 "Incompatible import array to"
			 " VolumeSum(const Oxs_MeshValue<ThreeVector>&)");
  }
  const OC_INDEX size=Size();
  ThreeVector sum(0.,0.,0.);
  for(OC_INDEX i=0;i<size;i++) {
    sum +=  Volume(i) * vec[i] ;
  }
  return sum;
}

ThreeVector
Oxs_Mesh::VolumeSum(const Oxs_MeshValue<ThreeVector>& vec,
		    const Oxs_MeshValue<OC_REAL8m>& scale) const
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
    sum +=  ( (Volume(i) * scale[i]) * vec[i] );
  }
  return sum;
}

OC_REAL8m
Oxs_Mesh::VolumeSumXp(const Oxs_MeshValue<OC_REAL8m>& scalar) const
{
  if(!scalar.CheckMesh(this)) {
    throw Oxs_ExtError(this,
			 "Incompatible scalar array import to"
			 " VolumeSumXp(const Oxs_MeshValue<OC_REAL8m>&)");
  }

  Nb_Xpfloat sum=0.;
  const OC_INDEX size=Size();
  for(OC_INDEX i=0;i<size;i++) {
    sum += scalar[i] * Volume(i);
  }

  return sum.GetValue();
}

ThreeVector
Oxs_Mesh::VolumeSumXp(const Oxs_MeshValue<ThreeVector>& vec) const
{
  if(!vec.CheckMesh(this)) {
    throw Oxs_ExtError(this,
			 "Incompatible import array to"
			 " VolumeSumXp(const Oxs_MeshValue<ThreeVector>&)");
  }

  Nb_Xpfloat sum_x=0.,sum_y=0.,sum_z=0.;
  const OC_INDEX size=Size();
  for(OC_INDEX i=0;i<size;i++) {
    OC_REAL8m vol = Volume(i);
    sum_x += vol*vec[i].x;
    sum_y += vol*vec[i].y;
    sum_z += vol*vec[i].z;
  }

  return ThreeVector(sum_x.GetValue(),sum_y.GetValue(),sum_z.GetValue());
}

ThreeVector
Oxs_Mesh::VolumeSumXp(const Oxs_MeshValue<ThreeVector>& vec,
		      const Oxs_MeshValue<OC_REAL8m>& scale) const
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
    OC_REAL8m mult = Volume(i) * scale[i];
    sum_x += mult*vec[i].x;
    sum_y += mult*vec[i].y;
    sum_z += mult*vec[i].z;
  }

  return ThreeVector(sum_x.GetValue(),sum_y.GetValue(),sum_z.GetValue());
}

