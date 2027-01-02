#ifndef _FLEXOMEENERGY_H
#define _FLEXOMEENERGY_H

#include <memory>

#include "oc.h"
#include "director.h"
#include "chunkenergy.h"
#include "energy.h"
#include "meshvalue.h"
#include "simstate.h"
#include "threevector.h"
#include "vectorfield.h"
#include "scalarfield.h"
#include "output.h"

class FlexoMECuda;

class FlexoMEEnergy : public Oxs_ChunkEnergy {
private:
  Oxs_OwnedPointer<Oxs_VectorField> E_field;  // электрическое поле
  mutable Oxs_MeshValue<ThreeVector> E_cached;  // кэш электрического поля
  OC_REAL8m b1;  // константа b1
  OC_REAL8m b2;  // константа b2

  mutable Oxs_Lock::ID_TYPE mesh_id;
  bool edmi_boundary = true; // Include (22) unless isolating the bulk field.
  bool use_cuda = false;
  bool profile = false;
  bool share_spins = false;
  mutable unsigned long long shared_spin_calls = 0;
  mutable unsigned long long reused_spin_uploads = 0;
  mutable unsigned long long summed_output_calls = 0;
  mutable double cuda_seconds = 0.0;
  mutable unsigned long long cuda_calls = 0;
  mutable Oxs_Lock::ID_TYPE polarization_state = 0;
  mutable std::shared_ptr<FlexoMECuda> cuda_plan;
  void PrepareCuda(const Oxs_SimState&, const Oxs_ComputeEnergyDataThreaded&) const;
  void CopyCudaRange(Oxs_ComputeEnergyDataThreaded&, OC_INDEX, OC_INDEX) const;
  void FinalizeCuda(const Oxs_SimState&, Oxs_ComputeEnergyDataThreadedAux&) const;
  void EnsurePolarization(const Oxs_SimState&);

  // Массивы для хранения поляризации (на каждой итерации)
  mutable Oxs_MeshValue<ThreeVector> polarization;
  mutable Oxs_MeshValue<OC_REAL8m> polarization_x;
  mutable Oxs_MeshValue<OC_REAL8m> polarization_y;
  mutable Oxs_MeshValue<OC_REAL8m> polarization_z;

  // Выходные данные
  Oxs_ScalarOutput<FlexoMEEnergy> Px_output;
  Oxs_ScalarOutput<FlexoMEEnergy> Py_output;
  Oxs_ScalarOutput<FlexoMEEnergy> Pz_output;
  Oxs_ScalarOutput<FlexoMEEnergy> P_total_output;
  Oxs_VectorFieldOutput<FlexoMEEnergy> P_vector_output;
  Oxs_VectorFieldOutput<FlexoMEEnergy> P_integral_output;

  void UpdateDerivedOutputs(const Oxs_SimState& state);
  void FillPolarizationVectorOutput(const Oxs_SimState& state);
  void FillIntegralPolarizationOutput(const Oxs_SimState& state);

protected:
  virtual void GetEnergy(const Oxs_SimState& state,
                         Oxs_EnergyData& oed) const {
    GetEnergyAlt(state, oed);
  }

  virtual void ComputeEnergy(const Oxs_SimState& state,
                             Oxs_ComputeEnergyData& oced) const {
    ComputeEnergyAlt(state, oced);
  }

  virtual void ComputeEnergyChunkInitialize
  (const Oxs_SimState& state,
   Oxs_ComputeEnergyDataThreaded& ocedt,
   Oc_AlignedVector<Oxs_ComputeEnergyDataThreadedAux>& thread_ocedtaux,
   int number_of_threads) const;

  virtual void ComputeEnergyChunkFinalize
  (const Oxs_SimState& state,
   Oxs_ComputeEnergyDataThreaded& ocedt,
   Oc_AlignedVector<Oxs_ComputeEnergyDataThreadedAux>& thread_ocedtaux,
   int number_of_threads) const;

  virtual void ComputeEnergyChunk(const Oxs_SimState& state,
                                  Oxs_ComputeEnergyDataThreaded& ocedt,
                                  Oxs_ComputeEnergyDataThreadedAux& ocedtaux,
                                  OC_INDEX node_start,
                                  OC_INDEX node_stop,
                                  int threadnumber) const;

public:
  virtual const char* ClassName() const;
  bool SupportsCudaStageTorque() const override { return use_cuda && share_spins; }
  FlexoMEEnergy(const char* name, Oxs_Director* newdtr, const char* argstr);
  virtual ~FlexoMEEnergy();
  virtual OC_BOOL Init();
};

#endif // _FLEXOMEENERGY_H
