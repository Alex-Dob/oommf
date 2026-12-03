/* FILE: simstate.cc             -*-Mode: c++-*-
 *
 * Simulation state class.
 *
 */

#include <algorithm>   // std::sort
#include <regex>       // For restart label search
#include <map>
#include <memory>      // smart pointers
#include <utility>     // std::move, std::pair
#include <vector>

#include "nb.h"
#include "vf.h"

#include "director.h"
#include "mesh.h"
#include "oxsexcept.h"
#include "simstate.h"
#include "util.h"

/* End includes */

// Constructor
Oxs_SimState::Oxs_SimState()
  : previous_state_id(0),iteration_count(0),
    stage_number(0),stage_iteration_count(0),
    stage_start_time(0.),stage_elapsed_time(0.),
    last_timestep(0.),mesh(nullptr),reference_Ms(nullptr),
    Ms(nullptr),Ms_inverse(nullptr),max_absMs(-1),
    step_done(UNKNOWN), stage_done(UNKNOWN), run_done(UNKNOWN)
{}

//Destructor
Oxs_SimState::~Oxs_SimState()
{}

const Vf_Ovf20_MeshNodes* Oxs_SimState::GetMeshNodesPtr() const
{
  return static_cast<const Vf_Ovf20_MeshNodes*>(mesh);
}

void Oxs_SimState::Reset()
// Called by Oxs_Director (and others) to reuse state structure.  The
// (potentially large) Oxs_MeshValue array "spin" is not touched, for
// reasons of efficiency.  However, for debugging checks one might want
// to wipe "spin" too.
{
  ClearDerivedData();
  ClearAuxData();

  previous_state_id=0;
  iteration_count=0;
  stage_number=0;
  stage_iteration_count=00;
  stage_start_time=0.;
  stage_elapsed_time=0.;
  last_timestep=0.;

  mesh=nullptr;
  reference_Ms=nullptr;
  Ms=nullptr;
  Ms_inverse=nullptr;
  max_absMs=-1;

  step_done=UNKNOWN;
  stage_done=UNKNOWN;
  run_done=UNKNOWN;

#ifdef FOR_DEBUGGING_USE_ONLY
  // "spin" is potentially very large; the whole point of reusing
  // Oxs_SimState's is to avoid the overhead of repeated allocation
  // and deallocation of this array.  This following code is
  // presented FOR DEBUGGING PURPOSES ONLY!!!
  spin.Release();
#endif // FOR_DEBUGGING_USE_ONLY

}

// Derived data of scalar type:
OC_BOOL Oxs_SimState::AddDerivedData
(const std::string& name,
 OC_REAL8m value) const
{ // Note: The derived_data map object is mutable.
  std::pair<const std::string,OC_REAL8m> newdata(name,value);
  // According to the C++ spec, the first member of pair<>, given as
  // input to map.insert(), is const.  Compilers should promote
  // non-const to const, but some compilers are broken.  It doesn't
  // hurt us here to be precise, so we specify const std::string for
  // portability.
  std::pair<std::unordered_map<DerivedDataKey,OC_REAL8m>::iterator,bool> p
    = derived_data.insert(newdata);
  return p.second;
}

OC_BOOL Oxs_SimState::GetDerivedData
(const std::string& name,
 OC_REAL8m& value) const
{
  std::unordered_map<DerivedDataKey,OC_REAL8m>::const_iterator it
    = derived_data.find(name);
  if(it == derived_data.end()) {
    return 0;
  }
  value = it->second;
  return 1;
}

void Oxs_SimState::AppendListDerivedData(std::vector<std::string>& names) const
{ // Class internal routine
  for(std::unordered_map<DerivedDataKey,OC_REAL8m>::const_iterator
        cit = derived_data.begin(); cit!=derived_data.end(); ++cit) {
    names.push_back(cit->first);
  }
}
void Oxs_SimState::ListDerivedData(std::vector<std::string>& names) const
{
  names.clear();
  AppendListDerivedData(names);
}

