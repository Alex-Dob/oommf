#ifndef OXS_FLEXOMEENERGY_CELL_H
#define OXS_FLEXOMEENERGY_CELL_H

#ifdef __CUDACC__
#define FLEXOME_CELL_INLINE __host__ __device__ inline
#else
#define FLEXOME_CELL_INLINE inline
#endif

template<class Vector, class Array, class Real, class Index>
FLEXOME_CELL_INLINE Vector FlexoMEDifference(const Array& values, Index i, Index stride,
                                           bool minus, bool plus, Real inverse)
{
  if(minus && plus) return (values[i+stride]-values[i-stride])*(Real(0.5)*inverse);
  if(plus) return (values[i+stride]-values[i])*inverse;
  if(minus) return (values[i]-values[i-stride])*inverse;
  return Vector(0.,0.,0.);
}

template<class Vector, class Real>
FLEXOME_CELL_INLINE Vector FlexoMEPolarization(
    const Vector& m, const Vector& dm_dx, const Vector& dm_dy, const Vector& dm_dz,
    Real b1, Real b2)
{
  const Real div_m = dm_dx.x + dm_dy.y + dm_dz.z;
  const Vector rot_m(dm_dy.z-dm_dz.y,dm_dz.x-dm_dx.z,dm_dx.y-dm_dy.x);
  const Vector cross(m.y*rot_m.z-m.z*rot_m.y,m.z*rot_m.x-m.x*rot_m.z,
                     m.x*rot_m.y-m.y*rot_m.x);
  return Vector(-b1*m.x*div_m-b2*cross.x,-b1*m.y*div_m-b2*cross.y,
                -b1*m.z*div_m-b2*cross.z);
}

template<class Vector, class Real>
FLEXOME_CELL_INLINE void FlexoMECell(
    const Vector& m, const Vector& E, const Vector& dm_dx, const Vector& dm_dy,
    const Vector& dm_dz, const Vector& dE_dx, const Vector& dE_dy, const Vector& dE_dz,
    const Vector& normal, Real idx1, Real idy1, Real idz1, Real b1, Real b2,
    Vector& H_eff, Real& ei)
{
  const Real div_m = dm_dx.x + dm_dy.y + dm_dz.z;
  const Vector rot_m(dm_dy.z-dm_dz.y,dm_dz.x-dm_dx.z,dm_dx.y-dm_dy.x);
  const Vector cross(m.y*rot_m.z-m.z*rot_m.y,m.z*rot_m.x-m.x*rot_m.z,
                     m.x*rot_m.y-m.y*rot_m.x);

  Real Hx =
          + (b1 + b2) * E.x * (dm_dy.y + dm_dz.z)
          + b2 * m.y * dE_dy.x
          - m.x * (b2 * (dE_dz.z + dE_dy.y) + b1 * dE_dx.x)
          - b1 * m.y * dE_dx.y
          + m.z * (b2 * dE_dz.x - b1 * dE_dx.z)
          - (b1 + b2) * E.y * dm_dx.y
          - (b1 + b2) * E.z * dm_dx.z;
  Real Hy =
          + b1 * (E.y * dm_dz.z
                  - m.x * dE_dy.x
                  - E.x * dm_dy.x - E.z * dm_dy.z)
          + m.z * (b2 * dE_dz.y - b1 * dE_dy.z)
          - m.y * (b1 * dE_dy.y + b2 * (dE_dz.z + dE_dx.x))
          + b2 * (E.y * dm_dz.z - E.x * dm_dy.x - E.z * dm_dy.z
                  + m.x * dE_dx.y)
          + (b1 + b2) * E.y * dm_dx.x;
  Real Hz =
          - b1 * m.z * dE_dz.z
          - (b1 + b2) * E.x * dm_dz.x
          - (b1 + b2) * E.y * dm_dz.y
          - b2 * m.z * dE_dy.y
          + m.y * (-b1 * dE_dz.y + b2 * dE_dy.z)
          + (b1 + b2) * E.z * dm_dy.y
          - b2 * m.z * dE_dx.x
          + m.x * (-b1 * dE_dz.x + b2 * dE_dx.z)
          + (b1 + b2) * E.z * dm_dx.x;

  if(normal.x*normal.x + normal.y*normal.y + normal.z*normal.z > 0) {
      Hx += b1*(normal.x * idx1 * E.x * m.x + normal.x * idx1 * E.y * m.y +
            normal.x * idx1 * E.z * m.z) +
            b2*(normal.y * idy1 * E.y *m.x + normal.z * idz1 * E.z * m.x -
            E.x * (normal.y * idy1 * m.y + normal.z * idz1 * m.z));
      Hy += b2 * (-normal.x * idx1 * E.y * m.x + normal.x * idx1 * E.x * m.y +
            normal.z * idz1 * E.z * m.y - normal.z * idz1 * E.y * m.z) +
            b1 * (normal.y * idy1 * E.x * m.x + normal.y * idy1 * E.y * m.y +
            normal.y * idy1 * E.z * m.z);
      Hz += b2 * (-normal.x * idx1 * E.z * m.x - normal.y * idy1 * E.z * m.y +
            normal.x * idx1 * E.x * m.z + normal.y * idy1 * E.y * m.z) +
            b1 * (normal.z * idz1 * E.x * m.x + normal.z * idz1 * E.y * m.y +
            normal.z * idz1 * E.z * m.z);
  }
  H_eff = Vector(Hx,Hy,Hz);
  const Real Edotm = E.x*m.x + E.y*m.y + E.z*m.z;
  const Real Edotcross = E.x*cross.x + E.y*cross.y + E.z*cross.z;
  ei = b1*Edotm*div_m + b2*Edotcross;
}

#undef FLEXOME_CELL_INLINE
#endif
