/* FILE: colorquantity.cc                 -*-Mode: c++-*-
 *
 * Color quantities for use by Vf_Mesh objects.
 *
 */

#include <cmath>

#include "colorquantity.h"

/* End includes */     /* Optional directive to build.tcl */

namespace {  // Unnamed namespace
  // Note: Don't include "none" on the base quantity list.  Instead,
  // leave the mesh responsible for "none"; that way, the mesh can place
  // "none" at the end of the quantity list, and its GetDisplayList
  // routine can shortcircuit quantity evaluation.
  template <typename T>
  void GetVecShade_x
  (const Nb_Vec3<T>& v,
   Vf::ShadeVec& shade)
  { shade[0] = (1.+v.x)/2; }

  template <typename T>
  void GetVecShade_y
  (const Nb_Vec3<T>& v,
   Vf::ShadeVec& shade)
  { shade[0] = (1.+v.y)/2; }

  template <typename T>
  void GetVecShade_z
  (const Nb_Vec3<T>& v,
   Vf::ShadeVec& shade)
  { shade[0] = (1.+v.z)/2; }

  template <typename T>
  void GetVecShade_mag
  (const Nb_Vec3<T>& v,
   Vf::ShadeVec& shade)
  { shade[0] = sqrt(v.x*v.x + v.y*v.y + v.z*v.z); }

  template <typename T>
  void GetVecShade_xyangle
  (const Nb_Vec3<T>& v,
   Vf::ShadeVec& shade)
  {
    if(v.x==0. && v.y==0.) {
      shade[0] = 0.0;
    } else {
      shade[0] = Oc_Atan2(v.y,v.x)*(1./(2*PI));
      /// Range [-0.5:0.5]
      shade[0] = shade[0] - floor(shade[0]);    // Force into [0,1)
    }
    OC_REAL8 z = (v.z+1)/2;
    shade[1] = (z<0 ? 0 : (z>1 ? 1 : z)); // Force into [0,1]
#if 0 // DEBUG
    std::cerr << "XYANG: (" << v.x << "," << v.y << ","<< v.z
              << ") -> [" << shade[0] << "," << shade[1] << "]"
              << std::endl;
#endif// 0 DEBUG
  }

  template <typename T>
  void GetVecShade_xzangle
  (const Nb_Vec3<T>& v,
   Vf::ShadeVec& shade)
  {
    if(v.z==0. && v.x==0.) {
      shade[0] = 0.0;
    } else {
      shade[0] = Oc_Atan2(v.z,v.x)*(1./(2*PI));
      /// Range [-0.5:0.5]
      shade[0] = shade[0] - floor(shade[0]);    // Force into [0,1)
    }
    OC_REAL8 y = (v.y+1)/2;
    shade[1] = (y<0 ? 0 : (y>1 ? 1 : y)); // Force into [0,1]
  }

  template <typename T>
  void GetVecShade_yzangle
  (const Nb_Vec3<T>& v,
   Vf::ShadeVec& shade)
  {
    if(v.z==0. && v.y==0.) {
      shade[0] = 0.0;
    } else {
      shade[0] = Oc_Atan2(v.z,v.y)*(1./(2*PI));
      /// Range [-0.5:0.5]
      shade[0] = shade[0] - floor(shade[0]);    // Force into [0,1)
    }
    T x = (v.x+1)/2;
    shade[1] = (x<0 ? 0 : (x>1 ? 1 : x)); // Force into [0,1]
  }


  // Wrap the above into one class for easy T-specific instantiation.
  // (Instantiation registers name + {function, edgetype})
  template <typename T>
  class DefaultColorQuantityBundle {
  private:
    Vf_ColorQuantity<T> GVS_x;
    Vf_ColorQuantity<T> GVS_y;
    Vf_ColorQuantity<T> GVS_z;
    Vf_ColorQuantity<T> GVS_mag;
    Vf_ColorQuantity<T> GVS_xyangle;
    Vf_ColorQuantity<T> GVS_xzangle;
    Vf_ColorQuantity<T> GVS_yzangle;
  public:
    DefaultColorQuantityBundle() :
      GVS_x("x",GetVecShade_x),
      GVS_y("y",GetVecShade_y),
      GVS_z("z",GetVecShade_z),
      GVS_mag("mag",GetVecShade_mag),
      GVS_xyangle("xy-angle",
                  {GetVecShade_xyangle,Vf_ColorQuantity<T>::EdgeType::Periodic}),
      GVS_xzangle("xz-angle",
                  {GetVecShade_xzangle,Vf_ColorQuantity<T>::EdgeType::Periodic}),
      GVS_yzangle("yz-angle",
                  {GetVecShade_yzangle,Vf_ColorQuantity<T>::EdgeType::Periodic})
    {}
  };

  // Create a file-local instance for T=OC_REAL8
  DefaultColorQuantityBundle<OC_REAL8> dcqb;

} // unnamed namespace end

// File-scope initialization function. This is called from vf.cc. The
// C++ spec requires all variables defined at file scope to be created
// and initialized before any functions in that translation unit are
// called. The call to Vf_ColorQuantityInit from vf.cc ensures that the
// default color quantities in "dcqb" are created and registered before
// any vf library client code access.
//   Implementation of this C++ initialization rule may vary between
// compilers and OSes, so that initialization may occur on some
// platforms even without calling Vf_ColorQuantityInit. But don't rely
// on this.
void Vf_ColorQuantityInit() {}

#if 0 && DO_DEBUG
template <typename T>
void GetVecShade_foobar
(const Nb_Vec3<T>& v,
 Vf::ShadeVec& shade)
{}

int main(int,char**)
{
  std::cout << "Hello! These are the functions I know:" << std::endl;
  Vf_ColorQuantity<OC_REAL8>::PrintNames();
  std::cout << "Adding some more...\n";
  {
    Vf_ColorQuantity<OC_REAL8> alpha("alpha",GetVecShade_foobar);
    Vf_ColorQuantity<OC_REAL8>::PrintNames();
    std::cout << "---\n";
    Vf_ColorQuantity<OC_REAL8> beta("beta",GetVecShade_foobar);
    Vf_ColorQuantity<OC_REAL8>::PrintNames();
    std::cout << "---\n";
  }
  std::cout << "Destruction test...\n";
  Vf_ColorQuantity<OC_REAL8>::PrintNames();

  std::cout << "Access test...\n";
  Vf_ColorQuantity<OC_REAL8>::ColorQuantityAttributes attrib
    = Vf_ColorQuantity<OC_REAL8>::GetAttributes("z");
  Vf::ShadeVec shade;
  (*(attrib.fcn))({1.2,3.4,5.6},shade);
  std::cout << "z-value: " << shade[0] << std::endl;

  std::cout << "Bye!" << std::endl;
  return 0;
}
#endif // DO_DEBUG