// Derived data of Oxs_MeshValue array of scalars type:
#if 0 // Copy version is expensive; disable
OC_BOOL Oxs_SimState::AddDerivedData // Expensive copy version
(const std::string& name,
 const Oxs_MeshValue<OC_REAL8m>& value) const
{ // Note: The derived_scalar_meshvalue_data map object is mutable.
  std::pair<const std::string,Oxs_MeshValue<OC_REAL8m> > newdata(name,value);
  std::pair<std::unordered_map<DerivedDataKey,
                          Oxs_MeshValue<OC_REAL8m> >
       ::iterator,bool> p
    = derived_scalar_meshvalue_data.insert(std::move(newdata));
  // NB: Creation of newdata uses the expensive Oxs_MeshValue<>
  //     copy constructor. Using std::move to .insert ensures
  //     that a second copy isn't made for the map insertion.
  return p.second;
}
#endif // Expensive copy
OC_BOOL Oxs_SimState::AddDerivedData // Move assignment version
(const std::string& name,
 Oxs_MeshValue<OC_REAL8m>&& value) const
{ // Note 1: The derived_scalar_meshvalue_data map object is mutable.
  // Note 2: Import "value" should generally be made using std::move().
  //         If this call is successful, then on the client side "value"
  //         be empty on return.  If you want to retain access to value,
  //         then use Oxs_MeshValue<T>::SharedCopy() to make a shared
  //         copy and move the copy, e.g.,
  //
  //    foo.AddDerivedData("bar-name",std::move(bar.SharedCopy());
  //
  // Note 2.5: bar.SharedCopy() above will mark both bar and the image
  //         in foo as read-only. You may want to check if "bar-name" is
  //         already in the map first, so you don't have to make the
  //         shared copy if it's not going to be used. (BTW, in addition
  //         to marking the value as read-only, the shared copy
  //         operation copies the std::shared_ptr<T> arrblock, which
  //         goes through a mutex to ensure thread safety.) Of course,
  //         once you make the SharedCopy the read-only-lock is set,
  //         even if the AddDerivedData() call fails, for whatever
  //         reason.

  // If name is already in map, do nothing and return false.
  if(derived_scalar_meshvalue_data.count(name)>0) {
    return 0;
  }

  // Otherwise, move value into map
  std::pair<const std::string,Oxs_MeshValue<OC_REAL8m> >
    newdata(name,std::move(value));
  std::pair<std::unordered_map<DerivedDataKey,
                          Oxs_MeshValue<OC_REAL8m> >
       ::iterator,bool> p
    = derived_scalar_meshvalue_data.insert(std::move(newdata));

  if(!p.second) {
    // For some reason insertion failed. Move data back from newdata
    // into value.
    value = std::move(newdata.second);
  }
  return p.second;
}

OC_BOOL Oxs_SimState::GetDerivedData
(const std::string& name,
 const Oxs_MeshValue<OC_REAL8m>* &value) const
{
  std::unordered_map<DerivedDataKey,
                     Oxs_MeshValue<OC_REAL8m> >
    ::const_iterator it = derived_scalar_meshvalue_data.find(name);
  if(it == derived_scalar_meshvalue_data.end()) {
    return 0;
  }
  value = &(it->second);
  return 1;
}

void
Oxs_SimState::ListDerivedScalarMeshValueData(std::vector<std::string>& names) const
{
  names.clear();
  std::unordered_map<DerivedDataKey,
                     Oxs_MeshValue<OC_REAL8m> >
    ::const_iterator it = derived_scalar_meshvalue_data.begin();
  while(it!=derived_scalar_meshvalue_data.end()) {
    names.push_back(it->first);
    ++it;
  }
}

// Derived data of Oxs_MeshValue array of threevectors type:
#if 0 // Copy version is expensive; disable
OC_BOOL Oxs_SimState::AddDerivedData // Expensive copy version
(const std::string& name,
 const Oxs_MeshValue<ThreeVector>& value) const
{ // Note: The derived_threevector_meshvalue_data map object is
  //       mutable.
  std::pair<const std::string,Oxs_MeshValue<ThreeVector> > newdata(name,value);
  std::pair<std::unordered_map<DerivedDataKey,Oxs_MeshValue<ThreeVector> >
       ::iterator,bool> p
    = derived_threevector_meshvalue_data.insert(std::move(newdata));
  // NB: Creation of newdata uses the expensive Oxs_MeshValue<>
  //     copy constructor. Using std::move to .insert ensures
  //     that a second copy isn't made for the map insertion.
  return p.second;
}
#endif // Expensive copy

