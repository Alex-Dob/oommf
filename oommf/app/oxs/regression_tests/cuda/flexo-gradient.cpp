// Standalone C++11 regression for the EDMI field and discrete energy.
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
  double operator[](int a) const { return a==0 ? x : (a==1 ? y : z); }
};

static int checks = 0;
static double worst = 0;
static void check(const char* label, double got, double expected) {
  const double diff=std::abs(got-expected);
  if(!(diff<2e-12)) {
    std::fprintf(stderr,"%s: %.17g, expected %.17g\n",label,got,expected);
    std::exit(1);
  }
  worst=std::max(worst,diff);
  ++checks;
}

static double dot(Vec a, Vec b) {
  return a.x*b.x+a.y*b.y+a.z*b.z;
}

// Independent component sums. dm[a][j] = partial_a m_j. Contract the
// antisymmetric/symmetric parts of the Jacobians instead of using curls.
static void test(int nx,int ny,int nz,bool mask,double b1,double b2) {
  const int count=nx*ny*nz;
  const int size[]={nx,ny,nz}, step[]={1,nx,nx*ny};
  const double inv[]={1.1,0.7,1.5};
  std::mt19937 rng(42);
  std::uniform_real_distribution<double> u(-1,1);
  std::vector<Vec> m(count), e(count);
  std::vector<double> ms(count,1.);
  for(int i=0;i<count;++i) {
    const double x=u(rng), y=u(rng), z=u(rng);
    m[i]=Vec(x,y,z)*(1/std::sqrt(x*x+y*y+z*z));
    e[i]=Vec(u(rng),u(rng),u(rng));
    if(mask && i%5==1) ms[i]=0.;
  }

  for(int i=0;i<count;++i) {
    if(!ms[i]) continue;
    double dm[3][3]={}, de[3][3]={}, grad[3]={}, normal[3]={};
    for(int a=0;a<3;++a) {
      const int pos=i/step[a]%size[a];
      for(int sign : {-1,1}) {
        const int q=i+sign*step[a];
        if(pos+sign<0 || pos+sign>=size[a] || !ms[q]) {
          normal[a]+=sign*inv[a];
          continue;
        }
        const double weight=0.5*sign*inv[a];
        for(int j=0;j<3;++j) {
          dm[a][j]+=weight*(m[q][j]-m[i][j]);
          de[a][j]+=weight*(e[q][j]-e[i][j]);
        }
        grad[a]+=weight*(dot(m[q],e[q])-dot(m[i],e[i]));
      }
    }
    const double div=dm[0][0]+dm[1][1]+dm[2][2];
    const Vec nd(normal[0],normal[1],normal[2]);
    const Vec B=nd*(b1*dot(m[i],e[i]))-e[i]*(b2*dot(m[i],nd));
    for(bool boundary : {false,true}) {
      Vec h;
      double energy;
      const Vec p=FlexoMECell(m,e,ms,i,i%nx,i/nx%ny,i/(nx*ny),nx,ny,nz,
                              inv[0],inv[1],inv[2],b1,b2,h,energy,boundary);
      double density=0.;
      for(int a=0;a<3;++a) {
        double pa=-b1*m[i][a]*div;
        double ha=(b1+b2)*(e[i][a]*div-grad[a]);
        for(int j=0;j<3;++j) {
          pa-=b2*m[i][j]*(dm[a][j]-dm[j][a]);
          ha+=b2*m[i][j]*(de[a][j]+de[j][a]);
        }
        if(boundary) ha+=B[a]*dot(m[i],m[i])-m[i][a]*dot(m[i],B);
        check("polarization (4)",p[a],pa);
        check("field (8),(22)",h[a],ha);
        density-=e[i][a]*pa;
      }
      check("energy (4)",energy,density);
    }
  }
}

