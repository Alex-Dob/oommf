/* FILE: meshvalue.cc                 -*-Mode: c++-*-
 *
 * Oxs_MeshValue templated class, intended for use with the
 * Oxs_Mesh family.
 *
 */

#include "meshvalue.h"

/* End includes */

// Routines for Oxs_MeshValue<OC_REAL8m> output
void Oxs_MeshValueOutputField
(Tcl_Channel channel,    // Output channel
 OC_BOOL do_headers,     // If false, then output only raw data
 const char* title,      // Long filename or title
 const char* desc,       // Description to embed in output file
 const std::vector<std::string>& valuelabels, // Value label,
                                      /// e.g. "Exchange energy density"
 const std::vector<std::string>& valueunits,  // Value units,
                                      /// such as "J/m^3".
 Vf_Ovf20_MeshType meshtype,   // Either rectangular or irregular
 Vf_OvfDataStyle datastyle,   // vf_oascii, vf_obin4, or vf_obin8
 const char* textfmt,  // vf_oascii output only, printf-style format
 const Vf_Ovf20_MeshNodes* mesh,    // Mesh
 const Oxs_MeshValue<OC_REAL8m>* val,  // Scalar array
 Vf_OvfFileVersion ovf_version)
{
  Vf_Ovf20FileHeader fileheader;

  // Fill header
  mesh->DumpGeometry(fileheader,meshtype);
  fileheader.title.Set(std::string(title));
  fileheader.valuedim.Set(1);  // Scalar field
  fileheader.valuelabels.Set(valuelabels);
  fileheader.valueunits.Set(valueunits);
  std::string description = desc;
  if(fileheader.desc.IsSet()) {
    // DumpGeometry adds a mesh decription, if any, to fileheader.
    // Append this to import desc.
    if(description.size()>0) description += "\n";
    description += fileheader.desc.Value();
    fileheader.desc.Clear(); // Safety against overwrite checks
  }
  fileheader.desc.Set(description);
  fileheader.ovfversion = ovf_version;
  if(!fileheader.IsValid()) {
    OXS_THROW(Oxs_ProgramLogicError,"Oxs_MeshValueOutputField(T=OC_REAL8m)"
              " failed to create a valid OVF fileheader.");
  }

  // Write header
  if(do_headers) {
    fileheader.WriteHeader(channel);
  }

  // Write data
  Vf_Ovf20VecArrayConst data_info(1,val->Size(),val->GetPtr());
  fileheader.WriteData(channel,datastyle,textfmt,mesh,
                       data_info,!do_headers);
}

// For Oxs_MeshValue<ThreeVector> output
void Oxs_MeshValueOutputField
(Tcl_Channel channel,    // Output channel
 OC_BOOL do_headers,        // If false, then output only raw data
 const char* title,      // Long filename or title
 const char* desc,       // Description to embed in output file
 const std::vector<std::string>& valuelabels, // Value label,
                                      /// e.g. "Exchange energy density"
 const std::vector<std::string>& valueunits,  // Value units,
                                      /// such as "J/m^3".
 Vf_Ovf20_MeshType meshtype,   // Either rectangular or irregular
 Vf_OvfDataStyle datastyle,   // vf_oascii, vf_obin4, or vf_obin8
 const char* textfmt,  // vf_oascii output only, printf-style format
 const Vf_Ovf20_MeshNodes* mesh,    // Mesh
 const Oxs_MeshValue<ThreeVector>* val,  // Scalar array
 Vf_OvfFileVersion ovf_version)
{
  Vf_Ovf20FileHeader fileheader;

  // Fill header
  mesh->DumpGeometry(fileheader,meshtype);
  fileheader.title.Set(std::string(title));
  fileheader.valuedim.Set(3);  // Vector field
  fileheader.valuelabels.Set(valuelabels);
  fileheader.valueunits.Set(valueunits);
  std::string description = desc;
  if(fileheader.desc.IsSet()) {
    // DumpGeometry adds a mesh decription, if any, to fileheader.
    // Append this to import desc.
    if(description.size()>0) description += "\n";
    description += fileheader.desc.Value();
    fileheader.desc.Clear(); // Safety against overwrite checks
  }
  fileheader.desc.Set(description);
  fileheader.ovfversion = ovf_version;
  if(!fileheader.IsValid()) {
    OXS_THROW(Oxs_ProgramLogicError,"Oxs_MeshValueOutputField(T=ThreeVector)"
              " failed to create a valid OVF fileheader.");
  }

  const OC_REAL8m* arrptr = NULL;
  std::vector<OC_REAL8m> rbuf;
  if(sizeof(ThreeVector) == 3*sizeof(OC_REAL8m)) {
    // Use MeshValue array directly
    arrptr = reinterpret_cast<const OC_REAL8m*>(val->GetPtr());
  } else {
    // Need intermediate buffer space
    const OC_INDEX valsize = val->Size();
    rbuf.reserve(3*valsize);
    for(OC_INDEX i=0;i<valsize;++i) {
      rbuf.push_back(val->GetPtr()[i].x);
      rbuf.push_back(val->GetPtr()[i].y);
      rbuf.push_back(val->GetPtr()[i].z);
    }
    arrptr = rbuf.data();
  }

  // Write header
  if(do_headers) {
    std::string hdrstr;
    fileheader.WriteHeader(hdrstr);
    Tcl_WriteChars(channel, hdrstr.data(),static_cast<int>(hdrstr.size()));
  }

  // Write data
  Vf_Ovf20VecArrayConst data_info(3,val->Size(),arrptr);
  fileheader.WriteData(channel,datastyle,textfmt,mesh,
                       data_info,!do_headers);
}