OC_BOOL Oxs_SimState::AddDerivedData // Move assignment version
(const std::string& name,
 Oxs_MeshValue<ThreeVector>&& value) const
{ // Note 1: The derived_threevector_meshvalue_data map object is mutable.
  // Note 2: Import "value" should generally be made using std::move().
  //         If this call is successful, then on the client side "value"
  //         be empty on return.  If you want to retain access to value,
  //         then use Oxs_MeshValue<T>::SharedCopy() to make a shared
  //         copy and move the copy, e.g.,
  //
  //    foo.AddDerivedData("bar-name",std::move(bar.SharedCopy()));
  //
  // Note 2.5: bar.SharedCopy() above will mark both bar and the image
  //         in foo as read-only. You may want to check if "bar-name" is
  //         already in the map first, so you don't have to make the
  //         shared copy if it's not going to be used. (BTW, in addition
  //         to marking the value as read-only, the shared copy
  //         operation copies the std::shared_ptr<T> arrblock, which
  //         goes through a mutex to ensure thread safety.) Of course,
  //         once you make the SharedCopy the read-only-lock is set,
  //         even if the AddDerivedData() call fails, for whatever
  //         reason.

  // If name is already in map, do nothing and return false.
  if(derived_threevector_meshvalue_data.count(name)>0) {
    return 0;
  }

  // Otherwise, move value into map
  std::pair<const std::string,Oxs_MeshValue<ThreeVector> >
    newdata(name,std::move(value));
  std::pair<std::unordered_map<DerivedDataKey,
                          Oxs_MeshValue<ThreeVector> >
       ::iterator,bool> p
    = derived_threevector_meshvalue_data.insert(std::move(newdata));

  if(!p.second) {
    // For some reason insertion failed. Move data back from newdata
    // into value.
    value = std::move(newdata.second);
  }
  return p.second;
}

OC_BOOL Oxs_SimState::GetDerivedData
(const std::string& name,
 const Oxs_MeshValue<ThreeVector>* &value) const
{
  std::unordered_map<DerivedDataKey,Oxs_MeshValue<ThreeVector> >
    ::const_iterator it = derived_threevector_meshvalue_data.find(name);
  if(it == derived_threevector_meshvalue_data.end()) {
    return 0;
  }
  value = &(it->second);
  return 1;
}

void
Oxs_SimState::ListDerivedThreeVectorMeshValueData(std::vector<std::string>& names) const
{
  names.clear();
  std::unordered_map<DerivedDataKey,Oxs_MeshValue<ThreeVector> >
    ::const_iterator it = derived_threevector_meshvalue_data.begin();
  while(it!=derived_threevector_meshvalue_data.end()) {
    names.push_back(it->first);
    ++it;
  }
}

void Oxs_SimState::ClearDerivedData()
{
  derived_data.clear();
  derived_scalar_meshvalue_data.clear();
  derived_threevector_meshvalue_data.clear();
}

void Oxs_SimState::AddAuxData
(const std::string& name,
 OC_REAL8m value) const
{ // Note: The auxiliary_data map object is mutable.
  auxiliary_data[name] = value;
}

OC_BOOL Oxs_SimState::GetAuxData
(const std::string& name,
 OC_REAL8m& value) const
{
  std::unordered_map<AuxDataKey,OC_REAL8m>::const_iterator it
    = auxiliary_data.find(name);
  if(it==auxiliary_data.end()) {
    return 0;
  }
  value = it->second;
  return 1;
}

void Oxs_SimState::AppendListAuxData(std::vector<std::string>& names) const
{ // Class internal routine
  for(std::unordered_map<AuxDataKey,OC_REAL8m>::const_iterator
        cit = auxiliary_data.begin(); cit!=auxiliary_data.end(); ++cit) {
    names.push_back(cit->first);
  }
}
void Oxs_SimState::ListAuxData(std::vector<std::string>& names) const
{
  names.clear();
  AppendListAuxData(names);
}

void Oxs_SimState::ClearAuxData()
{
  auxiliary_data.clear();
}

void Oxs_SimState::QueryScalarNames(std::vector<std::string>& keys) const
{
  // Start with built-ins.  NB: This code section must be kept
  // consistent with the corresponding section in QueryScalarValues().
  keys.clear();
  keys.push_back("state_id");
  keys.push_back("previous_state_id");
  keys.push_back("iteration_count");
  keys.push_back("stage_number");
  keys.push_back("stage_iteration_count");
  keys.push_back("stage_start_time");
  keys.push_back("stage_elapsed_time");
  keys.push_back("total_elapsed_time");
  keys.push_back("last_timestep");
  keys.push_back("max_absMs");
  keys.push_back("step_done");  // Good step==1, Rejected step==0, Unknown==-1
  keys.push_back("stage_done"); // Done==1, Not done==0, Unknown==-1
  keys.push_back("run_done");   // Done==1, Not done==0, Unknown==-1

  // Append keys from derived and aux data
  AppendListDerivedData(keys);
  AppendListAuxData(keys);
}

