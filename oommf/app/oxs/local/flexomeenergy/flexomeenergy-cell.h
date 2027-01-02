#ifndef OXS_FLEXOMEENERGY_CELL_H
#define OXS_FLEXOMEENERGY_CELL_H

#ifdef __CUDACC__
#define FLEXOME_CELL_INLINE __host__ __device__ inline
#else
#define FLEXOME_CELL_INLINE inline
#endif

// Each end of a magnetic bond contributes half its difference. Missing
// neighbours contribute zero, so a free face never doubles the other bond.
// The same operator is used for (4), (8) and deferred polarization output.
template<class Vector, class Array, class Real, class Index>
FLEXOME_CELL_INLINE Vector FlexoMEDifference(const Array& values, Index i, Index stride,
                                           bool minus, bool plus, Real inverse)
{
  const Index left = minus ? i-stride : i;
  const Index right = plus ? i+stride : i;
  return (values[right]-values[left])*(Real(0.5)*inverse);
}

template<class Vector>
FLEXOME_CELL_INLINE auto FlexoMEDot(const Vector& a, const Vector& b) -> decltype(a.x)
{
  return a.x*b.x + a.y*b.y + a.z*b.z;
}

template<class Vector>
FLEXOME_CELL_INLINE Vector FlexoMECross(const Vector& a, const Vector& b)
{
  return Vector(a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x);
}

template<class Vector, class Real>
FLEXOME_CELL_INLINE Vector FlexoMEPolarization(
    const Vector& m, const Vector& dm_dx, const Vector& dm_dy, const Vector& dm_dz,
    Real b1, Real b2)
{
  const Real div_m = dm_dx.x + dm_dy.y + dm_dz.z;
  const Vector rot_m(dm_dy.z-dm_dz.y,dm_dz.x-dm_dx.z,dm_dx.y-dm_dy.x);
  const Vector cross = FlexoMECross(m,rot_m);
  return Vector(-b1*m.x*div_m-b2*cross.x,-b1*m.y*div_m-b2*cross.y,
                -b1*m.z*div_m-b2*cross.z);
}

// A nonmagnetic neighbour is a free face. Opposite exposed faces cancel
// in n^d. Differentiate m.E as a scalar, including for nonuniform E.
template<class Vector, class Spins, class Fields, class Mask,
         class Index, class Real>
FLEXOME_CELL_INLINE Vector FlexoMEAxis(
    const Spins& spins, const Fields& electric, const Mask& ms,
    Index i, Index pos, Index length, Index stride, Real inv,
    Vector& de, Real& d_dot, Real& nd)
{
  const bool minus = pos>0 && ms[i-stride]!=0;
  const bool plus = pos+1<length && ms[i+stride]!=0;
  const Index left = minus ? i-stride : i;
  const Index right = plus ? i+stride : i;
  const Real scale = Real(0.5)*inv;
  // D + D^T is the signed full inverse spacing on exposed faces.
  // This is the normal in (22); do not apply the half weight to nd.
  nd = minus==plus ? Real(0) : (plus ? -inv : inv);
  de = (electric[right]-electric[left])*scale;
  d_dot = (FlexoMEDot(spins[right],electric[right])
           -FlexoMEDot(spins[left],electric[left]))*scale;
  return FlexoMEDifference<Vector>(spins,i,stride,minus,plus,inv);
}

// CPU and CUDA multiply field_term by -1/(mu0 Ms). For uniform E with
// (22) enabled this gives the constrained energy gradient's torque.
template<class Vector, class Spins, class Fields, class Mask,
         class Index, class Real>
FLEXOME_CELL_INLINE Vector FlexoMECell(
    const Spins& spins, const Fields& electric, const Mask& ms,
    Index i, Index x, Index y, Index z, Index nx, Index ny, Index nz,
    Real ix, Real iy, Real iz, Real b1, Real b2, Vector& field_term, Real& ei,
    bool edmi_boundary=true)
{
  Vector ex(0.,0.,0.), ey(0.,0.,0.), ez(0.,0.,0.);
  Vector grad(0.,0.,0.), nd(0.,0.,0.);
  const Vector dx = FlexoMEAxis<Vector>(spins,electric,ms,i,x,nx,Index(1),ix,ex,grad.x,nd.x);
  const Vector dy = FlexoMEAxis<Vector>(spins,electric,ms,i,y,ny,nx,iy,ey,grad.y,nd.y);
  const Vector dz = FlexoMEAxis<Vector>(spins,electric,ms,i,z,nz,nx*ny,iz,ez,grad.z,nd.z);
  const Vector m = spins[i], E = electric[i];
  const Vector P = FlexoMEPolarization(m,dx,dy,dz,b1,b2);
  ei = -FlexoMEDot(E,P); // (4)

  // (8) including the derivatives of the prescribed electric field.
  const Real div = dx.x + dy.y + dz.z;
  const Vector adv(m.x*ex.x+m.y*ey.x+m.z*ez.x,
                   m.x*ex.y+m.y*ey.y+m.z*ez.y,
                   m.x*ex.z+m.y*ey.z+m.z*ez.z);
  const Vector curl(ey.z-ez.y,ez.x-ex.z,ex.y-ey.x);
  const Vector cross = FlexoMECross(m,curl);
  field_term = Vector((b1+b2)*(E.x*div-grad.x)+b2*(2*adv.x+cross.x),
                      (b1+b2)*(E.y*div-grad.y)+b2*(2*adv.y+cross.y),
                      (b1+b2)*(E.z*div-grad.z)+b2*(2*adv.z+cross.z));

  // (22) adds a positive double cross to H. Each exposed face
  // contributes its outward normal divided by its own cell spacing.
  if(edmi_boundary && (nd.x!=0 || nd.y!=0 || nd.z!=0)) {
    const Vector B = nd*(b1*FlexoMEDot(m,E)) - E*(b2*FlexoMEDot(m,nd));
    field_term = field_term - FlexoMECross(m,FlexoMECross(m,B));
  }
  return P;
}

#undef FLEXOME_CELL_INLINE
#endif
