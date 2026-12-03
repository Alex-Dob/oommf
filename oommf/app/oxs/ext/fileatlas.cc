/* FILE: fileatlas.cc                 -*-Mode: c++-*-
 *
 * Atlas class derived from Oxs_Atlas class that uses an import
 * OIF (OOMMF Integer Format) file for region demarcation.
 */

#include <cassert>

#include "oc.h"
#include "nb.h"
#include "director.h"
#include "fileatlas.h"

// Oxs_Ext registration support
OXS_EXT_REGISTER(Oxs_FileAtlas);

/* End includes */

// Support routines
std::string Oxs_FileAtlas::AutoLabel
(const char* autofmt,OC_INDEX index)
{
  // Q: What integer type should we feed to autofmt?  Most likely
  //    autofmt will have an embedded "%d", so cast "index" down to an
  //    int. We can change this if usage suggests something better.
  assert(autofmt != nullptr);
  std::vector<char> buf(1024,'\0');
  Oc_Snprintf(buf.data(),buf.size(),
              autofmt,static_cast<int>(index));
  std::string strbuf = buf.data();
  return strbuf;
}


void Oxs_FileAtlas::ProcessOif
(const std::string& region_file,
 const OC_BOOL use_file_labels,
 Oxs_Box world,
 std::unordered_map<OC_INDEX,OC_INDEX>& fileno_map,
 const char* autofmt)
{
  // Read file into temporary holding pen "filedata".
  Vf_Oif::DataBlock filedata;
  Vf_Oif::ReadFile(region_file.c_str(),filedata);

  // Copy out relevant data from filedata into Oxs_FileAtlas instance
  // variables.
  file_xnodes = filedata.xnodes;
  file_ynodes = filedata.ynodes;
  file_znodes = filedata.znodes;

  // If use_file_labels, setup region mappings from file label record.
  // This record is treated as equivalent to a regionmap setting in
  // the Oxs_FileAtlas Specify block with file index numbers set to
  // the label record index. For example, the label record
  //    # labels: Fe Ni Co spacer
  // is equivalent to
  //   regionmap { Fe 0 Ni 1 Co 2 spacer 3 }
  // Compare to the "regionmap" processing in the Oxs_FileAtlas
  // constructor.

  // Check for proper initialization in constructor
  assert(region_name.size()>0 && region_name[0].compare("universe")==0);
  
  if(use_file_labels) {
    for(OC_INDEX i=0;i<static_cast<OC_INDEX>(filedata.labels.size());++i) {
      const std::string& label = filedata.labels[i];
      OC_INDEX label_index;
      auto search = region_map.find(label);
      if(search == region_map.end()) {
        // New label
        label_index = region_name.size();
        region_name.push_back(label);
        region_map.emplace(label,label_index);
      } else {
        label_index = search->second;
      }
      fileno_map.emplace(i,label_index);  // file index for label is
                                         /// filedata.labels offset.
    }
  }

  // Initialize world
  if(world.IsEmpty()) { // If world is empty, set world from file
    if(!filedata.base_set || !filedata.stepsize_set) {
      std::string errmsg = "Atlas range not set in Specify block nor file \""
        + region_file + "\"";
      throw Oxs_ExtError(errmsg);
    }
    world.Set(filedata.xbase - 0.5*filedata.xstepsize,
              filedata.xbase + filedata.xstepsize*(filedata.xnodes-0.5),
              filedata.ybase - 0.5*filedata.ystepsize,
              filedata.ybase + filedata.ystepsize*(filedata.ynodes-0.5),
              filedata.zbase - 0.5*filedata.zstepsize,
              filedata.zbase + filedata.zstepsize*(filedata.znodes-0.5));
    if(world.IsEmpty()) {
      std::string errmsg = "Atlas range from file \"" + region_file + "\" is empty.";
      throw Oxs_ExtError(errmsg);
    }
  }

  // Set basept and scaling
  scale.Set(filedata.xnodes/(world.GetMaxX()-world.GetMinX()),
            filedata.ynodes/(world.GetMaxY()-world.GetMinY()),
            filedata.znodes/(world.GetMaxZ()-world.GetMinZ()));
  ThreeVector invscale(1.0/scale.x,1.0/scale.y,1.0/scale.z);
  basept.Set(world.GetMinX(),world.GetMinY(),world.GetMinZ());


  // Initialize bounding box array with empty boxes. Note that region id
  // 0 is "universe".
  region_bbox.clear();
  region_bbox.resize(region_name.size());

  // Translate filedata.data mapping to voxels mapping. If autolabel is
  // enabled, then create new labels as necessary. Also update region
  // bounding boxes
  voxels.resize(filedata.data.size());
  OC_INDEX index=0;
  for(OC_INDEX k=0;k<filedata.znodes;++k) {
    for(OC_INDEX j=0;j<filedata.ynodes;++j) {
      for(OC_INDEX i=0;i<filedata.xnodes;++i) {
        OC_INDEX label_index;
        OC_INDEX file_index = filedata.data[index];
        auto search = fileno_map.find(file_index);
        if(search == fileno_map.end()) {
          // Index not mapped
          if(autofmt == nullptr) {
            std::stringstream errmsg;
            errmsg << "OIF file index " << file_index
                   << " (position " << index
                   << ") is not mapped to any region";
            throw Oxs_ExtError(this,errmsg.str());
          } else {
            // Create label on-the-fly. Depending on the fmt (think "universe"),
            // this could be an existing label.
            std::string alabel = AutoLabel(autofmt,file_index);
            auto asearch = region_map.find(alabel);
            if(asearch == region_map.end()) {
              // New label
              label_index = region_name.size();
              region_name.push_back(alabel);
              region_map.emplace(alabel,label_index);
              region_bbox.push_back(Oxs_Box());
            } else {
              // Existing label
              label_index = asearch->second;
            }
          }
        } else {
          label_index = search->second;
        }
        voxels[index] = label_index;
        assert(static_cast<size_t>(label_index) < region_bbox.size());
        region_bbox[label_index].Expand(static_cast<OC_REAL8m>(i),
                                        static_cast<OC_REAL8m>(j),
                                        static_cast<OC_REAL8m>(k));
        // Fill regions using file location indexes. These are
        // converted to simulation locations afterwards. Note too
        // that the universe region (label_index == 0) is here
        // filled only by file locations that explicitly map
        // to universe. This is expanded in postprocessing.
        ++index;
      }
    }
  }

#if 0
  // DEBUG
  std::cout << "\n--- File index -> name map:\n";
  for(auto elt : fileno_map)std::cout << elt.first << " -> " << elt.second << "\n";
  std::cout << "---" << std::endl;
#endif

  // Convert bounding boxes from nodal to atlas coords and fix-up
  // the universe region.
  for(auto& bbox : region_bbox) {
    OC_REAL8m xmin = bbox.GetMinX();
    OC_REAL8m xmax = bbox.GetMaxX()+1.0; // Pad to full pixel
    OC_REAL8m ymin = bbox.GetMinY();
    OC_REAL8m ymax = bbox.GetMaxY()+1.0; // Pad to full pixel
    OC_REAL8m zmin = bbox.GetMinZ();
    OC_REAL8m zmax = bbox.GetMaxZ()+1.0; // Pad to full pixel
    xmin = xmin*invscale.x + basept.x;
    xmax = xmax*invscale.x + basept.x;
    ymin = ymin*invscale.y + basept.y;
    ymax = ymax*invscale.y + basept.y;
    zmin = zmin*invscale.z + basept.z;
    zmax = zmax*invscale.z + basept.z;
    bbox.Set(xmin,xmax,ymin,ymax,zmin,zmax);
    world.Expand(bbox);
  }
  region_bbox[0] = world; // Region 0 is "universe"

}