void Oxs_SimState::QueryScalarValues
(const std::vector<std::string>& keys, std::vector<Oxs_MultiType>& values) const
{
  OC_REAL8m real_data;
  values.clear();
  for(std::vector<std::string>::const_iterator cit = keys.begin();
      cit != keys.end(); ++cit) {
    const std::string& key = *cit;
    // Check built-ins first.  NB: This code section must be kept
    // consistent with the corresponding section in QueryScalarNames().
    Oxs_MultiType dummy;
    if(key.compare("state_id")==0) {
      values.push_back(Id());
      continue;
    } else if(key.compare("previous_state_id")==0) {
      values.push_back(previous_state_id);
      continue;
    } else if(key.compare("iteration_count")==0) {
      values.push_back(iteration_count);
      continue;
    } else if(key.compare("stage_number")==0) {
      values.push_back(stage_number);
      continue;
    } else if(key.compare("stage_iteration_count")==0) {
      values.push_back(stage_iteration_count);
      continue;
    } else if(key.compare("stage_start_time")==0) {
      values.push_back(stage_start_time);
      continue;
    } else if(key.compare("stage_elapsed_time")==0) {
      values.push_back(stage_elapsed_time);
      continue;
    } else if(key.compare("total_elapsed_time")==0) {
      values.push_back(stage_start_time + stage_elapsed_time);
      continue;
    } else if(key.compare("last_timestep")==0) {
      values.push_back(last_timestep);
      continue;
    } else if(key.compare("max_absMs")==0) {
      values.push_back(max_absMs);
      continue;
    } else if(key.compare("step_done")==0) {
      values.push_back(static_cast<int>(step_done));
      /// Good (accepted) step==1, Rejected step==0, Unknown==-1
      continue;
    } else if(key.compare("stage_done")==0) {
      values.push_back(static_cast<int>(stage_done));
      /// Done==1, Not done==0, Unknown==-1
      continue;
    } else if(key.compare("run_done")==0) {
      values.push_back(static_cast<int>(run_done));
      /// Done==1, Not done==0, Unknown==-1
      continue;
    }

    // Next try derived and then aux data maps
    if(GetDerivedData(key,real_data) || GetAuxData(key,real_data)) {
      values.push_back(static_cast<Oxs_MultiType>(real_data));
      continue;
    }

    // Otherwise, error
    std::string msg=std::string("Error detected in Oxs_SimState::QueryScalarValues; ");
    msg += std::string("Unknown key request: ");
    msg += key;
    OXS_THROW(Oxs_BadParameter,msg);
  }
}

void Oxs_SimState::MsSetup
(std::unique_ptr< Oxs_MeshValue<OC_REAL8m> > Ms_import)
{ // Moves (transfers ownership of) Ms_import to Ms, fills Ms_inverse,
  // and sets max_absMs.  NB: It should be OK to share this->Ms, for
  // example with other Oxs_SimState objects, because as a const object
  // it won't change. But Ms_import might be non-const in the caller, so
  // it's safer to transfer ownership.
  Ms = std::shared_ptr< const Oxs_MeshValue<OC_REAL8m> >(Ms_import.release()); // Move
  OC_REAL8m work_max_absMs = 0;
  const OC_INDEX work_size = Ms->Size();
  std::shared_ptr< Oxs_MeshValue<OC_REAL8m> > work_Ms_inverse
    = std::make_shared< Oxs_MeshValue<OC_REAL8m> >(work_size);
  for(OC_INDEX icell=0;icell<work_size;icell++) {
    const OC_REAL8m Ms_i = (*Ms)[icell];
    if(Ms_i==0.0) {
      (*work_Ms_inverse)[icell] = 0.0; // Special case handling
    } else {
      (*work_Ms_inverse)[icell] = 1.0/Ms_i;
      if(Ms_i>work_max_absMs) {
        work_max_absMs = Ms_i;
      }
    }
  }
  max_absMs = work_max_absMs;
  Ms_inverse = work_Ms_inverse; // Shares as const, and becomes
  /// sole owner after work_Ms_inverse is destroyed.
}

void Oxs_SimState::CloneHeader(Oxs_SimState& new_state) const
{
  new_state.previous_state_id     = previous_state_id;
  new_state.iteration_count       = iteration_count;
  new_state.stage_number          = stage_number;
  new_state.stage_iteration_count = stage_iteration_count;
  new_state.stage_start_time      = stage_start_time;
  new_state.stage_elapsed_time    = stage_elapsed_time;
  new_state.last_timestep         = last_timestep;
  new_state.mesh                  = mesh;
  new_state.reference_Ms          = reference_Ms;
  new_state.Ms                    = Ms;
  new_state.Ms_inverse            = Ms_inverse;
  new_state.max_absMs             = max_absMs;
  new_state.spin.AdjustSize(mesh);
  new_state.ClearDerivedData();
  new_state.ClearAuxData();
}

