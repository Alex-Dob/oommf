// Standalone regression test. Compile with a C++11 or newer compiler.
#include "../../local/flexomeenergy/flexomeenergy-cell.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

struct Vec {
  double x,y,z;
  Vec(double a=0, double b=0, double c=0) : x(a),y(b),z(c) {}
  Vec operator-(Vec b) const { return Vec(x-b.x,y-b.y,z-b.z); }
  Vec operator*(double s) const { return Vec(x*s,y*s,z*s); }
};

static int checks = 0;
static double worst = 0;

static void test(int nx,int ny,int nz,bool mask,double b1,double b2) {
  const int count = nx*ny*nz;
  std::mt19937 rng(42);
  std::uniform_real_distribution<double> u(-1,1);
  std::vector<Vec> m(count), e(count), gradient(count);
  std::vector<double> ms(count,1.);
  for(int i=0;i<count;++i) {
    m[i]=Vec(u(rng),u(rng),u(rng));
    e[i]=Vec(u(rng),u(rng),u(rng));
    if(mask && i%5==1) ms[i]=0.;
  }
  auto energy = [&](bool save) {
    double sum=0.;
    for(int i=0;i<count;++i) {
      if(!ms[i]) continue;
      Vec g;
      double density;
      const Vec p=FlexoMECell(m,e,ms,i,i%nx,(i/nx)%ny,i/(nx*ny),
                             nx,ny,nz,1.1,0.7,1.5,b1,b2,g,density);
      if(save) gradient[i]=g;
      if(!(std::abs(density+p.x*e[i].x+p.y*e[i].y+p.z*e[i].z)<1e-12)) std::abort();
      sum+=density;
    }
    return sum;
  };
  energy(true);
  for(int i=0;i<count;++i) {
    double* components[]={&m[i].x,&m[i].y,&m[i].z};
    const double grad[]={gradient[i].x,gradient[i].y,gradient[i].z};
    for(int a=0;a<3;++a) {
      const double old=*components[a], eps=1e-4;
      *components[a]=old+eps;
      const double plus=energy(false);
      *components[a]=old-eps;
      const double minus=energy(false);
      *components[a]=old;
      const double err=std::abs((plus-minus)/(2*eps)-grad[a]);
      if(!(err<1e-8)) {
        std::fprintf(stderr,"cell %d axis %d error %.12g\n",i,a,err);
        std::exit(1);
      }
      worst=std::max(worst,err);
      ++checks;
    }
  }
}

int main() {
  test(1,1,1,false,.7,-.3);
  test(2,1,3,false,.7,-.3);
  test(3,2,1,true,.7,-.3);
  test(6,5,4,true,.7,-.3);
  test(6,5,4,false,1.,0.);
  test(6,5,4,false,0.,1.);
  std::printf("%d derivatives checked, maximum residual %.12g\n",checks,worst);
}