// Constructor
// NOTE: Scaling and translation options should be modeled after Oxs_FileVectorField
Oxs_FileAtlas::Oxs_FileAtlas
( const char* name,     // Child instance id
  Oxs_Director* newdtr, // App director
  const char* argstr    // MIF block argument string
  ) : Oxs_Atlas(name,newdtr,argstr)
{
  // Process input string
  Oxs_Box world_box;
  std::string autofmtstr;
  if(HasInitValue("xrange")) {
    std::vector<OC_REAL8m> xrange; GetRealVectorInitValue("xrange",2,xrange);
    std::vector<OC_REAL8m> yrange; GetRealVectorInitValue("yrange",2,yrange);
    std::vector<OC_REAL8m> zrange; GetRealVectorInitValue("zrange",2,zrange);
    if(!world_box.CheckOrderSet(xrange[0],xrange[1],
                                yrange[0],yrange[1],
                                zrange[0],zrange[1])) {
      throw Oxs_ExtError(this,"One of [xyz]range in Specify block"
			 " is improperly ordered.");
    }
    if(world_box.GetVolume()<=0.0) {
      throw Oxs_ExtError(this,"Atlas bounding box has zero volume.");
    }
  }

  // Universe always exists
  region_name.clear();  region_name.push_back("universe");
  region_map.clear();   region_map.emplace("universe",0);

  // Auto-label unmapped file indexes?
  if(HasInitValue("autofmt")) {
    autofmtstr = GetStringInitValue("autofmt");
  }

  // Map of file #'s to region names. This is only needed as an
  // intermediary for converting the filedata.data array (mapping
  // locations to file index numbers) into the voxel array (mapping
  // location to region label index numbers).
  std::unordered_map<OC_INDEX,OC_INDEX> fileno_map;

  OC_BOOL use_file_labels = 1;
  if(HasInitValue("regionmap")) {
    use_file_labels = 0; // regionmap supercedes the file label record
    std::vector<std::string> usermap;
    FindRequiredInitValue("regionmap",usermap);
    if(usermap.size()%2!=0) {
      std::stringstream errmsg;
      errmsg << "Regionmap entry in Specify block has "
            << usermap.size()
            << " entries, which is not an even number";
      throw Oxs_ExtError(this,errmsg.str());
    }
    for(OC_INDEX i=0;i<static_cast<OC_INDEX>(usermap.size());i+=2) {
      // Determine label region index. If label is not yet defined,
      // then define it.
      const std::string& label = usermap[i];
      OC_INDEX label_index;
      auto search = region_map.find(label);
      if(search == region_map.end()) {
        // New label
        label_index = region_name.size();
        region_name.push_back(label);
        region_map.emplace(label,label_index);
      } else {
        label_index = search->second;
      }

      // Extract integer list
      Nb_SplitList split;
      if(split.Split(usermap[i+1]) != TCL_OK) {
        std::stringstream errmsg;
        errmsg << "Error parsing regionmap value for label "
               << label << "; value \"" << usermap[i+1]
               << "\" is not a valid Tcl list.";
        throw Oxs_ExtError(this,errmsg.str());
      }
      std::vector<int> ilst;
      for(Tcl_Size j=0;j<split.Count();++j) {
        try {
          ilst.push_back(std::stoi(split[j]));
        } catch(std::invalid_argument const&) {
          std::stringstream errmsg;
          errmsg << "Error parsing regionmap value for label "
                 << label << "; element \"" << split[j]
                 << "\" is not an integer";
          throw Oxs_ExtError(this,errmsg.str());
        }
      }

      // Update fileno_map with fileno -> label_index pairs.
      for(auto fid : ilst) {
        auto fsearch = fileno_map.find(fid);
        if(fsearch != fileno_map.end()) {
          if(label_index != fsearch->second) {
            std::stringstream errmsg;
            errmsg << "File index " << fid
                   << " mapped to two regions: "
                   << region_name[label_index]
                   << " and "
                   << region_name[fsearch->second];
            throw Oxs_ExtError(this,errmsg.str());
          }
        } else {
          fileno_map.emplace(fid,label_index);
        }
      }
    }
    DeleteInitValue("regionmap");
  }

  std::string region_file = GetStringInitValue("file");

  VerifyAllInitArgsUsed();

  // Finalize region_map and fill voxels
  ProcessOif(region_file,use_file_labels,world_box,fileno_map,
             (autofmtstr.size()>0 ? autofmtstr.c_str() : nullptr));

#if 0
  std::cout << "--- Data structures ---";
  std::cout << "\nRegion names:";
  for(auto elt : region_name) std::cout << " " << elt;
  std::cout << "\nRegion map:\n";
  for(auto elt : region_map) std::cout << elt.first << " -> " << elt.second << "\n";
  std::cout << "---" << std::endl;
#endif

  // Consistency checks
  if(region_bbox[0].GetVolume() <= 0.0) {
    throw Oxs_ExtError(this,"Atlas bounding box has zero volume.");
  }
  if(region_name.empty()) {
    throw Oxs_ExtError(this,"Empty region list");
  }
}