void Oxs_SimState::SaveState(const char* filename,
			     const char* title,
			     const Oxs_Director* director) const
{ // Write state to file.  Primarily, this is done by dumping the spin
  // configuration as an OVF file via the mesh WriteOvf interface.
  // The non-spin state data is stored as name-value pairs as OVF
  // "desc" lines.  The Ms_reference, Ms, Ms_inverse, and mesh data
  // are not written, but must be supplied independently for the
  // restore operation.  Any Oxs_MeshValue derived data is likewise
  // not retained; if possible it should be regenerated from other
  // data.  Note: WriteOvf throws an exception on failure, and deletes
  // any partially written file.  In particular, this happens if the
  // disk is (or becomes) full.

  char buf[1024];

  std::string desc;
  std::vector<std::string> string_array;

  // Write MIF info export and numeric portions of state.  Note that
  // the RestoreState code depends sensitively on the order and number
  // of fixed state variables (iteration_count, etc.).  Any changes
  // here must be reflected in that routine.

  string_array.clear();
  string_array.push_back(std::string("MIF_file"));
  string_array.push_back(std::string(director->GetProblemName()));
  desc = Nb_MergeList(string_array);

  Oc_Snprintf(buf,sizeof(buf),"\nMIF_crc %lu",
	      static_cast<unsigned long>(director->GetMifCrc()));
  desc += std::string(buf);

  string_array.clear();
  string_array.push_back(std::string("MIF_params"));
  string_array.push_back(director->GetMifParameters());
  desc += std::string("\n");
  desc += Nb_MergeList(string_array);

  Oc_Snprintf(buf,sizeof(buf),"\niteration_count %u",
	      iteration_count);
  desc += std::string(buf);
  Oc_Snprintf(buf,sizeof(buf),"\nstage_number %u",
	      stage_number);
  desc += std::string(buf);
  Oc_Snprintf(buf,sizeof(buf),"\nstage_iteration_count %u",
	      stage_iteration_count);
  desc += std::string(buf);
  Oc_Snprintf(buf,sizeof(buf),"\nstage_start_time %.17g",
	      static_cast<double>(stage_start_time));
  desc += std::string(buf);
  Oc_Snprintf(buf,sizeof(buf),"\nstage_elapsed_time %.17g",
	      static_cast<double>(stage_elapsed_time));
  desc += std::string(buf);
  Oc_Snprintf(buf,sizeof(buf),"\nlast_timestep %.17g",
	      static_cast<double>(last_timestep));
  desc += std::string(buf);
  Oc_Snprintf(buf,sizeof(buf),"\nstep_done %d",
	      step_done);
  desc += std::string(buf);
  Oc_Snprintf(buf,sizeof(buf),"\nstage_done %d",
	      stage_done);
  desc += std::string(buf);
  Oc_Snprintf(buf,sizeof(buf),"\nrun_done %d",
	      run_done);
  desc += std::string(buf);

  { // Scalar derived data.
    // For consistency, save data in order sorted by key
    std::vector<DerivedDataKey> keys;
    keys.reserve (derived_data.size());
    for (auto& it : derived_data) {
      keys.push_back(it.first);
    }
    std::sort(keys.begin(), keys.end());
    for (auto& it : keys) {
      string_array.clear();
      string_array.push_back("DRV");
      string_array.push_back(it);
      Oc_Snprintf(buf,sizeof(buf),"%.17g",
                  static_cast<double>(derived_data[it]));
      string_array.push_back(std::string(buf));
      desc += std::string("\n");
      desc += Nb_MergeList(string_array);
    }
  }

  { // Oxs_MeshValue scalar array data: This is not saved,
    // but the label and array size is recorded.
    std::vector<DerivedDataKey> keys;
    keys.reserve (derived_scalar_meshvalue_data.size());
    for (auto& it : derived_scalar_meshvalue_data) {
      keys.push_back(it.first);
    }
    std::sort(keys.begin(), keys.end());
    for (auto& it : keys) {
      string_array.clear();
      string_array.push_back("DRV_SMV");
      string_array.push_back(it);
      Oc_Snprintf(buf,sizeof(buf),"%ld",
        static_cast<long int>(derived_scalar_meshvalue_data[it].Size()));
      string_array.push_back(std::string(buf));
      desc += std::string("\n");
      desc += Nb_MergeList(string_array);
    }
  }

  { // Oxs_MeshValue threevector array data: This is not saved,
    // but the label and array size is recorded.
    std::vector<DerivedDataKey> keys;
    keys.reserve (derived_threevector_meshvalue_data.size());
    for (auto& it : derived_threevector_meshvalue_data) {
      keys.push_back(it.first);
    }
    std::sort(keys.begin(), keys.end());
    for (auto& it : keys) {
      string_array.clear();
      string_array.push_back("DRV_TVMV");
      string_array.push_back(it);
      Oc_Snprintf(buf,sizeof(buf),"%ld",
        static_cast<long int>(derived_threevector_meshvalue_data[it].Size()));
      string_array.push_back(std::string(buf));
      desc += std::string("\n");
      desc += Nb_MergeList(string_array);
    }
  }

  { // Auxiliary data
    std::vector<DerivedDataKey> keys;
    keys.reserve (auxiliary_data.size());
    for (auto& it : auxiliary_data) {
      keys.push_back(it.first);
    }
    std::sort(keys.begin(), keys.end());
    for (auto& it : keys) {
      string_array.clear();
      string_array.push_back("AUX");
      string_array.push_back(it);
      Oc_Snprintf(buf,sizeof(buf),"%.17g",
                  static_cast<double>(auxiliary_data[it]));
      string_array.push_back(std::string(buf));
      desc += std::string("\n");
      desc += Nb_MergeList(string_array);
    }
  }

  std::vector<std::string> valuelabels;
  valuelabels.push_back(std::string("m_x"));
  valuelabels.push_back(std::string("m_y"));
  valuelabels.push_back(std::string("m_z"));

  std::vector<std::string> valueunits;
  valueunits.push_back(std::string(""));
  valueunits.push_back(std::string(""));
  valueunits.push_back(std::string(""));

  const int fsync = 1; // Flush data all the way to disk
  Oxs_MeshValueOutputField<ThreeVector>
    (filename,1,title,desc.c_str(),valuelabels,valueunits,
     mesh->NaturalType(),Vf_OvfDataStyle::vf_obin8,NULL,
     mesh,&spin,vf_ovf_latest,fsync);
}

