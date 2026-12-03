/* FILE: timeevolver.cc                 -*-Mode: c++-*-
 *
 * Abstract time evolver class
 *
 */

#include "director.h"
#include "timeevolver.h"

#include "energy.h"

/* End includes */

// Constructors
Oxs_TimeEvolver::Oxs_TimeEvolver
(const char* name,     // Child instance id
 Oxs_Director* newdtr) // App director
  : Oxs_Evolver(name,newdtr), energy_calc_count(0)
{}

Oxs_TimeEvolver::Oxs_TimeEvolver
(const char* name,
 Oxs_Director* newdtr,
 const char* argstr)      // MIF block argument string
  : Oxs_Evolver(name,newdtr,argstr), energy_calc_count(0)
{
  total_energy_output.Setup(this,InstanceName(),
                            "Total energy","J",
                            &Oxs_TimeEvolver::UpdateEnergyOutputs);
  energy_calc_count_output.Setup(this,InstanceName(),
                           "Energy calc count","",
                           &Oxs_TimeEvolver::FillEnergyCalcCountOutput);

  total_energy_density_output.Setup(this,InstanceName(),
                           "Total energy density","J/m^3",
                           &Oxs_TimeEvolver::UpdateEnergyOutputs);
  total_field_output.Setup(this,InstanceName(),
                           "Total field","A/m",
                           &Oxs_TimeEvolver::UpdateEnergyOutputs);
  /// Note: MSVC++ 6.0 requires fully qualified member names

  total_energy_output.Register(director,-5);
  energy_calc_count_output.Register(director,-5);
  total_energy_density_output.Register(director,-5);
  total_field_output.Register(director,-5);

  // Eventually, caching should be handled by controlling Tcl script.
  // Until then, request caching of scalar energy output by default.
  total_energy_output.CacheRequestIncrement(1);

}


OC_BOOL Oxs_TimeEvolver::Init()
{
#if REPORT_TIME
  Oc_TimeVal cpu,wall;
  steponlytime.GetTimes(cpu,wall);
  if(double(wall)>0.0) {
    fprintf(stderr,"   Step-only    .....   %7.2f cpu /%7.2f wall,"
            " (%.1000s)\n",
            double(cpu),double(wall),InstanceName());
  }
  steponlytime.Reset();
#endif // REPORT_TIME

  energy_calc_count=0;

  // Release scratch space.
  temp_energy.Release();
  temp_field.Release();

  // Advertise "well known quantities" available for attaching to
  // Oxs_SimStates. This attachment is handled in the GetEnergies()
  // routine.
  director->SetWellKnownQuantityLabel
    (Oxs_Director::WellKnownQuantity::total_energy_density,
     DataName("Total energy density"));
  director->SetWellKnownQuantityLabel
    (Oxs_Director::WellKnownQuantity::total_H,
     DataName("Total field"));
  director->SetWellKnownQuantityLabel
    (Oxs_Director::WellKnownQuantity::total_mxH,
     DataName("mxH"));
  director->SetWellKnownQuantityLabel
    (Oxs_Director::WellKnownQuantity::dm_dt,
     DataName("dm/dt"));

  return Oxs_Evolver::Init();
}


Oxs_TimeEvolver::~Oxs_TimeEvolver()
{
#if REPORT_TIME
  Oc_TimeVal cpu,wall;
  steponlytime.GetTimes(cpu,wall);
  if(double(wall)>0.0) {
    fprintf(stderr,"   Step-only    .....   %7.2f cpu /%7.2f wall,"
            " (%.1000s)\n",
            double(cpu),double(wall),InstanceName());
  }
#endif // REPORT_TIME
}


// OOMMF 20201225 API interface. Children are encouraged to use this
// interface rather than accessing Oxs_ComputeEnergies directly, as this
// allows greater interface forward flexibility (which is especially
// important for third party extensions).
void Oxs_TimeEvolver::GetEnergies
(const Oxs_ComputeEnergiesImports& ocei,
 Oxs_ComputeEnergiesExports& ocee)
{
#if REPORT_TIME
  OC_BOOL sot_running = steponlytime.IsRunning();
  if(sot_running) {
    steponlytime.Stop();
  }
#endif // REPORT_TIME
  // TODO: Arrange for attaching "well known quantities" to Oxs_SimState.
  Oxs_ComputeEnergies(ocei,ocee);
  if(ocei.cuda_stage_torque) ++energy_calc_count;
#if REPORT_TIME
  if(sot_running) {
    steponlytime.Start();
  }
#endif // REPORT_TIME
}

