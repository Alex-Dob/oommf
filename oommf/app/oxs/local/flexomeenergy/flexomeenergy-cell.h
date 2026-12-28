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

// For e = b1*(E.m)*div(m) + b2*E.(m x curl(m)), return
// partial e / partial (D_axis m). The electric field is prescribed.
template<int axis, class Vector, class Real>
FLEXOME_CELL_INLINE Vector FlexoMEFlux(const Vector& m, const Vector& E,
                                      Real b1, Real b2)
{
  const Real dot = E.x*m.x + E.y*m.y + E.z*m.z;
  const Real ma = axis==0 ? m.x : (axis==1 ? m.y : m.z);
  const Real ea = axis==0 ? E.x : (axis==1 ? E.y : E.z);
  return Vector(axis==0 ? b1*dot : b2*(ea*m.x-ma*E.x),
                axis==1 ? b1*dot : b2*(ea*m.y-ma*E.y),
                axis==2 ? b1*dot : b2*(ea*m.z-ma*E.z));
}

// Gather column i of D, i.e. (D^T flux)[i]. Each neighbouring row
// uses its own centred or one-sided weight. An Ms=0 cell breaks the
// stencil just like an exterior face. This also handles runs of 1 or 2.
template<int axis, class Vector, class Spins, class Fields, class Mask,
         class Index, class Real>
FLEXOME_CELL_INLINE Vector FlexoMEAxis(
    const Spins& spins, const Fields& electric, const Mask& ms,
    Index i, Index pos, Index length, Index stride, Real inv,
    Real b1, Real b2, Vector& gradient)
{
  const bool minus = pos>0 && ms[i-stride]!=0;
  const bool plus = pos+1<length && ms[i+stride]!=0;
  if(minus!=plus) {
    const Vector self = FlexoMEFlux<axis>(spins[i],electric[i],b1,b2);
    gradient = gradient - self*(plus ? inv : -inv);
  }
  if(minus) {
    const bool centred = pos>1 && ms[i-2*stride]!=0;
    const Vector left = FlexoMEFlux<axis>(spins[i-stride],electric[i-stride],b1,b2);
    gradient = gradient - left*(centred ? -Real(0.5)*inv : -inv);
  }
  if(plus) {
    const bool centred = pos+2<length && ms[i+2*stride]!=0;
    const Vector right = FlexoMEFlux<axis>(spins[i+stride],electric[i+stride],b1,b2);
    gradient = gradient - right*(centred ? Real(0.5)*inv : inv);
  }
  return FlexoMEDifference<Vector>(spins,i,stride,minus,plus,inv);
}

// Uniform cell volume cancels in H = -gradient/(mu0 Ms). The caller
// handles nonmagnetic cells and the conversion from gradient to field.
template<class Vector, class Spins, class Fields, class Mask,
         class Index, class Real>
FLEXOME_CELL_INLINE Vector FlexoMECell(
    const Spins& spins, const Fields& electric, const Mask& ms,
    Index i, Index x, Index y, Index z, Index nx, Index ny, Index nz,
    Real ix, Real iy, Real iz, Real b1, Real b2, Vector& gradient, Real& ei)
{
  gradient = Vector(0.,0.,0.);
  const Vector dx = FlexoMEAxis<0,Vector>(spins,electric,ms,i,x,nx,Index(1),ix,b1,b2,gradient);
  const Vector dy = FlexoMEAxis<1,Vector>(spins,electric,ms,i,y,ny,nx,iy,b1,b2,gradient);
  const Vector dz = FlexoMEAxis<2,Vector>(spins,electric,ms,i,z,nz,nx*ny,iz,b1,b2,gradient);
  const Vector m = spins[i], E = electric[i];
  const Real div = dx.x + dy.y + dz.z;
  const Vector curl(dy.z-dz.y,dz.x-dx.z,dx.y-dy.x);
  // Direct derivative holding Dm fixed, plus the transpose terms above.
  gradient.x += b1*E.x*div + b2*(curl.y*E.z-curl.z*E.y);
  gradient.y += b1*E.y*div + b2*(curl.z*E.x-curl.x*E.z);
  gradient.z += b1*E.z*div + b2*(curl.x*E.y-curl.y*E.x);
  const Vector cross(m.y*curl.z-m.z*curl.y,m.z*curl.x-m.x*curl.z,
                     m.x*curl.y-m.y*curl.x);
  ei = b1*(E.x*m.x+E.y*m.y+E.z*m.z)*div
     + b2*(E.x*cross.x+E.y*cross.y+E.z*cross.z);
  return FlexoMEPolarization(m,dx,dy,dz,b1,b2);
}

#undef FLEXOME_CELL_INLINE
#endif