// Destructor
Oxs_FileAtlas::~Oxs_FileAtlas()
{}

OC_BOOL Oxs_FileAtlas::GetRegionExtents(OC_INDEX id,Oxs_Box &mybox) const
{ // If 0<id<GetRegionCount, then sets mybox to bounding box
  // for the specified region, and returns 1.  If id is 0,
  // sets mybox to atlas bounding box, and returns 1.
  // Otherwise, leaves mybox untouched and returns 0.
  if(id>=GetRegionCount()) return 0;
  mybox = region_bbox[id]; // Atlas bbox is stored in region_bbox[0].
  return 1;
}

OC_INDEX Oxs_FileAtlas::GetRegionId(const ThreeVector& point) const
{ // Returns the id number for the region containing point.
  // The return value is 0 if the point is not contained in
  // the atlas, i.e., belongs to the "universe" region.

  if(!region_bbox[0].IsIn(point)) return 0; // Outside atlas

  ThreeVector pt = point;
  pt -= basept;

  OC_INDEX i = static_cast<OC_INDEX>(floor(pt.x*scale.x));
  if(i>=file_xnodes) i = file_xnodes - 1;
  else if(i<0)           i = 0;

  OC_INDEX j = static_cast<OC_INDEX>(floor(pt.y*scale.y));
  if(j>=file_ynodes) j = file_ynodes - 1;
  else if(j<0)           j = 0;

  OC_INDEX k = static_cast<OC_INDEX>(floor(pt.z*scale.z));
  if(k>=file_znodes) k = file_znodes - 1;
  else if(k<0)           k = 0;

  OC_INDEX index = (k*file_ynodes + j) * file_xnodes + i;

  OC_INDEX id = voxels[index];
  if(id>=GetRegionCount()) {
    std::stringstream errmsg;
    errmsg << "Programming error detected in "
      "Oxs_FileAtlas::GetRegionId(const ThreeVector&) const. Region id "
           << id
           << " discovered in file data array; max value should be "
           << GetRegionCount()-1;
    throw Oxs_ExtError(this,errmsg.str());
  }

  return id;
}

OC_INDEX Oxs_FileAtlas::GetRegionId(const std::string& name) const
{ // Given a region id string (name), returns the corresponding region
  // id index.  If "name" is not included in the atlas, then -1 is
  // returned.  Note: If name == "universe", then the return value will
  // be 0.
  auto it = region_map.find(name);
  if(it != region_map.end()) {
    return it->second;
  }
  return -1;
}

OC_BOOL Oxs_FileAtlas::GetRegionName(OC_INDEX id,std::string& name) const
{ // Given an id number, fills in "name" with
  // the corresponding region id string.  Returns
  // 1 on success, 0 if id is invalid.  If id is 0,
  // then name is set to "universe", and the return
  // value is 1.
  name.erase();
  if(id>=GetRegionCount()) return 0;
  name = region_name[id];
  return 1;
}