void Oxs_SimState::RestoreState
(const char* filename,
 const Oxs_Mesh* import_mesh,
 // TODO: Include Ms_reference import. Until then, just use import_Ms
 const Oxs_MeshValue<OC_REAL8m>* import_Ms,
 const Oxs_Director* director,
 std::string& export_MIF_info)
{ // Fill state from channel
  if(import_mesh==nullptr || import_Ms==nullptr) {
    std::string msg=std::string("NULL pointer input as parameter to"
		      " Oxs_SimState::RestoreState.");
    OXS_THROW(Oxs_BadParameter,msg);
  }
  mesh = import_mesh;
  // Import (copy) initial_Ms into *this and set up related values.
  // Create a copy of import_Ms and set shared ownership.
  // Note: std::make_unique introduced with C++14.
  // TODO: Add separate reference_Ms import support
  std::unique_ptr< Oxs_MeshValue<OC_REAL8m> > import_Ms_copy
    = std::make_unique< Oxs_MeshValue<OC_REAL8m> >(*import_Ms);
  MsSetup(std::move(import_Ms_copy)); // Note move semantics
  reference_Ms = Ms;  // Share


  // Create and load Vf_Mesh object with file data
  std::unique_ptr< Vf_Mesh<OC_REAL8> > file_mesh;
  {
    std::unique_ptr<Vf_FileInput> vffi;
    try {
      vffi = std::unique_ptr<Vf_FileInput>(Vf_FileInput::NewReader(filename));
    } catch(...) {
      vffi = nullptr;
    }
    if(vffi==nullptr) {
      std::string msg=std::string("Error detected inside Oxs_SimState::RestoreState; ");
      msg += std::string("Error reading input file ");
      msg += std::string(filename);
      OXS_THROW(Oxs_BadParameter,msg);
    }
    try {
      file_mesh.reset(vffi->NewMesh());
    } catch(...) {
      file_mesh.reset();
    }
  } // delete vffi;

  if(file_mesh==nullptr) {
    std::string msg=std::string("Error detected inside Oxs_SimState::RestoreState; ");
    msg += std::string("Unable to create Vf_Mesh object on input file ");
    msg += std::string(filename);
    OXS_THROW(Oxs_BadResourceAlloc,msg);
  }

  if(file_mesh->GetSize()!=mesh->Size()) {
    std::string msg=std::string("Error detected during Oxs_SimState::RestoreState; ");
    msg += std::string("simulation state mesh size different"
		  " from mesh size in input file ");
    msg += std::string(filename);
    file_mesh.reset(); // delete (safety)
    OXS_THROW(Oxs_BadParameter,msg);
  }

  // Fill spin array
  spin.AdjustSize(mesh);
  OC_INDEX size = spin.Size();
  for(OC_INDEX i=0;i<size;i++) {
    ThreeVector location;
    mesh->Center(i,location);
    Nb_Vec3<OC_REAL8> pos(location.x,location.y,location.z);
    Nb_LocatedVector<OC_REAL8> lv;
    file_mesh->FindClosest(pos,lv);
    ThreeVector value(lv.value.x,lv.value.y,lv.value.z);
    OC_REAL8m magerr = value.MagSq()-1.0;
    if(fabs(magerr)>8*OC_REAL8_EPSILON) {
      char buf[2048];
      Oc_Snprintf(buf,sizeof(buf),
		  "Error detected during Oxs_SimState::RestoreState;"
		  " Input spin vector %u is not a unit vector,"
		  " in input file %.1500s.  Actual magnitude^2: 1+%g.",
		  i,filename,static_cast<double>(magerr));
      OXS_THROW(Oxs_BadParameter,buf);
    }
    spin[i] = value;
  }

  // Fill MIF info export and numeric portions of state.
  // Here file_mesh->GetDescription() returns the Desc: content
  // as a newline separated const char*;
  std::string desc = file_mesh->GetDescription();
  file_mesh.reset(); // delete

  size_t substart = 0;
  size_t substop = 0;
  std::vector< std::string > desc_records;
  while((substop = desc.find('\n',substart)) != std::string::npos) {
    desc_records.push_back(desc.substr(substart,substop-substart));
    substart = substop + 1;
  }
  desc_records.push_back(desc.substr(substart));  // Last Desc: record

  // Standard records
  std::string mif_filename,mif_params;
  std::vector< std::string > restart_labels {
    "MIF_file", "MIF_crc", "MIF_params", "iteration_count",
    "stage_number", "stage_iteration_count", "stage_start_time",
    "stage_elapsed_time", "last_timestep", "step_done",
    "stage_done", "run_done"
  };

  std::map<std::string, std::string> restart_map;

  for(auto label : restart_labels) {
    std::smatch match;
    std::regex rexp("^\\s*" + label + "\\s+(.*)");
    auto recptr = std::find_if(desc_records.begin(),desc_records.end(),
                               [&match,&rexp](const std::string& record) {
                                 return std::regex_search(record,match,
                                                          rexp);
                               });
    if(recptr == desc_records.end()) {
      std::string msg="Missing restart record \"" + label
        + "\" in input file " + std::string(filename);
      OXS_THROW(Oxs_BadParameter,msg);
    } else {
      // Trim surrounding braces, if any
      std::string value = match[1];
      if(std::regex_search(value,match,std::regex("^[{]([^}]*)[}]$"))) {
        value = match[1];
      }
      restart_map.insert({label, value});
      desc_records.erase(recptr);
    }
  }

  OC_UINT4m mif_crc = 0;
  try {
    mif_filename = restart_map["MIF_file"];
    mif_crc = std::stoul(restart_map["MIF_crc"]);
    mif_params = restart_map["MIF_params"];
    iteration_count = std::stoul(restart_map["iteration_count"]);
    stage_number = std::stoul(restart_map["stage_number"]);
    stage_iteration_count = std::stoul(restart_map["stage_iteration_count"]);
    stage_start_time = std::stod(restart_map["stage_start_time"]);
    stage_elapsed_time = std::stod(restart_map["stage_elapsed_time"]);
    last_timestep = std::stod(restart_map["last_timestep"]);
    step_done  = static_cast<Oxs_SimState::SimStateStatus>
      (std::stoi(restart_map["step_done"]));
    stage_done = static_cast<Oxs_SimState::SimStateStatus>
      (std::stoi(restart_map["stage_done"]));
    run_done   = static_cast<Oxs_SimState::SimStateStatus>
      (std::stoi(restart_map["run_done"]));
  } catch(...) {
    std::string msg="State data conversion error in restart file "
      + std::string(filename);
    OXS_THROW(Oxs_BadParameter,msg);
  }

  // Derived and Auxiliary records
  // Note 1: Derived scalar and threevector array data are not saved in
  //         the restart file, but a record with key DRV_SMV or
  //         DRV_TVMV, resp., is written recording the array size. These
  //         records are simply ignored at present.
  // Note 2: PBC meshes drop a "Periodic boundary [x/y/z] record in the
  //         restart file. This too is ignored.
  // Note 3: AFAICT all DRV/AUX labels are wrapped in curly braces, but
  //         as a separate "_simple" match is also performed to handle
  //         the case where the label has no embedded spaces and no
  //         braces.
  std::regex drv_rexp("^\\s*DRV\\s+[{]([^}]*)[}]\\s+([-+e0-9.]+)\\s*$");
  std::regex drv_rexp_simple("^\\s*DRV\\s+(\\S+)\\s+([-+e0-9.]+)\\s*$");
  std::regex aux_rexp("^\\s*AUX\\s+[{]([^}]*)[}]\\s+([-+e0-9.]+)\\s*$");
  std::regex aux_rexp_simple("^\\s*AUX\\s+(\\S+)\\s+([-+e0-9.]+)\\s*$");

  ClearDerivedData();
  ClearAuxData();
  for(auto record : desc_records) {
    std::smatch match;
    if(std::regex_search(record,match,drv_rexp)
       || std::regex_search(record,match,drv_rexp_simple)) {
      double val = -42.4242;
      try {
        val = std::stod(match[2]);
      } catch(...) {
        std::string msg
          = "Restart file derived data conversion failure in record "
          + record + " reading restart file " + std::string(filename);
        OXS_THROW(Oxs_BadParameter,msg);
      }
      if(!AddDerivedData(match[1],val)) {
        std::string msg
          = std::string("Error detected during Oxs_SimState::RestoreState; ");
        msg += std::string("AddDerivedData() error, repeated name?"
                      " In input file ");
        msg += std::string(filename);
        OXS_THROW(Oxs_BadParameter,msg);
      }
    } else if(std::regex_search(record,match,aux_rexp)
              || std::regex_search(record,match,aux_rexp_simple)) {
      double val = -42.42;
      try {
        val = std::stod(match[2]);
      } catch(...) {
        std::string msg
          = "Restart file auxiliary data conversion failure in record "
          + record + " reading restart file " + std::string(filename);
        OXS_THROW(Oxs_BadParameter,msg);
      }
      AddAuxData(match[1],val);
    } else {
      // std::cout << "Ignoring Desc record: " << record << std::endl;
    }
  }

  // Check that current problem matches restored problem.
  if(director->CheckRestartCrc() && director->GetMifCrc()!=mif_crc) {
    char buf[4096];
    Oc_Snprintf(buf,sizeof(buf),
		"Error detected during Oxs_SimState::RestoreState;"
		" CRC of current problem (%lu) doesn't match"
		" CRC (%lu) saved in checkpoint file (%.2048s).",
		static_cast<unsigned long>(director->GetMifCrc()),
		static_cast<unsigned long>(mif_crc),
		filename);
    OXS_THROW(Oxs_BadUserInput,buf);
  }
  if(director->CheckRestartCrc()
     && !director->CheckMifParameters(mif_params)) {
    char buf[4096];
    std::string current_params = director->GetMifParameters();
    Oc_Snprintf(buf,sizeof(buf),
		"Error detected during Oxs_SimState::RestoreState;"
		" Parameters of current problem (%.1024s) don't match"
		" Parameters (%.1024s) saved in checkpoint file (%.1024s).",
		current_params.c_str(),mif_params.c_str(),filename);
    OXS_THROW(Oxs_BadUserInput,buf);
  }

  export_MIF_info = mif_filename;
}

