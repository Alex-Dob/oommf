/* FILE: demagtensor.h            -*-Mode: c++-*-
 *
 * Oxs_DemagTensor base class declaration.
 */

#ifndef _OXS_DEMAGTENSOR
#define _OXS_DEMAGTENSOR

#include "ext.h"
#include "fft3v.h"     // OXS_FFT_REAL_TYPE
#include "oxsarray.h"  // Oxs_3DArray

/* End includes */

class Oxs_DemagTensor : public Oxs_Ext {
public:
  Oxs_DemagTensor() = delete;
  Oxs_DemagTensor
  (const char* name,      // Child instance id
   Oxs_Director* newdtr,  // App director
   const char* argstr)    // MIF input block parameters
    : Oxs_Ext(name,newdtr,argstr) {}
  virtual ~Oxs_DemagTensor() noexcept {}

  struct A_coefs {
  public:
    OXS_FFT_REAL_TYPE A00;
    OXS_FFT_REAL_TYPE A01;
    OXS_FFT_REAL_TYPE A02;
    OXS_FFT_REAL_TYPE A11;
    OXS_FFT_REAL_TYPE A12;
    OXS_FFT_REAL_TYPE A22;
    A_coefs() {}
    A_coefs(OXS_FFT_REAL_TYPE iA00,OXS_FFT_REAL_TYPE iA01,
            OXS_FFT_REAL_TYPE iA02,OXS_FFT_REAL_TYPE iA11,
            OXS_FFT_REAL_TYPE iA12,OXS_FFT_REAL_TYPE iA22)
      : A00(iA00), A01(iA01), A02(iA02), A11(iA11), A12(iA12), A22(iA22) {}
    A_coefs& operator+=(const A_coefs& other) {
      A00 += other.A00;   A01 += other.A01;   A02 += other.A02;
      A11 += other.A11;   A12 += other.A12;   A22 += other.A22;
      return *this;
    }
    A_coefs& operator*=(OXS_FFT_REAL_TYPE scalar) {
      A00 *= scalar;   A01 *= scalar;   A02 *= scalar;
      A11 *= scalar;   A12 *= scalar;   A22 *= scalar;
      return *this;
    }
    friend A_coefs operator*(OXS_FFT_REAL_TYPE scalar,
                             const A_coefs& rhs);
  };

  virtual void FillDemagTensor
  (const Oxs_Mesh* mesh,
   Oxs_3DArray<Oxs_DemagTensor::A_coefs>& Atensor) =0;
  // NB: It is the responsibility of FillDemagTensor to allocate
  //     Atensor memory to size matching *mesh import.

};

inline bool operator==
(const Oxs_DemagTensor::A_coefs& lhs,
 const Oxs_DemagTensor::A_coefs& rhs)
{
  return (lhs.A00 == rhs.A00) && (lhs.A01 == rhs.A01)
    && (lhs.A02 == rhs.A02) && (lhs.A11 == rhs.A11)
    && (lhs.A12 == rhs.A12) && (lhs.A22 == rhs.A22);
}

inline Oxs_DemagTensor::A_coefs operator*
(OXS_FFT_REAL_TYPE scalar,
 const Oxs_DemagTensor::A_coefs& rhs)
{
  return Oxs_DemagTensor::A_coefs(scalar*rhs.A00,scalar*rhs.A01,
                 scalar*rhs.A02,scalar*rhs.A11,
                 scalar*rhs.A12,scalar*rhs.A22);
}

#endif // _OXS_DEMAGTENSOR