// GetEnergyDensity: Note that mxH is returned, as opposed to MxH.  This
// relieves this routine from needing to know what Ms is, and saves an
// unneeded multiplication (since the evolver is just going to divide it
// back out again to calculate dm/dt (as opposed again to dM/dt)).  The
// returned energy array is average energy density for the corresponding
// cell in J/m^3; mxH is in A/m, pE_pt (partial derivative of E with
// respect to t) is in J/s.  Any of mxH or H may be nullptr, which
// disables assignment for that variable.  NB: This is a deprecated
// interface; new code should use the OOMMF 20201225 API void
// GetEnergies(const Oxs_ComputeEnergiesImports&,
// Oxs_ComputeEnergiesExports&) interface above.
void Oxs_TimeEvolver::GetEnergyDensity
(const Oxs_SimState& state,
 Oxs_MeshValue<OC_REAL8m>& energy,
 Oxs_MeshValue<ThreeVector>* mxH_req,
 Oxs_MeshValue<ThreeVector>* H_req,
 OC_REAL8m& pE_pt,
 OC_REAL8m& total_E,
 Oxs_EnergyPhaseProfile* phase_profile)
{
  GetEnergyDensity(state,&energy,mxH_req,H_req,pE_pt,total_E,phase_profile);
}

void Oxs_TimeEvolver::GetEnergyDensity
(const Oxs_SimState& state,
 Oxs_MeshValue<OC_REAL8m>* energy,
 Oxs_MeshValue<ThreeVector>* mxH_req,
 Oxs_MeshValue<ThreeVector>* H_req,
 OC_REAL8m& pE_pt, OC_REAL8m& total_E,
 Oxs_EnergyPhaseProfile* phase_profile, const void* device_spins,
 const Oxs_CudaTorqueConsumer* consumer,
 const std::vector<Oxs_Energy*>* selected_energies)
{
  // Update call count
  ++energy_calc_count;

  Oxs_MeshValue<ThreeVector>* H_fill = H_req;
  Oxs_MeshValue<ThreeVector>* field_cache = nullptr;
  if(total_field_output.GetCacheRequestCount()>0
     && total_field_output.GetCacheStateId() != state.Id()) {
    total_field_output.ResetCache(&state);
    field_cache = total_field_output.GetCacheBuffer(&state);
    if(H_fill==nullptr) H_fill = field_cache;
  }
  /// If field is requested by both H_req and total_field_output,
  /// then fill H_req first, and copy to field_cache at end.

  // Set up energy computation data structures
  UpdateFixedSpinList(state.mesh);
  Oxs_ComputeEnergiesImports ocei(*director,state,
                                  selected_energies ? *selected_energies : director->GetEnergyObjects(),
                                  GetFixedSpinList(),
                                  &temp_energy,&temp_field);
  ocei.phase_profile = phase_profile;
  ocei.cuda_stage_spins = device_spins;
  ocei.cuda_torque_consumer = consumer;
  Oxs_ComputeEnergiesExports ocee;
  const bool cache_energy = total_energy_density_output.GetCacheRequestCount()>0;
  ocei.cuda_allow_energy_omission = consumer && !cache_energy;
  Oxs_MeshValue<OC_REAL8m> cache_energy_storage;
  ocee.energy = energy ? energy : (cache_energy ? &cache_energy_storage : nullptr);
  ocee.H        = H_fill;
  ocee.mxH      = mxH_req;
  ocee.mxHxm    = nullptr;
  // Remaining ocee members are initialized to zero by default.

  GetEnergies(ocei,ocee);

  if(cache_energy) {
    // Energy density field output requested.  Copy results
    // to output cache.
    total_energy_density_output.ResetCache(&state);
    (*total_energy_density_output.GetCacheBuffer(&state)) = *ocee.energy;
    total_energy_density_output.SetCacheStateId(state.Id());
  }

  if(field_cache!=nullptr) {
    if(field_cache!=H_fill) {
      // Field requested by both H_req and total_field_output,
      // so copy from H_req to field_cache.
      *field_cache = *H_fill;
    }
    field_cache=nullptr; // Safety
    total_field_output.SetCacheStateId(state.Id());
  }

  pE_pt = ocee.pE_pt;
  total_E = ocee.energy_sum;
  if(!selected_energies) CacheTotalEnergy(state,total_E);
}

void Oxs_TimeEvolver::CacheTotalEnergy(const Oxs_SimState& state, OC_REAL8m total_E)
{
  if(total_energy_output.GetCacheRequestCount()>0) {
    total_energy_output.cache.state_id=0;
    total_energy_output.cache.value=total_E;
    total_energy_output.cache.state_id=state.Id();
  }
}

void Oxs_TimeEvolver::UpdateEnergyOutputs(const Oxs_SimState& state)
{
  if(state.Id()==0) { // Safety
    return;
  }
  Oxs_MeshValue<OC_REAL8m> energy(state.mesh);
  OC_REAL8m pE_pt;
  GetEnergyDensity(state,energy,nullptr,nullptr,pE_pt);
}

void Oxs_TimeEvolver::FillEnergyCalcCountOutput(const Oxs_SimState& state)
{
  energy_calc_count_output.cache.state_id=state.Id();
  energy_calc_count_output.cache.value
    = static_cast<OC_REAL8m>(energy_calc_count);
}