#ifndef NDEBUG
std::string
Oxs_SimState::DumpStateOverview() const
{
    std::string buf;
    buf += std::string("*** State ")
      + Oc_MakeString(Id()) + std::string(" overview *************************");
    buf += std::string("\n Previous state: ") + Oc_MakeString(previous_state_id);
    buf += std::string("\n Stage number: ") + Oc_MakeString(stage_number);
    buf += std::string("\n Iteration count: ") + Oc_MakeString(iteration_count);
    buf += std::string("\n Status step: ") + StatusToString(step_done) +
           std::string(", stage: ") + StatusToString(step_done) +
           std::string(", run: ") + StatusToString(run_done);
    buf += std::string("\n Scalar derived values---");
    for(const auto& cit : derived_data) {
      buf += std::string("\n  ") + cit.first
        + std::string(" : ") + Oc_MakeString(cit.second);
    }
    buf += std::string("\n Scalar field derived values---");
    for(const auto& cit : derived_scalar_meshvalue_data) {
      buf += std::string("\n  ") + cit.first
        + std::string(" : @") + Oc_MakeString(cit.second.GetArrayBlock());
    }
    buf += std::string("\n ThreeVector field derived values---");
    for(const auto& cit : derived_threevector_meshvalue_data) {
      buf += std::string("\n  ") + cit.first
        + std::string(" : @") + Oc_MakeString(cit.second.GetArrayBlock());
    }
    buf += std::string("\n Auxiliary scalar values---");
    for(const auto& cit : auxiliary_data) {
      buf += std::string("\n  ") + cit.first
        + std::string(" : ") + Oc_MakeString(cit.second);
    }
    return buf;
  }
#endif // NDEBUG