// Check the variation of the *sum* of (4) against the full field (8)+(22).
// Perturbations stay on the unit sphere, so longitudinal fields drop out.
// Include faces, corners, anisotropic cell sizes and a nonmagnetic hole.
static void gradient(double b1,double b2,bool hole) {
  const int nx=4,ny=5,nz=6,count=nx*ny*nz;
  std::vector<Vec> m(count), e(count,Vec(0.4,-0.3,1.));
  std::vector<double> ms(count,1.);
  if(hole) ms[1+nx*(2+ny*3)]=0.;
  for(int i=0;i<count;++i) {
    const Vec r(std::sin(0.31*i+0.2),std::cos(1.7*i),std::sin(0.4*i-1.5));
    m[i]=r*(1./std::sqrt(dot(r,r)));
  }
  auto cell = [&](int i,Vec& g) {
    double density;
    FlexoMECell(m,e,ms,i,i%nx,i/nx%ny,i/(nx*ny),nx,ny,nz,
                1.1,0.7,1.5,b1,b2,g,density);
    return density;
  };
  auto sum = [&]() {
    long double total=0.;
    Vec g;
    for(int j=0;j<count;++j) if(ms[j]) total+=cell(j,g);
    return total;
  };
  const double eps=1e-5;
  double max_error=0.;
  int variations=0;
  for(int i=0;i<count;++i) {
    if(!ms[i]) continue;
    Vec g;
    cell(i,g);
    const Vec r=m[i], axis(r.y,-r.x,0.);
    const Vec t=axis*(1./std::sqrt(dot(axis,axis)));
    for(Vec dir : {t,Vec(-r.z*t.y,r.z*t.x,r.x*t.y-r.y*t.x)}) {
      m[i]=r*std::cos(eps)-dir*(-std::sin(eps));
      const long double plus=sum();
      m[i]=r*std::cos(eps)-dir*std::sin(eps);
      const long double minus=sum();
      m[i]=r;
      const double err=std::abs(double((plus-minus)/(2*eps))-dot(g,dir));
      if(!(err<1e-8)) {
        std::fprintf(stderr,"Gradient mismatch at cell %d: %.9g\n",i,err);
        std::exit(1);
      }
      max_error=std::max(max_error,err);
      ++variations;
    }
  }
  std::printf("PASS EDMI gradient: %d variations, max error %.3g\n",
              variations,max_error);
}

// m=(sin(theta),0,cos(theta)), E=z, b1=b2=h=mu0 Ms=1, 2A=1/k.
// Equal bond weights give sin(u)=k*cos(u) on both free ends.
static void spiral(int n) {
  const double k=16./n;
  const double u=std::atan(k);
  std::vector<Vec> m(n),e(n,Vec(0,0,1));
  std::vector<double> ms(n,1.);
  for(int i=0;i<n;++i) {
    const double t=((n-1)*0.5-i)*u;
    m[i]=Vec(std::sin(t),0,std::cos(t));
  }
  for(int i=0;i<n;++i) {
    Vec h;
    double energy;
    FlexoMECell(m,e,ms,i,i,0,0,n,1,1,1.,1.,1.,1.,1.,h,energy);
    const Vec tangent(m[i].z,0,-m[i].x);
    double torque=-dot(h,tangent);
    if(i>0) torque+=dot(m[i-1]-m[i],tangent)/k;
    if(i+1<n) torque+=dot(m[i+1]-m[i],tangent)/k;
    check("spiral torque",torque,0.);
    const double weight = (i==0 || i==n-1 ? 0.5 : 1.);
    check("spiral energy",energy,-weight*std::sin(u));
  }
}

int main() {
  for(bool mask : {false,true}) {
    test(1,1,1,mask,0.8,-0.4);
    test(2,1,1,mask,0.8,-0.4);
    test(1,5,1,mask,0.8,0.);
    test(1,1,7,mask,0.,0.9);
    test(3,4,1,mask,0.7,0.7);
    test(4,5,6,mask,1.1,-0.3);
    test(4,5,6,mask,-0.7,0.7);
  }
  for(int n=2;n<=1024;n*=2) spiral(n);
  gradient(1.,1.,false);
  gradient(1.,0.6,true);
  std::printf("PASS EDMI: %d scalar checks, max abs error %.3g\n",checks,worst);
}
