/* FILE: demagv2tensor.cc            -*-Mode: c++-*-
 *
 * Implementation of volume averaged demagnetization tensor
 * with 1D and 2D PBC support using Euler-Maclaurin tail
 * approximation.
 */

////////////////////////////////////////////////////////////////////////
// TODO: THIS CODE CURRENTLY ASSUMES 2D PBC!!! /////////////////////////
////////////////////////////////////////////////////////////////////////

#include <algorithm>  // std::min,max
#include <future>     // std::async and friends

#include "oc.h" // Include OOMMF_THREADS macro in ocport.h
#include "nb.h"
#include "demagcoef.h"
#include "demagtensor.h"
#include "rectangularmesh.h"

/* End includes */

#ifndef ZERO_BRANCH_CODE
// Some of the off-diagonal demag tensor terms are perforce 0 in two of
// the coordinate planes. Set ZERO_BRANCH_CODE macro to 1 to enable
// checks for this any bypass the main computational branch. Set this
// to 0 to check how close to 0 the full computation gives.
// TODO: Make use of the trace condition, Nxx + Nyy + Nzz = 1 for
//       offset == 0, and Nxx + Nyy + Nzz = 0 for offset != 0.
# define ZERO_BRANCH_CODE 1
#endif


// See class Oxs_DemagV2Tensor below for entry code block

namespace OxsDemagV2Tensor { // Note no underscore after Oxs

  //////////////////////////////////////////////////////////////////////
  // Auxiliary functions >>>

  template <typename T>
  std::string GroupDigits(int precision, const T& x)
  { // Converts real value x in scientific format with spaces between
    // every fourth digit.
    std::stringstream ss;
    ss << std::scientific << std::setprecision(precision) << x;
    std::string a = ss.str();
    if(a.size()<1) return a;  // Empty string
    std::string b;
    if(isdigit(a.at(0))) {
      b += ' '; // Add leading space if first character is not - or +.
    }
    const int grpsize = 4;
    int grpcnt=-1;
    enum class Mode { Prefix, Body, Exponent };
    Mode mode = Mode::Prefix;
    for(char ch : a) {
      switch(mode) {
      case Mode::Prefix:
        if(ch == '.') mode = Mode::Body;
        break;
      case Mode::Body:
        if(ch == 'e') {
          mode = Mode::Exponent;
        } else if(++grpcnt >= grpsize) {
          b += " ";
          grpcnt = 0;
        }
        break;
      case Mode::Exponent:
        break;
      }
      b += ch;
    }
    return b;
  }

  struct ThreeVec {
  public:
    OC_REAL8m x;
    OC_REAL8m y;
    OC_REAL8m z;
    ThreeVec(OC_REAL8m a,OC_REAL8m b,OC_REAL8m c)
      : x(a), y(b), z(c) {}

    // Output control
    static int output_width;
    static int output_precision;
    static int output_group;
  };

  int ThreeVec::output_width(23);
  int ThreeVec::output_precision(16);
  int ThreeVec::output_group(0);

  ThreeVec operator+(const ThreeVec& a,const ThreeVec& b) {
    return ThreeVec(a.x+b.x, a.y+b.y, a.z+b.z);
  }
  ThreeVec operator*(OC_REAL8m c,const ThreeVec& a) {
    return ThreeVec(c*a.x, c*a.y, c*a.z);
  }
  std::ostream& operator << (std::ostream& os, const ThreeVec& r) {
    os.precision(r.output_precision);
    os << std::scientific
       << "("  << std::setw(r.output_width) << r.x
       << ", " << std::setw(r.output_width) << r.y
       << ", " << std::setw(r.output_width) << r.z
       << ")";
    return os;
  }

  enum class Direction {  X,  Y,  Z };

  template <Direction U>
  ThreeVec Increment(ThreeVec v,OC_REAL8m amount) {
    // Presumably compiler can optimize away the switch:
    switch(U) {
    case Direction::X: v.x += amount; break;
    case Direction::Y: v.y += amount; break;
    case Direction::Z: v.z += amount; break;
    }
    return v;
  }
  template <Direction U>
  OC_REAL8m SelectComponent(ThreeVec v) {
    // Presumably compiler can optimize away the switch:
    OC_REAL8m component = 0.0;
    switch(U) {
    case Direction::X: component = v.x; break;
    case Direction::Y: component = v.y; break;
    case Direction::Z: component = v.z; break;
    }
    return component;
  }

  template <class T>
  struct DemagTensor {
  public:
    // Tensor elements
    T Nxx;  T Nxy;  T Nxz;
    T Nyy;  T Nyz;  T Nzz;

    // Output control
    static int output_width;
    static int output_precision;
    static int output_group;

    // Constructors
    DemagTensor()
      : Nxx(0.0), Nxy(0.0), Nxz(0.0), Nyy(0.0), Nyz(0.0), Nzz(0.0) {}
    DemagTensor(T Nxx_,T Nxy_,T Nxz_,
                T Nyy_,T Nyz_,T Nzz_)
      : Nxx(Nxx_), Nxy(Nxy_), Nxz(Nxz_), Nyy(Nyy_), Nyz(Nyz_), Nzz(Nzz_) {}

    inline DemagTensor& operator+=(const DemagTensor& rhs) {
      Nxx += rhs.Nxx; Nxy += rhs.Nxy; Nxz += rhs.Nxz;
      Nyy += rhs.Nyy; Nyz += rhs.Nyz; Nzz += rhs.Nzz;
      return *this;
    }
  };

  template <class T> int DemagTensor<T>::output_width(23);
  template <class T> int DemagTensor<T>::output_precision(16);
  template <class T> int DemagTensor<T>::output_group(0);

  template <class T>
  DemagTensor<T> operator+(const DemagTensor<T>& a,const DemagTensor<T>& b) {
    DemagTensor<T> result = a;
    result += b;
    return result;
  }

  template <class T>
  std::ostream& operator << (std::ostream& os, const DemagTensor<T>& tensor) {
    os.precision(tensor.output_precision);
    os << std::scientific
       <<        std::setw(tensor.output_width) << tensor.Nxx
       << " " << std::setw(tensor.output_width) << tensor.Nxy
       << " " << std::setw(tensor.output_width) << tensor.Nxz
       << " " << std::setw(tensor.output_width) << tensor.Nyy
       << " " << std::setw(tensor.output_width) << tensor.Nyz
       << " " << std::setw(tensor.output_width) << tensor.Nzz;
    return os;
  }

  using DemagTensorXp = DemagTensor<Xp_DoubleDouble>;

  class ComputeDemagTensor {
  public:
    ComputeDemagTensor() = delete;
    ComputeDemagTensor(OC_REAL8m hu_,OC_REAL8m hv_,OC_REAL8m hw_)
      : hu(hu_), hv(hv_), hw(hw_),
        ANxx(hu_,hv_,hw_), ANxy(hu_,hv_,hw_),  ANxz(hu_,hv_,hw_),
        ANyy(hu_,hv_,hw_), ANyz(hu_,hv_,hw_),  ANzz(hu_,hv_,hw_) {
      // Note 1: The asymptotic forms AN?? use the default error and
      //    order settings. Currently those settings are 8*machine
      //    epsilon and asymptotic_order=11, resp. Adjust as necessary.
      //
      // Note 2: asympt_bdry is the smallest offset supported by the
      //    AN?? asymptotic forms. Any import r with |r| smaller that
      //    this throws an exception.
      OC_REAL8m asympt_bdry = ANxx.GetAsymptoticStart();
      farfield_offset_sq = asympt_bdry*asympt_bdry;
    }

    // Demag tensor compute with automatic near/far field selection
    inline DemagTensorXp Compute(OC_REAL8m ru,OC_REAL8m rv,OC_REAL8m rw) {
      DemagTensorXp wrk;
      if(ru*ru+rv*rv+rw*rw <= farfield_offset_sq) {
        // Compute tensor in near field using analytic form
        wrk = DemagTensorXp(Oxs_CalculateNxx(ru,rv,rw,hu,hv,hw),
                            Oxs_CalculateNxy(ru,rv,rw,hu,hv,hw),
                            Oxs_CalculateNxz(ru,rv,rw,hu,hv,hw),
                            Oxs_CalculateNyy(ru,rv,rw,hu,hv,hw),
                            Oxs_CalculateNyz(ru,rv,rw,hu,hv,hw),
                            Oxs_CalculateNzz(ru,rv,rw,hu,hv,hw));
      } else {
        // Compute tensor in far field using asymptotic form
        wrk = DemagTensorXp(ANxx.Asymptotic(ru,rv,rw),
                            ANxy.Asymptotic(ru,rv,rw),
                            ANxz.Asymptotic(ru,rv,rw),
                            ANyy.Asymptotic(ru,rv,rw),
                            ANyz.Asymptotic(ru,rv,rw),
                            ANzz.Asymptotic(ru,rv,rw));
      }
      return wrk;
    }

    OC_REAL8m GetAsymptoticStart() const {
      return ANxx.GetAsymptoticStart();
    }

  private:
#if 0 // Not used
    const int nominal_farfield_count = 1; // 100;
#endif
    const OC_REAL8m hu;
    const OC_REAL8m hv;
    const OC_REAL8m hw;
    Oxs_DemagNxxAsymptotic ANxx;
    Oxs_DemagNxyAsymptotic ANxy;
    Oxs_DemagNxzAsymptotic ANxz;
    Oxs_DemagNyyAsymptotic ANyy;
    Oxs_DemagNyzAsymptotic ANyz;
    Oxs_DemagNzzAsymptotic ANzz;
    OC_REAL8m farfield_offset_sq;
  };

  std::string MakeOvf2RectangularHeader
  (const std::string& title,
   const std::string& desc,
   const std::vector< std::string >& valuelabels,
   const std::vector< std::string >& valueunits,
   const std::string& meshunit,
   double xbase, double ybase, double zbase,
   double xstepsize, double ystepsize, double zstepsize,
   OC_INT8m xnodes, OC_INT8m ynodes, OC_INT8m znodes)
  {
    if(valuelabels.size() != valueunits.size() || valuelabels.size() == 0) {
      throw("ERROR in MakeOvf2RectangularHeader:"
            " Bad or mismatched label/units arrays");
    }
    std::stringstream ss;
    ss <<
      "# OOMMF OVF 2.0\n"
      "# Segment count: 1\n"
      "# Begin: Segment\n"
      "# Begin: Header\n";
    ss << "# Title: " << title << "\n";
    if(desc.size()>0) {
      ss << "# Desc: " << desc << "\n";
    }
    ss << "# meshunit: " << meshunit << "\n"
       << "# meshtype: rectangular\n"
       << "# xnodes: " << xnodes << "\n"
       << "# ynodes: " << ynodes << "\n"
       << "# znodes: " << znodes << "\n"
       << "# xbase: " << xbase << "\n"
       << "# ybase: " << ybase << "\n"
       << "# zbase: " << zbase << "\n"
       << "# xstepsize: " << xstepsize << "\n"
       << "# ystepsize: " << ystepsize << "\n"
       << "# zstepsize: " << zstepsize << "\n"
       << "# xmin: " << -0.5*xstepsize << "\n"
       << "# ymin: " << -0.5*ystepsize << "\n"
       << "# zmin: " << -0.5*zstepsize << "\n"
       << "# xmax: " << (xnodes - 0.5)*xstepsize << "\n"
       << "# ymax: " << (ynodes - 0.5)*ystepsize << "\n"
       << "# zmax: " << (znodes - 0.5)*zstepsize << "\n"
       << "# valuedim: " << valuelabels.size() << "\n"
       << "# valuelabels:";
    for(auto label : valuelabels) {
      if(label.size() == 0) {
        ss << " {}";
      } else {
        ss << " " << label;
      }
    }
    ss << "\n# valueunits:";
    for(auto units : valueunits) {
      if(units.size() == 0) {
        ss << " {}";
      } else {
        ss << " " << units;
      }
    }
    ss << "\n#\n"
       << "# End: Header\n";
    return ss.str();
  }

# if 0 // Disabled; use Oc_GetMaxThreadCount() instead.
  // Report number of processors apparently on the machine.  Ballpark
  // use only --- value is probably the number of threads, not cores,
  // and may include processors not accessible by current process.
  // Returns -1 if count could not be determined.
  int NumberOfProcessors()
  {
    int nprocs = 0;
# ifdef _WIN32
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    nprocs = info.dwNumberOfProcessors;
# else // Unix, Mac OSX
    nprocs = sysconf(_SC_NPROCESSORS_CONF);
# endif
    return (nprocs<1 ? -1 : nprocs);
  }
#endif // Disabled; use Oc_GetMaxThreadCount() instead.

  // <<< Auxiliary functions
  //////////////////////////////////////////////////////////////////////

  //////////////////////////////////////////////////////////////////////
  // Support functions >>>

  // Job chunk size decomposition:
  // Given N>0 and requested chunk (task) size C, return D, R, and P s.t.
  //
  //   (1) If C>=N or C<1 returns D=N, R=0, P=1
  //   (2) Else D>=C, P=floor(N/D), and R s.t. 0 <= N - D.P = R < P
  //
  // The job can then be subdivided into R chunks of size D+1,
  // and P-R chunks of size D.
  void JobChunkSize(OC_INT8m job_size,OC_INT8m chunk_request,
                    OC_INT8m& chunk_size,OC_INT8m& chunk_remainder,
                    OC_INT8m& piece_count) {
    assert(job_size>0);
    if(chunk_request >= job_size || chunk_request<1) {
      chunk_size = job_size;
      chunk_remainder = 0;
      piece_count = 1;
      return;
    }
    // NB: Each integer division below truncates the remainder, which,
    //     because the operands are positive, is equivalent to floor().
    OC_INT8m p = job_size / chunk_request;   // Tentative piece count
    OC_INT8m r = job_size - p*chunk_request; // Remainder, first round
    // Note that 0 <= r < chunk_request, but r may be > p. We want
    // r <= p so the remainder can be spread across some of the pieces.
    chunk_size = chunk_request + r/p;        // Final size
    piece_count = job_size / chunk_size;     // Final piece count
    chunk_remainder
      = job_size - piece_count*chunk_size;   // Final remainder
    return;
  }

  // n Choose r
  OC_REAL8m nCr(int n,int r) {
    assert(n>=0 && r>=0);
    // Computes C(n,r). Floating point arithmetic is used to provide
    // "soft" overflow. If desired, this could be changed to use integer
    // arithmetic, but be careful that the largest 64-bit unsigned
    // integer is 2^64 - 1 = 18446744073709551615 ~ 1.8e19 < 21! ~
    // 5.1e19. Double precision floating point can exact exactly
    // represent integers <= 2^53 ~ 9e15
    //
    // As discussed in NOTES IX, 19-Oct-2026, p193,
    //
    //     C(n,m) <= C(n,n/2) for all m,
    // and
    //     C(n,n/2) ~ sqrt(2/(n\pi)).2^n
    //
    // The largest value occurring in the following computation is
    // just before the final division, so that value is
    //
    //     C(n,r) . r <~ sqrt(n/(2\pi)).2^n
    //
    // Direct computation shows
    //
    //     C(52,26) . 26 > 1.289e16 > 2^53,
    //     C(51,25) . 25 < 6.199e15 < 2^53,
    //
    // the largest n for which C(n,r) can be exactly computed for all
    // r by this routine is n=51.
    if(r>n/2) r = n - r;
    if(r==0)  return 1.0;
    int numer = n - r + 1;
    int denom = 1;
    OC_REAL8m result = static_cast<OC_REAL8m>(numer);
    while(denom<r) {
      result = result*static_cast<OC_REAL8m>(++numer);
      result /= static_cast<OC_REAL8m>(++denom);
    }
    return result;
  }

  // Bernoulli numbers. Uses the definition with B_1 = -1/2.
  class Bernoulli {
  public:
    Bernoulli() = default;
    OC_REAL8m operator[](int n); // NB: This call is NOT re-entrant. If
    // used with threads each thread should have its own class instance.
  private:
    std::vector<OC_REAL8m> even_bernoulli
    = { 1., 1./6., -1./30., 1./42., -1./30., 5./66. };
  };
  OC_REAL8m Bernoulli::operator[](int n) {
    assert(n>=0);
    if(n==1)   return -0.5;
    if(n%2==1) return 0.0;
    n /= 2;
    // Check cache
    if(static_cast<size_t>(n)<even_bernoulli.size()) return even_bernoulli[n];
    // Otherwise, use recursive formula to compute and cache all B_n up
    // to and including the one we need.
    even_bernoulli.reserve(n+1);
    for(int k=static_cast<int>(even_bernoulli.size()); k<=n; ++k) {
      OC_REAL8m sum = 0.0;
      for(int j=1;j<k;++j) {
        sum += nCr(2*k,2*j)*even_bernoulli[j]/(2*(k-j)+1);
      }
      even_bernoulli.push_back(0.5 - 1.0/(2*k+1)-sum);
    }
    return even_bernoulli[n];
  }

  // <<< Support functions
  //////////////////////////////////////////////////////////////////////

  // Class representing polynomials in three variables.
  // Private instance variable "degree" tracks the maximum
  // degree across all elements in std::vector<Term> poly;
  class TriPoly {
  public:

    struct Term {
      // Represents the monomial coef.x^a.y^b.z^c
    public:
      OC_REAL8m coef;
      int       a;
      int       b;
      int       c;
      Term() : coef(0.0), a(0), b(0), c(0) {}
      Term(OC_REAL8m coef_in,int a_in,int b_in,int c_in)
        : coef(coef_in), a(a_in), b(b_in), c(c_in) {}

      Term& operator*=(const Term& other) {
        coef *= other.coef;  a += other.a;
        b += other.b;        c += other.c;
        return *this;
      }

      void RotateCoordsXYZ() {  // XYZ Cycle notation: X->Y->Z->X
        int t=c; c=b; b=a; a=t;
      }

      void RotateCoordsXZY() {  // XZY Cycle notation: X->Z->Y->X
        int t=c; c=a; a=b; b=t;
      }

      Term& InterchangeXY() {
        std::swap(a,b); return *this;
      }
      Term& InterchangeXZ() {
        std::swap(a,c); return *this;
      }
      Term& InterchangeYZ() {
        std::swap(b,c); return *this;
      }

      Term& TermDiff(const Term& deriv) {
        // Computes the derivative of *this wrt deriv, i.e.,
        //   deriv.coef *  D_x^deriv.a D_y^deriv.b D_z^deriv.c (*this)
        if(deriv.coef == 0.0 || coef == 0.0
           || a<deriv.a || b<deriv.b || c<deriv.c) {
          coef = 0.0; a = b = c = 0;
          return *this;
        }
        for(int i=0;i<deriv.a;++i) coef *= a--;
        for(int i=0;i<deriv.b;++i) coef *= b--;
        for(int i=0;i<deriv.c;++i) coef *= c--;
        coef *= deriv.coef;
        return *this;
      }
    };

    TriPoly() : degree(0) {}

    TriPoly(OC_REAL8m coef_in,int a_in,int b_in,int c_in) : degree(0) {
      // Initializes a monomial
      if(coef_in != 0.0) {
        Term term(coef_in,a_in,b_in,c_in);
        degree = std::max(degree,term.a + term.b + term.c);
        poly.push_back(term);
      }
    }


    TriPoly(const std::initializer_list<Term>& p_in) : degree(0), poly(p_in) {
      for(const Term& t : poly) {
        degree = std::max(degree,t.a + t.b + t.c);
      }
    }

    bool IsEmpty() const { return poly.empty(); }

    void Clear() {
      poly.clear(); degree=0;
    }

    void AppendTerm(const Term& term) {
      // NB: Does not append term if term.coef == 0.0
      if (term.coef == 0.0) return;
      degree = std::max(degree,term.a + term.b + term.c);
      poly.push_back(term);
    }

    void AppendTerm(OC_REAL8m coef_in,int a_in,int b_in,int c_in) {
      // NB: Does not append term if term.coef == 0.0
      AppendTerm(Term(coef_in,a_in,b_in,c_in));
    }

    TriPoly& operator+=(const TriPoly& other) {
      // NB: Be sure to handle case where &other == this!
      poly.reserve(poly.size()+other.poly.size());
      for(const Term& t : other.poly) {
        AppendTerm(t);
      }
      degree = std::max(degree,other.degree);
      Simplify();
      return *this;
    }

    TriPoly& operator*=(OC_REAL8m scale) {
      if(scale == 0.0) {
        Clear(); return *this;
      }
      for(Term& t : poly) {
        t.coef *= scale;
      }
      return *this;
    }

    TriPoly& operator*=(const Term& term) {
      if(term.coef == 0.0 || poly.size() == 0) {
        Clear(); return *this;
      }
      for(Term& t : poly) {
        t *= term;
      }
      degree += term.a + term.b + term.c;
      return *this;
    }

    TriPoly& operator*=(const TriPoly& other);

    OC_REAL8m Eval(OC_REAL8m x,OC_REAL8m z,OC_REAL8m y) const;

    TriPoly& Diff(const TriPoly& diff);

    const Term& operator[](int k) const { return poly[k]; }

    // According to stack overflow, begin() const and cbegin() are suppose
    // to behave identically. It seems that ranged-for loops use the former,
    // so define accordingly:
    std::vector<Term>::iterator begin() { return poly.begin(); }
    std::vector<Term>::iterator end()   { return poly.end(); }
    std::vector<Term>::const_iterator begin() const { return poly.cbegin(); }
    std::vector<Term>::const_iterator end()   const { return poly.cend(); }
    std::vector<Term>::const_iterator cbegin() const { return poly.cbegin(); }
    std::vector<Term>::const_iterator cend()   const { return poly.cend(); }

    void RotateCoordsXYZ() {
      // Shifts a->b->c->a for each Term in poly
      for(Term& t : poly) {
        t.RotateCoordsXYZ();
      }
    }

    void RotateCoordsXZY() {
      // Shifts a->c->b->a for each Term in poly
      for(Term& t : poly) {
        t.RotateCoordsXZY();
      }
    }

    TriPoly& InterchangeXY() {
      for(Term& t : poly) t.InterchangeXY();
      return *this;
    }
    TriPoly& InterchangeXZ() {
      for(Term& t : poly) t.InterchangeXZ();
      return *this;
    }

    TriPoly& InterchangeYZ() {
      for(Term& t : poly) t.InterchangeYZ();
      return *this;
    }

    TriPoly SelectDegree(int k) {
      // Returns a TriPoly consisting of all elements of poly having
      // total degree k
      TriPoly result;
      for(const Term& t : poly) {
        if(t.a + t.b + t.c  == k) {
          result.AppendTerm(t);
        }
      }
      assert(result.Size() == 0 || result.degree == k);
      return result;
    }

    TriPoly& ScalePoly(OC_REAL8m sx,OC_REAL8m sy,OC_REAL8m sz) {
      // Rescales the coefficent of each term by this formula
      //  (coef,a,b,c) -> (coef*(sx^a)*(sy^b)*(sz^c)
      // This code is intended for use by polys representing
      // differential operators.
      // NB: Speed could be improved by caching powers of s*
      for(Term& t : poly) {
        t.coef *= pow(sx,t.a)*pow(sy,t.b)*pow(sz,t.c);
      }
      return *this;
    }

    int Size() const { return static_cast<int>(poly.size()); }

    friend std::ostream & operator << (std::ostream &out, const TriPoly &p);
    friend const TriPoly operator+(const TriPoly& p0,const TriPoly& p1);
    friend const TriPoly operator*(const TriPoly& p0,const TriPoly& p1);
    friend const TriPoly operator*(OC_REAL8m scale,const TriPoly& p1);
  private:
    int degree;
    std::vector<Term> poly;
    int Simplify(); // Combines terms of the same order. Return value is
    // number of terms removed.
  };

  inline TriPoly::Term
  operator*(const TriPoly::Term& t0,const TriPoly::Term& t1)
  {
    TriPoly::Term result(t0);
    result *= t1;
    return result;
  }

  TriPoly::Term
  TermDiff(const TriPoly::Term& deriv,const TriPoly::Term& monomial)
  { // Applies derivative deriv to monomial
    TriPoly::Term tmp(monomial);
    tmp.TermDiff(deriv);
    return tmp;
  }

  int TriPoly::Simplify()
  { // Combines terms of the same order. Return value is number of terms
    // removed.
    // Note: No accommodation made for rounding errors!
    if(poly.size()==0) { return 0; }
    int reduce_count = 0;
    for(int i=0;static_cast<size_t>(i)<poly.size()-1;++i) {
      if(poly[i].coef == 0.0) {
        ++reduce_count;
        continue;
      }
      for(int j=i+1;static_cast<size_t>(j)<poly.size();++j) {
        if(poly[i].a == poly[j].a
           && poly[i].b == poly[j].b && poly[i].c == poly[j].c) {
          poly[i].coef += poly[j].coef;
          poly[j].coef = 0.0;
        }
      }
      if(poly[i].coef == 0.0) {
        ++reduce_count; // New zero.
      }
    }
    if(poly[poly.size()-1].coef == 0.0) ++reduce_count;
    if(reduce_count>0) {
      // The contraction could be done in place, but use temp space for
      // simplicity.
      std::vector<Term> newpoly;
      newpoly.reserve(poly.size()-reduce_count);
      int newdegree=0;
      for(const Term& t : poly) {
        if(t.coef != 0.0) {
          newpoly.push_back(t);
          newdegree = std::max(newdegree,t.a+t.b+t.c);
        }
      }
      assert(newpoly.size() == poly.size()-reduce_count);
      poly = newpoly;
      degree = newdegree;
    }
    return reduce_count;
  }

  TriPoly& TriPoly::operator*=(const TriPoly& other)
  {
    // NB: Be sure to handle case where &other == this!
    if(poly.size()==0 || other.poly.size()==0) {
      // Degenerate case
      Clear(); return *this;
    }
    TriPoly tmp;
    tmp.poly.reserve(poly.size()*other.poly.size());
    for(const Term& t0 : poly) {
      for(const Term& t1 : other.poly) {
        tmp.poly.push_back(t0*t1);
      }
    }
    tmp.degree = degree + other.degree;
    tmp.Simplify();
    return (*this = tmp);
  }

  std::ostream& operator << (std::ostream &out, const TriPoly::Term &t)
  {
    out.precision(16);
    out << "(" << std::setw(23) << t.coef << ","
        << t.a << "," << t.b << ","
        << t.c << ")";
    return out;
  }

  std::ostream & operator << (std::ostream &out, const TriPoly &p)
  {
    out << "Poly degree=" << p.degree
        << ", term count=" << p.poly.size()
        << ", Value:";
    for(const TriPoly::Term& t : p.poly) {
      out << " " << t;
    }
    return out;
  }

  inline const TriPoly operator+(const TriPoly& p0,const TriPoly& p1)
  {
    TriPoly newpoly(p0);
    newpoly += p1;
    return newpoly;
  }

  inline const TriPoly operator*(const TriPoly& p0,const TriPoly& p1)
  {
    TriPoly newpoly(p0);
    newpoly *= p1;
    return newpoly;
  }

  inline const TriPoly operator*(OC_REAL8m scale,const TriPoly& p1)
  {
    TriPoly newpoly(p1);
    newpoly *= scale;
    return newpoly;
  }

  TriPoly& TriPoly::Diff(const TriPoly& deriv)
  {
    if(deriv.poly.size() == 0 || poly.size() == 0 || degree<1) {
      Clear();
      return *this;
    }

    TriPoly tmp;
    tmp.poly.reserve(poly.size()*deriv.poly.size());
    int newdeg = 0;
    for(const Term t0 : poly) {
      for(const Term t1 : deriv.poly) {
        Term dummy = TermDiff(t1,t0);
        if(dummy.coef != 0.0) {
          newdeg = std::max(newdeg,dummy.a+dummy.b+dummy.c);
          tmp.poly.push_back(dummy);
        }
      }
    }
    assert(tmp.poly.size() <= poly.size()*deriv.poly.size());
#ifndef NDEBUG
    int mindeg = deriv.degree;
    for(const Term t1 : deriv.poly) {
      mindeg = std::min(mindeg,t1.a + t1.b + t1.c);
    }
    assert(newdeg <= std::max(0,degree - mindeg));
#endif // NDEBUG
    tmp.degree = newdeg;
    tmp.Simplify();
    return (*this = tmp);
  }

  OC_REAL8m TriPoly::Eval(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const
  {
    // One can play with various ways to evaluate the sum
    std::vector<OC_REAL8m> terms(poly.size(),1.0);
    for(int i=0;i<degree;++i) {
      for(int k=0;static_cast<size_t>(k)<poly.size();++k) {
        if(poly[k].a>i) terms[k]*=x;
        if(poly[k].b>i) terms[k]*=y;
        if(poly[k].c>i) terms[k]*=z;
      }
    }
    OC_REAL8m sum=0.0;
    for(int k=0;static_cast<size_t>(k)<poly.size();++k) {
      sum += poly[k].coef*terms[k];
    }
    return sum;
  }


  class Topolino {
    // Algebraic fraction of the form P(x,y,z)/R^k(x,y,z), where P is a
    // polynomial in x,y,z, and R(x,y,z) = (x^2+y^2+z^2)^(1/2). The
    // power k on R should be a odd, positive integer.
  public:
    Topolino() : Rpower(1) {}
    Topolino(const TriPoly& numerator,int k)
      : poly(numerator), Rpower(k) {
      if(k<1 || k%2 != 1) {
        throw("ERROR: Bad power k to Topolino constructor.");
      }
    }
    Topolino(const std::initializer_list<TriPoly::Term>& p_in, int k)
      : poly(p_in), Rpower(k) {
      if(k<1 || k%2 != 1) {
        throw("ERROR: Bad power k to Topolino constructor.");
      }
    }

    bool IsEmpty() const { return poly.IsEmpty(); }

    size_t TermCount() const { return poly.Size(); }

    // The following variable interchanges allow, for example,
    // Nxy to be computed from Nxz.
    Topolino& InterchangeXY() {
      poly.InterchangeXY();
      return *this;
    }
    Topolino& InterchangeXZ() {
      poly.InterchangeXZ();
      return *this;
    }

    Topolino& InterchangeYZ() {
      poly.InterchangeYZ();
      return *this;
    }

    Topolino& RotateCoordsXYZ() {
      poly.RotateCoordsXYZ();
      return *this;
    }

    Topolino& RotateCoordsXZY() {
      poly.RotateCoordsXZY();
      return *this;
    }

    void AppendDiff(const TriPoly& diff,
                    std::vector<Topolino>& result) const;

    OC_REAL8m Eval(OC_REAL8m x,OC_REAL8m z,OC_REAL8m y) const;

    static std::vector<Topolino>
    Collapse(const std::vector<Topolino>& orig);

    friend std::ostream & operator << (std::ostream &out, const Topolino &t);

    friend class Topo;
  private:
    TriPoly poly;
    int Rpower;
    // Single derivatives
    enum class OneDiff { DiffX, DiffY, DiffZ };
    void SingleDiff(OneDiff d,TriPoly& p) const;
  };

  void Topolino::SingleDiff(OneDiff d,TriPoly& p) const
  {
    TriPoly diff(1.0,1,0,0);
    switch(d) {
    case OneDiff::DiffZ: diff.RotateCoordsXYZ(); // Becomes (1.0,0,0,1)
      // fall through
    case OneDiff::DiffY: diff.RotateCoordsXYZ(); // Becomes (1.0,0,1,0)
      // fall through
    case OneDiff::DiffX: break;                  // Stays   (1.0,1,0,0)
    }
    p.Diff(diff);
  }

  void Topolino::AppendDiff(const TriPoly& diff,
                            std::vector<Topolino>& result) const
  {
    if(diff.Size() == 0) { result.push_back(*this); return; }
    TriPoly Rsq;
    Rsq.AppendTerm(1.0,2,0,0);  // x^2
    Rsq.AppendTerm(1.0,0,2,0);  // y^2
    Rsq.AppendTerm(1.0,0,0,2);  // z^2
    for(int i=0;i<diff.Size();++i) {
      // Note: We can't make this a for-range because Topolino does not
      // have direct access to diff.poly.
      const TriPoly::Term& term = diff[i];
      TriPoly workpoly(poly);
      int workRpower = Rpower;
      TriPoly::Term workscale(1.0,1,0,0); // Scale factor for -kxP term
      for(int j=0;j<term.a;++j) {
        TriPoly dpoly = workpoly;
        SingleDiff(OneDiff::DiffX,dpoly);
        dpoly *= Rsq;
        workscale.coef = -1.0*workRpower;
        workpoly *= workscale;
        workpoly += dpoly;
        workRpower += 2;
      }
      workscale = TriPoly::Term(1.0,0,1,0); // Scale factor for -kyP term
      for(int j=0;j<term.b;++j) {
        TriPoly dpoly = workpoly;
        SingleDiff(OneDiff::DiffY,dpoly);
        dpoly *= Rsq;
        workscale.coef = -1.0*workRpower;
        workpoly *= workscale;
        workpoly += dpoly;
        workRpower += 2;
      }
      workscale = TriPoly::Term(1.0,0,0,1); // Scale factor for -kzP term
      for(int j=0;j<term.c;++j) {
        TriPoly dpoly = workpoly;
        SingleDiff(OneDiff::DiffZ,dpoly);
        dpoly *= Rsq;
        workscale.coef = -1.0*workRpower;
        workpoly *= workscale;
        workpoly += dpoly;
        workRpower += 2;
      }
      workpoly *= term.coef;
      result.push_back(Topolino(workpoly,workRpower));
    }
  }

  OC_REAL8m Topolino::Eval(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const
  {
    // Compute R^Rpower by repeated squaring
    OC_REAL8m Rtmp = x*x+y*y+z*z;
    assert(Rtmp > 0.0); // Asymptotics not valid at R=0!
    unsigned int bits = static_cast<unsigned int>(Rpower);
    OC_REAL8m denom = 1;
    if(bits % 2) denom = sqrt(Rtmp);
    if((bits >>= 1) % 2) denom *= Rtmp;
    while( (bits >>= 1) > 0) {
      Rtmp *= Rtmp;
      if(bits%2) denom *= Rtmp;
    }
    return (poly.Eval(x,y,z)/denom);
  }

  std::ostream & operator << (std::ostream &out, const Topolino &t)
  {
    out << t.poly << ", R power=" << t.Rpower;
    return out;
  }


  std::vector<Topolino>
  Topolino::Collapse(const std::vector<Topolino>& orig)
  {
    std::map<int, TriPoly> work;
    for(auto t : orig) {
      if(work.count(t.Rpower)==0) {
        work.insert(std::pair<int,TriPoly>{t.Rpower, t.poly});
      } else {
        work[t.Rpower] += t.poly;
      }
    }
    std::vector<Topolino> result;
    for(auto r : work) {
      result.push_back(Topolino(r.second,r.first));
    }
    return result;
  }

  //////////////////////////////////////////////////////////////////////
  //////////////////////////////// TOPO ////////////////////////////////

  class Topo {
    // Algebraic fraction of the form
    //
    //    P(x,y,z)/[(x+s_x.R)^i (y+s_y.R)^j (z+s_z.R)^k R^m(x,y,z)]
    //
    // where P is a polynomial in (x,y,z), i, j, and k are each
    // non-negative integers, s_u = sign(u), and m is an odd positive
    // integer. In practice at most one of i, j, or k is non-zero.
    // This class is a generalization of the Topolino class.
  public:
    Topo() : ix(0), iy(0), iz(0), Rpower(1) {}
    Topo(const Topolino& tiny)
      :  poly(tiny.poly), ix(0), iy(0), iz(0), Rpower(tiny.Rpower) {}
    Topo(const TriPoly& numerator,int i, int j, int k, int m)
      : poly(numerator), ix(i), iy(j), iz(k), Rpower(m) {
      if(i<0 || j<0 || k<0) {
        throw("ERROR: Bad i, j, or k power to Topo constructor.");
      }
      if(m<1 || m%2 != 1) {
        throw("ERROR: Bad power m to Topo constructor.");
      }
    }
    Topo(const std::initializer_list<TriPoly::Term>& p_in,
         int i, int j, int k, int m)
      : poly(p_in), ix(i), iy(j), iz(k), Rpower(m) {
      if(i<0 || j<0 || k<0) {
        throw("ERROR: Bad i, j, or k power to Topo constructor.");
      }
      if(m<1 || m%2 != 1) {
        throw("ERROR: Bad power m to Topo constructor.");
      }
      // Standard default constructor
    }

    bool IsEmpty() const { return poly.IsEmpty(); }

    size_t TermCount() const { return poly.Size(); }

    // The following variable interchanges allow, for example,
    // Nxy to be computed from Nxz.
    Topo& InterchangeXY() {
      poly.InterchangeXY();
      std::swap(ix,iy);
      return *this;
    }
    Topo& InterchangeXZ() {
      poly.InterchangeXZ();
      std::swap(ix,iz);
      return *this;
    }

    Topo& InterchangeYZ() {
      poly.InterchangeYZ();
      std::swap(iy,iz);
      return *this;
    }

    Topo& RotateCoordsXYZ() {  // XYZ Cycle notation: X->Y->Z->X
      poly.RotateCoordsXYZ();
      int t=iz; iz=iy; iy=ix; ix=t;
      return *this;
    }

    Topo& RotateCoordsXZY() {  // XZY Cycle notation: X->Z->Y->X
      poly.RotateCoordsXZY();
      int t=iz; iz=ix; ix=iy; iy=t;
      return *this;
    }

    void AppendDiff(const TriPoly& diff,
                    std::vector<Topo>& result) const;

    static std::vector<Topo>
    Collapse(const std::vector<Topo>& orig);

    OC_REAL8m Eval(OC_REAL8m x,OC_REAL8m z,OC_REAL8m y) const;

    static void Test();

  private:
    TriPoly poly;
    int ix,iy,iz,Rpower;

    struct key {
      int ix;
      int iy;
      int iz;
      int Rpower;
      key(const Topo& topo)
        : ix(topo.ix), iy(topo.iy), iz(topo.iz), Rpower(topo.Rpower) {}
    };

    // Single derivatives
    static void DiffX(std::vector<Topo>& topos);
    static void DiffY(std::vector<Topo>& topos);
    static void DiffZ(std::vector<Topo>& topos);

    friend std::ostream & operator << (std::ostream &out, const Topo &t);
    friend bool operator<(const Topo::key&, const Topo::key&);
  };

  bool operator<(const Topo::key& left, const Topo::key& right)
  { // Needed so Topo::key can be used in std::map in Collapse()
    // member.
    if ( left.Rpower < right.Rpower )  return true;
    if ( left.Rpower > right.Rpower )  return false;
    if ( left.ix < right.ix )  return true;
    if ( left.ix > right.ix )  return false;
    if ( left.iy < right.iy )  return true;
    if ( left.iy > right.iy )  return false;
    return (left.iz < right.iz);
  }

  // Interchange and rotate vectors of Topolino's and Topo
  template <class AF>
  std::vector<AF> InterchangeXY(const std::vector<AF>& topo) {
    std::vector<AF> result;
    for(auto t : topo) {
      result.push_back(AF(t).InterchangeXY()); // Copy!
    }
    return result;
  }
  template <class AF>
  std::vector<AF> InterchangeXZ(const std::vector<AF>& topo) {
    std::vector<AF> result;
    for(auto t : topo) {
      result.push_back(AF(t).InterchangeXZ()); // Copy!
    }
    return result;
  }
  template <class AF>
  std::vector<AF> InterchangeYZ(const std::vector<AF>& topo) {
    std::vector<AF> result;
    for(auto t : topo) {
      result.push_back(AF(t).InterchangeYZ()); // Copy!
    }
    return result;
  }
  template <class AF>
  std::vector<AF> RotateCoordsXYZ(const std::vector<AF>& topo) {
    std::vector<AF> result;
    for(auto t : topo) {
      result.push_back(AF(t).RotateCoordsXYZ()); // Copy!
    }
    return result;
  }
  template <class AF>
  std::vector<AF> RotateCoordsXZY(const std::vector<AF>& topo) {
    std::vector<AF> result;
    for(auto t : topo) {
      result.push_back(AF(t).RotateCoordsXZY()); // Copy!
    }
    return result;
  }

  // Single derivatives. See NOTES VIII, 2-Nov-2020, p156.
  void Topo::DiffX(std::vector<Topo>& topos) {
    std::vector<Topo> result;
    for(const Topo& onetopo : topos) {
      const TriPoly poly = onetopo.poly;
      const int ix = onetopo.ix;
      const int iy = onetopo.iy;
      const int iz = onetopo.iz;
      const int Rpower = onetopo.Rpower;

      // Product rule: polynomial numerator
      TriPoly workpoly = poly;
      workpoly.Diff(TriPoly(1.0,1,0,0));
      if(workpoly.Size()>0) {
        result.push_back(Topo(workpoly,ix,iy,iz,Rpower));
      }
      if(ix>0) { // Product rule: 1/(x+s_x.R)^ix term
        workpoly = poly;
        workpoly *= TriPoly::Term(-ix,1,0,0);
        result.push_back(Topo(workpoly,ix,iy,iz,Rpower+2));
        workpoly = poly;
        workpoly *= TriPoly::Term(-ix,0,0,0);
        result.push_back(Topo(workpoly,ix+1,iy,iz,Rpower));
        workpoly = poly;
        workpoly *= TriPoly::Term(ix,2,0,0);
        result.push_back(Topo(workpoly,ix+1,iy,iz,Rpower+2));
      }
      if(iy>0) { // Product rule: 1/(y+s_y.R)^iy term
        workpoly = poly;
        workpoly *= TriPoly::Term(-iy,1,0,0);
        result.push_back(Topo(workpoly,ix,iy,iz,Rpower+2));
        workpoly = poly;
        workpoly *= TriPoly::Term(iy,1,1,0);
        result.push_back(Topo(workpoly,ix,iy+1,iz,Rpower+2));
      }
      if(iz>0) { // Product rule: 1/(z+s_z.R)^iz term
        workpoly = poly;
        workpoly *= TriPoly::Term(-iz,1,0,0);
        result.push_back(Topo(workpoly,ix,iy,iz,Rpower+2));
        workpoly = poly;
        workpoly *= TriPoly::Term(iz,1,0,1);
        result.push_back(Topo(workpoly,ix,iy,iz+1,Rpower+2));
      }
      // Product rule: R^Rpower term
      workpoly = poly;
      workpoly *= TriPoly::Term(-Rpower,1,0,0);
      result.push_back(Topo(workpoly,ix,iy,iz,Rpower+2));
    }
    topos.swap(result);
  }

  void Topo::DiffY(std::vector<Topo>& topos) {
    std::vector<Topo> result;
    for(const Topo& onetopo : topos) {
      const TriPoly poly = onetopo.poly;
      const int ix = onetopo.ix;
      const int iy = onetopo.iy;
      const int iz = onetopo.iz;
      const int Rpower = onetopo.Rpower;

      // Product rule: polynomial numerator
      TriPoly workpoly = poly;
      workpoly.Diff(TriPoly(1.0,0,1,0));
      if(workpoly.Size()>0) {
        result.push_back(Topo(workpoly,ix,iy,iz,Rpower));
      }
      if(ix>0) { // Product rule: (x+s_x.R)^ix term
        workpoly = poly;
        workpoly *= TriPoly::Term(-ix,0,1,0);
        result.push_back(Topo(workpoly,ix,iy,iz,Rpower+2));
        workpoly = poly;
        workpoly *= TriPoly::Term(ix,1,1,0);
        result.push_back(Topo(workpoly,ix+1,iy,iz,Rpower+2));
      }
      if(iy>0) { // Product rule: (y+s_y.R)^iy term
        workpoly = poly;
        workpoly *= TriPoly::Term(-iy,0,1,0);
        result.push_back(Topo(workpoly,ix,iy,iz,Rpower+2));
        workpoly = poly;
        workpoly *= TriPoly::Term(-iy,0,0,0);
        result.push_back(Topo(workpoly,ix,iy+1,iz,Rpower));
        workpoly = poly;
        workpoly *= TriPoly::Term(iy,0,2,0);
        result.push_back(Topo(workpoly,ix,iy+1,iz,Rpower+2));
      }
      if(iz>0) { // Product rule: (z+s_z.R)^iz term
        workpoly = poly;
        workpoly *= TriPoly::Term(-iz,0,1,0);
        result.push_back(Topo(workpoly,ix,iy,iz,Rpower+2));
        workpoly = poly;
        workpoly *= TriPoly::Term(iz,0,1,1);
        result.push_back(Topo(workpoly,ix,iy,iz+1,Rpower+2));
      }
      // Product rule: R^Rpower term
      workpoly = poly;
      workpoly *= TriPoly::Term(-Rpower,0,1,0);
      result.push_back(Topo(workpoly,ix,iy,iz,Rpower+2));
    }
    topos.swap(result);
  }

  void Topo::DiffZ(std::vector<Topo>& topos) {
    std::vector<Topo> result;
    for(const Topo& onetopo : topos) {
      const TriPoly poly = onetopo.poly;
      const int ix = onetopo.ix;
      const int iy = onetopo.iy;
      const int iz = onetopo.iz;
      const int Rpower = onetopo.Rpower;

      // Product rule: polynomial numerator
      TriPoly workpoly = poly;
      workpoly.Diff(TriPoly(1.0,0,0,1));
      if(workpoly.Size()>0) {
        result.push_back(Topo(workpoly,ix,iy,iz,Rpower));
      }
      if(ix>0) { // Product rule: (x+s_x.R)^ix term
        workpoly = poly;
        workpoly *= TriPoly::Term(-ix,0,0,1);
        result.push_back(Topo(workpoly,ix,iy,iz,Rpower+2));
        workpoly = poly;
        workpoly *= TriPoly::Term(ix,1,0,1);
        result.push_back(Topo(workpoly,ix+1,iy,iz,Rpower+2));
      }
      if(iy>0) { // Product rule: (y+s_y.R)^iy term
        workpoly = poly;
        workpoly *= TriPoly::Term(-iy,0,0,1);
        result.push_back(Topo(workpoly,ix,iy,iz,Rpower+2));
        workpoly = poly;
        workpoly *= TriPoly::Term(iy,0,1,1);
        result.push_back(Topo(workpoly,ix,iy+1,iz,Rpower+2));
      }
      if(iz>0) { // Product rule: (z+s_z.R)^iz term
        workpoly = poly;
        workpoly *= TriPoly::Term(-iz,0,0,1);
        result.push_back(Topo(workpoly,ix,iy,iz,Rpower+2));
        workpoly = poly;
        workpoly *= TriPoly::Term(-iz,0,0,0);
        result.push_back(Topo(workpoly,ix,iy,iz+1,Rpower));
        workpoly = poly;
        workpoly *= TriPoly::Term(iz,0,0,2);
        result.push_back(Topo(workpoly,ix,iy,iz+1,Rpower+2));
      }
      // Product rule: R^Rpower term
      workpoly = poly;
      workpoly *= TriPoly::Term(-Rpower,0,0,1);
      result.push_back(Topo(workpoly,ix,iy,iz,Rpower+2));
    }
    topos.swap(result);
  }


  void Topo::AppendDiff(const TriPoly& diff,
                         std::vector<Topo>& result) const
  { // Computes diff of *this and appends into result
    for(const TriPoly::Term& term : diff) {
      Topo tmp(*this);
      tmp.poly *= term.coef;
      std::vector<Topo> work;
      work.push_back(tmp);
      for(int i=0;i<term.a;++i) DiffX(work);
      for(int i=0;i<term.b;++i) DiffY(work);
      for(int i=0;i<term.c;++i) DiffZ(work);
      result.insert(result.end(),work.begin(),work.end());
    }
  }

  std::vector<Topo>
  Topo::Collapse(const std::vector<Topo>& orig)
  {
    std::map<Topo::key, TriPoly> work;
    for(auto t : orig) {
      Topo::key k(t);
      if(work.count(k)==0) {
        work.insert(std::pair<Topo::key,TriPoly>{k, t.poly});
      } else {
        work[k] += t.poly;
      }
    }
    std::vector<Topo> result;
    for(auto r : work) {
      Topo::key k(r.first);
      result.push_back(Topo(r.second,k.ix,k.iy,k.iz,k.Rpower));
    }
    return result;
  }

  OC_REAL8m Topo::Eval(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const
  {
    // Compute R^Rpower by repeated squaring
    OC_REAL8m R1 = 1.0;
    OC_REAL8m Rm = 1.0;
    { // Rpower is suppose to be a positive odd integer
      OC_REAL8m Rtmp = x*x+y*y+z*z;
      assert(Rtmp > 0.0); // Asymptotics not valid at R=0!
      R1 = sqrt(Rtmp);
      unsigned int bits = static_cast<unsigned int>(Rpower);
      if(bits % 2) Rm = R1;
      if((bits >>= 1) % 2) Rm *= Rtmp;
      while( (bits >>= 1) > 0) {
        Rtmp *= Rtmp;
        if(bits%2) Rm *= Rtmp;
      }
    }
    // Compute (x + s_x.R)^ix, etc., by same squaring method.  Note that
    // these blocks differ from the one for R because ix etc. are powers
    // of the base term, not the square.
    OC_REAL8m xR_i = 1.0;
    if(ix>0) {
      OC_REAL8m ptmp = x + std::copysign(R1,x);
      unsigned int bits = static_cast<unsigned int>(ix);
      while(1) {
        if(bits%2) xR_i *= ptmp;
        if( (bits >>= 1) == 0 ) break;
        ptmp *= ptmp;
      }
    }
    OC_REAL8m yR_i = 1.0;
    if(iy>0) {
      OC_REAL8m ptmp = y + std::copysign(R1,y);
      unsigned int bits = static_cast<unsigned int>(iy);
      while(1) {
        if(bits%2) yR_i *= ptmp;
        if( (bits >>= 1) == 0 ) break;
        ptmp *= ptmp;
      }
    }
    OC_REAL8m zR_i = 1.0;
    if(iz>0) {
      OC_REAL8m ptmp = z + std::copysign(R1,z);
      unsigned int bits = static_cast<unsigned int>(iz);
      while(1) {
        if(bits%2) zR_i *= ptmp;
        if( (bits >>= 1) == 0 ) break;
        ptmp *= ptmp;
      }
    }
    // Might want to add overflow check!
    return poly.Eval(x,y,z)/(xR_i * yR_i * zR_i * Rm);
  }

  std::ostream & operator << (std::ostream &out, const Topo &t)
  {
    out << t.poly
        << ", ix=" << t.ix
        << ", iy=" << t.iy
        << ", iz=" << t.iz
        << ", R power=" << t.Rpower;
    return out;
  }

  template<typename T>
  std::ostream & operator << (std::ostream &out, const std::vector<T> &t)
  {
    for(const T& taf : t) out << "\n " << taf;
    return out;
  }

  //////////////////////////////// TOPO ////////////////////////////////
  //////////////////////////////////////////////////////////////////////

  // Standard dipoles (unscaled by cell dimension). The other terms
  // can be obtained by interchanging variables.
  const std::vector<Topolino> DipoleNxx {
    {{{2.0,2,0,0},{-1.0,0,2,0},{-1.0,0,0,2}},5}
  };
  const std::vector<Topolino> DipoleNxy {
    {{{3.0,1,1,0}},5}
  };

  // Integrals of dipoles. (See NOTES VIII, 24-Feb-2020, p127 and
  // 16-Oct-2020 p 151.) The other terms can be obtained by CAREFUL
  // interchange of variables. See NOTES IX, 28-Aug-2025, p122, and
  // "class DemagAsymptoticI*" below.
  const std::vector<Topo> IxDipoleNxx {
    {{{-1.,1,0,0}},0,0,0,3}
  };
  const std::vector<Topo> IzDipoleNxx {
    {{{-1,2,0,0},{1,0,2,0},{1,0,0,2}},0,0,1,3},
    {{{1,2,0,1}},0,0,2,3}
  };
  const std::vector<Topo> IxyDipoleNxx {
    {{{1,1,0,0}},0,1,0,1}
  };
  const std::vector<Topo> IyzDipoleNxx {
    {{{-1,0,0,1}},0,1,0,1},
    {{{-1,0,1,0}},0,0,1,1}
  };

  const std::vector<Topo> IxDipoleNxy {
    {{{-1.,0,1,0}},0,0,0,3}
  };
  const std::vector<Topo> IzDipoleNxy {
    {{{-2,1,1,0}},0,0,1,3},
    {{{1,1,1,1}},0,0,2,3}
  };
  const std::vector<Topo> IxyDipoleNxy {
    {{{1,0,0,0}},0,0,0,1}
  };
  const std::vector<Topo> IyzDipoleNxy {
    {{{1,1,0,0}},0,0,1,1}
  };



  // Note: We might want to provide a non-templated interface class to
  // DemagAsymptoticBase which implements Nxx/Nxy/... as virtual
  // functions. Then clients can pass a member function pointer to the
  // interface class that can be used with both
  // DemagAsymptoticBase<Topo> and DemagAsymptoticBase<Topolino>, rather
  // than requiring a separate function pointer for each.

  template<class AF>
  class DemagAsymptoticBase {
  public:
    DemagAsymptoticBase() = delete;

    // Builds a general asymptotic from derivatives of 6 dipole-like forms.
    DemagAsymptoticBase(OC_REAL8m hx,OC_REAL8m hy,OC_REAL8m hz,int degree,
                        const std::vector<AF>& Dxx, const std::vector<AF>& Dxy,
                        const std::vector<AF>& Dxz, const std::vector<AF>& Dyy,
                        const std::vector<AF>& Dyz, const std::vector<AF>& Dzz);

    // Builds demag asymptotic starting with standard dipole
    DemagAsymptoticBase(OC_REAL8m hx,OC_REAL8m hy,OC_REAL8m hz,int degree)
      : DemagAsymptoticBase(hx,hy,hz,degree,
                            DipoleNxx,DipoleNxy,
                            InterchangeYZ(DipoleNxy),
                            InterchangeXY(DipoleNxx),
                            InterchangeXZ(DipoleNxy),
                            InterchangeXZ(DipoleNxx)) {}

    OC_REAL8m Nxx(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const {
      int i = static_cast<int>(NxxSeries.size());
      OC_REAL8m sum=0.0;
      while(i>0) sum+=NxxSeries[--i].Eval(x,y,z); // Sum from bottom up
      if(i>0) {
        std::cout << "Nxx[0]: " << NxxSeries[0] << std::endl; /**/ // asdf
        std::cout << "Nxx SUM (" << x << "," << y << "," << z << "): " << sum << std::endl; /**/ // asdf
      }
      return sum*size_scale;
    }
    OC_REAL8m Nxx(ThreeVec v) const { return Nxx(v.x,v.y,v.z); }

    OC_REAL8m Nxy(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const {
      int i = static_cast<int>(NxySeries.size());
      OC_REAL8m sum=0.0;
      while(i>0) sum+=NxySeries[--i].Eval(x,y,z); // Sum from bottom up
      return sum*size_scale;
    }
    OC_REAL8m Nxy(ThreeVec v) const { return Nxy(v.x,v.y,v.z); }

    OC_REAL8m Nxz(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const {
      int i = static_cast<int>(NxzSeries.size());
      OC_REAL8m sum=0.0;
      while(i>0) sum+=NxzSeries[--i].Eval(x,y,z); // Sum from bottom up
      return sum*size_scale;
    }
    OC_REAL8m Nxz(ThreeVec v) const { return Nxz(v.x,v.y,v.z); }

    OC_REAL8m Nyy(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const {
      int i = static_cast<int>(NyySeries.size());
      OC_REAL8m sum=0.0;
      while(i>0) sum+=NyySeries[--i].Eval(x,y,z); // Sum from bottom up
      if(i>0) {
        std::cout << "Nyy[0]: " << NyySeries[0] << std::endl; /**/ // asdf
        std::cout << "Nyy SUM (" << x << "," << y << "," << z << "): " << sum << std::endl; /**/ // asdf
      }
      return sum*size_scale;
    }
    OC_REAL8m Nyy(ThreeVec v) const { return Nyy(v.x,v.y,v.z); }

    OC_REAL8m Nyz(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const {
      int i = static_cast<int>(NyzSeries.size());
      OC_REAL8m sum=0.0;
      while(i>0) sum+=NyzSeries[--i].Eval(x,y,z); // Sum from bottom up
      return sum*size_scale;
    }
    OC_REAL8m Nyz(ThreeVec v) const { return Nyz(v.x,v.y,v.z); }

    OC_REAL8m Nzz(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const {
      int i = static_cast<int>(NzzSeries.size());
      OC_REAL8m sum=0.0;
      while(i>0) {
        sum+=NzzSeries[--i].Eval(x,y,z); // Sum from bottom up
        assert(std::isfinite(sum));
      }
      return sum*size_scale;
    }
    OC_REAL8m Nzz(ThreeVec v) const { return Nzz(v.x,v.y,v.z); }

    void Diff(const TriPoly& diff) {
      // Applies derivatives specified by diff to *this
#if OOMMF_THREADS // Parallel computation
      auto asyncNxx = std::async(std::launch::async,
         [this,&diff]() {
           std::vector<AF> NuvWork;
           for(AF& af : this->NxxSeries) {
             af.AppendDiff(diff,NuvWork);
           }
           NxxSeries.swap(NuvWork);
         });
      auto asyncNxy = std::async(std::launch::async,
         [this,&diff]() {
           std::vector<AF> NuvWork;
           for(AF& af : this->NxySeries) {
             af.AppendDiff(diff,NuvWork);
           }
           NxySeries.swap(NuvWork);
         });
      auto asyncNxz = std::async(std::launch::async,
         [this,&diff]() {
           std::vector<AF> NuvWork;
           for(AF& af : this->NxzSeries) {
             af.AppendDiff(diff,NuvWork);
           }
           NxzSeries.swap(NuvWork);
         });
      auto asyncNyy = std::async(std::launch::async,
         [this,&diff]() {
           std::vector<AF> NuvWork;
           for(AF& af : this->NyySeries) {
             af.AppendDiff(diff,NuvWork);
           }
           NyySeries.swap(NuvWork);
         });
      auto asyncNyz = std::async(std::launch::async,
         [this,&diff]() {
           std::vector<AF> NuvWork;
           for(AF& af : this->NyzSeries) {
             af.AppendDiff(diff,NuvWork);
           }
           NyzSeries.swap(NuvWork);
         });
      auto asyncNzz = std::async(std::launch::async,
         [this,&diff]() {
           std::vector<AF> NuvWork;
           for(AF& af : this->NzzSeries) {
             af.AppendDiff(diff,NuvWork);
           }
           NzzSeries.swap(NuvWork);
         });
      asyncNxx.get();
      asyncNxy.get();
      asyncNxz.get();
      asyncNyy.get();
      asyncNyz.get();
      asyncNzz.get();
#else // !OOMMF_THREADS (serial computation)
      std::vector<AF> NuvWork;
      for(AF& af : NxxSeries) {
        af.AppendDiff(diff,NuvWork);
      }
      NxxSeries.swap(NuvWork);

      NuvWork.clear();
      for(AF& af : NxySeries) {
        af.AppendDiff(diff,NuvWork);
      }
      NxySeries.swap(NuvWork);

      NuvWork.clear();
      std::vector<AF> NxzWork;
      for(AF& af : NxzSeries) {
        af.AppendDiff(diff,NuvWork);
      }
      NxzSeries.swap(NuvWork);

      NuvWork.clear();
      for(AF& af : NyySeries) {
        af.AppendDiff(diff,NuvWork);
      }
      NyySeries.swap(NuvWork);

      NuvWork.clear();
      for(AF& af : NyzSeries) {
        af.AppendDiff(diff,NuvWork);
      }
      NyzSeries.swap(NuvWork);

      NuvWork.clear();
      std::vector<AF> NzzWork;
      for(AF& af : NzzSeries) {
        af.AppendDiff(diff,NuvWork);
      }
      NzzSeries.swap(NuvWork);
#endif // OOMMF_THREADS
    }

    size_t TermCount() const {
      size_t count = 0;
      for(const AF& taf : NxxSeries) count += taf.TermCount();
      for(const AF& taf : NxySeries) count += taf.TermCount();
      for(const AF& taf : NxzSeries) count += taf.TermCount();
      for(const AF& taf : NyySeries) count += taf.TermCount();
      for(const AF& taf : NyzSeries) count += taf.TermCount();
      for(const AF& taf : NzzSeries) count += taf.TermCount();
      return count;
    }

    std::string DumpTerms() const {
      std::stringstream ss;
      ss << "--- Nxx:" << NxxSeries
         << "\n--- Nxy:" << NxySeries
         << "\n--- Nxz:" << NxzSeries
         << "\n--- Nyy:" << NyySeries
         << "\n--- Nyz:" << NyzSeries
         << "\n--- Nzz:" << NzzSeries
         << "\n---";
      return ss.str();
    }

    OC_REAL8m SizeScale() const { return size_scale; }
    OC_REAL8m Rescale(OC_REAL8m factor) { return size_scale *= factor; }

    void Simplify() { // Collapse series
      NxxSeries = AF::Collapse(NxxSeries);
      NxySeries = AF::Collapse(NxySeries);
      NxzSeries = AF::Collapse(NxzSeries);
      NyySeries = AF::Collapse(NyySeries);
      NyzSeries = AF::Collapse(NyzSeries);
      NzzSeries = AF::Collapse(NzzSeries);
    }

  private:
    // Finite asymptotic series
    std::vector<AF> NxxSeries;
    std::vector<AF> NxySeries;
    std::vector<AF> NxzSeries;
    std::vector<AF> NyySeries;
    std::vector<AF> NyzSeries;
    std::vector<AF> NzzSeries;
    // General scale factor
    OC_REAL8m size_scale;
  };

  // Builds a general asymptotic from derivatives of 6 dipole-like forms.
  template<class AF> DemagAsymptoticBase<AF>::DemagAsymptoticBase
  (OC_REAL8m hx,OC_REAL8m hy,OC_REAL8m hz, // Cell dimensions
   int degree,                             // Approximation order
   const std::vector<AF>& Dxx, const std::vector<AF>& Dxy,
   const std::vector<AF>& Dxz, const std::vector<AF>& Dyy,
   const std::vector<AF>& Dyz, const std::vector<AF>& Dzz)
    : NxxSeries{Dxx}, NxySeries{Dxy}, NxzSeries{Dxz},
      NyySeries{Dyy}, NyzSeries{Dyz}, NzzSeries{Dzz},
      size_scale(hx*hy*hz/(-4*PI))
  {
    // Note: The NuvSeries members are initialized to length determined
    //       by the degree request, with each set to the corresponding
    //       Nuv dipole term. The code below then applies the appropriate
    //       differential series to each element to convert the dipole
    //       to the proper O(1/R^n) term.


    // Use degree=3 for dipole, =5 for dipole + O(1/R^5) term, ...
    if(degree<3 || degree%2 != 1) {
        throw("Bad degree request to DemagAsymptoticBase constructor.");
    }

    // Build derivative series to compute higher order asymptotic terms.
    // This is done here by constructing the three cosh(d/du)-1
    // polynomials, multiplying them together, and then collecting by
    // degree. Note that in the product many terms will be of higher
    // degree than requested, and so just get tossed. If preferred, it
    // is also not too difficult to write out the explicit
    // degree-by-degree differential forms directly.
    TriPoly Dx(1.,0,0,0);
    TriPoly Dy(1.,0,0,0);
    TriPoly Dz(1.,0,0,0);
    OC_REAL8m fact = 2.0;
    for(int i=2;i<=degree-3;i+=2) {
      fact *= OC_REAL8m(i+1)*OC_REAL8m(i+2);
      Dx.AppendTerm(2.0/fact,i,0,0);
      Dy.AppendTerm(2.0/fact,0,i,0);
      Dz.AppendTerm(2.0/fact,0,0,i);
    }
    TriPoly AsymDeriv = Dx;
    AsymDeriv *= Dy;
    AsymDeriv *= Dz;
    AsymDeriv.ScalePoly(hx,hy,hz);
    // Does not include leading factor of -1/(4.pi.hx.hy.hz)

    // The following computes term-by-term from scratch. If this is too
    // slow one can cache results for reuse between differential degrees
    // (e.g., if Dx^2.Dz^2 is cached on one pass, then Dx^2.Dz^4 can be
    // computed as Dz^2.(Dx^2.Dz^2), and/or between terms across each
    // degree.  In the latter case, e.g., Nyy terms can be generated
    // from Nxx terms by interchanging x and y. Note, though, the
    // swapping has to be done before the hx|hy|hz weights are applied,
    // and the weights have to be applied term by term.
#if !OOMMF_THREADS
    std::vector<AF> workNxx; std::vector<AF> workNxy;
    std::vector<AF> workNxz; std::vector<AF> workNyy;
    std::vector<AF> workNyz; std::vector<AF> workNzz;
    for(int i=0;i<(degree-1)/2;++i) {
      TriPoly diff = AsymDeriv.SelectDegree(2*i);
      for(const AF& tmpxx : NxxSeries) tmpxx.AppendDiff(diff,workNxx);
      for(const AF& tmpxy : NxySeries) tmpxy.AppendDiff(diff,workNxy);
      for(const AF& tmpxz : NxzSeries) tmpxz.AppendDiff(diff,workNxz);
      for(const AF& tmpyy : NyySeries) tmpyy.AppendDiff(diff,workNyy);
      for(const AF& tmpyz : NyzSeries) tmpyz.AppendDiff(diff,workNyz);
      for(const AF& tmpzz : NzzSeries) tmpzz.AppendDiff(diff,workNzz);
    }
    NxxSeries = AF::Collapse(workNxx);
    NxySeries = AF::Collapse(workNxy);
    NxzSeries = AF::Collapse(workNxz);
    NyySeries = AF::Collapse(workNyy);
    NyzSeries = AF::Collapse(workNyz);
    NzzSeries = AF::Collapse(workNzz);

#else // OOMMF_THREADS

    auto asyncNxx = std::async(std::launch::async,
       [this,degree,&AsymDeriv]() -> std::chrono::milliseconds {
         auto timestart = std::chrono::high_resolution_clock::now();
         std::vector<AF> workNxx;
         for(int i=0;i<(degree-1)/2;++i) {
           TriPoly diff = AsymDeriv.SelectDegree(2*i);
           for(const AF& tmpxx : this->NxxSeries) {
             tmpxx.AppendDiff(diff,workNxx);
           }
         }
         this->NxxSeries = AF::Collapse(workNxx);
         auto timestop = std::chrono::high_resolution_clock::now();
         auto runtime = std::chrono::duration_cast
           <std::chrono::milliseconds>(timestop-timestart);
         return runtime;
       });

    auto asyncNxy = std::async(std::launch::async,
       [this,degree,&AsymDeriv]() {
         auto timestart = std::chrono::high_resolution_clock::now();
         std::vector<AF> workNxy;
         for(int i=0;i<(degree-1)/2;++i) {
           TriPoly diff = AsymDeriv.SelectDegree(2*i);
           for(const AF& tmpxy : this->NxySeries) {
             tmpxy.AppendDiff(diff,workNxy);
           }
         }
         this->NxySeries = AF::Collapse(workNxy);
         auto timestop = std::chrono::high_resolution_clock::now();
         auto runtime = std::chrono::duration_cast
           <std::chrono::milliseconds>(timestop-timestart);
         return runtime;
       });

    auto asyncNxz = std::async(std::launch::async,
       [this,degree,&AsymDeriv]() {
         auto timestart = std::chrono::high_resolution_clock::now();
         std::vector<AF> workNxz;
         for(int i=0;i<(degree-1)/2;++i) {
           TriPoly diff = AsymDeriv.SelectDegree(2*i);
           for(const AF& tmpxz : this->NxzSeries) {
             tmpxz.AppendDiff(diff,workNxz);
           }
         }
         this->NxzSeries = AF::Collapse(workNxz);
         auto timestop = std::chrono::high_resolution_clock::now();
         auto runtime = std::chrono::duration_cast
           <std::chrono::milliseconds>(timestop-timestart);
         return runtime;
       });

    auto asyncNyy = std::async(std::launch::async,
       [this,degree,&AsymDeriv]() {
         auto timestart = std::chrono::high_resolution_clock::now();
         std::vector<AF> workNyy;
         for(int i=0;i<(degree-1)/2;++i) {
           TriPoly diff = AsymDeriv.SelectDegree(2*i);
           for(const AF& tmpyy : this->NyySeries) {
             tmpyy.AppendDiff(diff,workNyy);
           }
         }
         this->NyySeries = AF::Collapse(workNyy);
         auto timestop = std::chrono::high_resolution_clock::now();
         auto runtime = std::chrono::duration_cast
           <std::chrono::milliseconds>(timestop-timestart);
         return runtime;
       });

    auto asyncNyz = std::async(std::launch::async,
       [this,degree,&AsymDeriv]() {
         auto timestart = std::chrono::high_resolution_clock::now();
         std::vector<AF> workNyz;
         for(int i=0;i<(degree-1)/2;++i) {
           TriPoly diff = AsymDeriv.SelectDegree(2*i);
           for(const AF& tmpyz : this->NyzSeries) {
             tmpyz.AppendDiff(diff,workNyz);
           }
         }
         this->NyzSeries = AF::Collapse(workNyz);
         auto timestop = std::chrono::high_resolution_clock::now();
         auto runtime = std::chrono::duration_cast
           <std::chrono::milliseconds>(timestop-timestart);
         return runtime;
       });

    auto asyncNzz = std::async(std::launch::async,
       [this,degree,&AsymDeriv]() {
         auto timestart = std::chrono::high_resolution_clock::now();
         std::vector<AF> workNzz;
         for(int i=0;i<(degree-1)/2;++i) {
           TriPoly diff = AsymDeriv.SelectDegree(2*i);
           for(const AF& tmpzz : this->NzzSeries) {
             tmpzz.AppendDiff(diff,workNzz);
           }
         }
         this->NzzSeries = AF::Collapse(workNzz);
         auto timestop = std::chrono::high_resolution_clock::now();
         auto runtime = std::chrono::duration_cast
           <std::chrono::milliseconds>(timestop-timestart);
         return runtime;
       });
#endif // OOMMF_THREADS

  }

  // Standard asymptotic demag class.
  class DemagAsymptotic : public DemagAsymptoticBase<Topolino> {
  public:
    DemagAsymptotic() = delete;
    DemagAsymptotic(OC_REAL8m hx,OC_REAL8m hy,OC_REAL8m hz,int degree)
      : DemagAsymptoticBase(hx,hy,hz,degree) {}
  };

  // Template class for integrals of DemagAsymptotic, used in
  // Euler-Maclaurin series convergence acceleration. See NOTES IX,
  // 28-Aug-2025, p122 for symmetry relations.
  template <Direction U>
  class DemagAsymptoticIntegral : public DemagAsymptoticBase<Topo> {
  public:
    DemagAsymptoticIntegral() = delete;
    DemagAsymptoticIntegral(OC_REAL8m hx,OC_REAL8m hy,OC_REAL8m hz,int degree);
  };

  // Specializations for each direction
  template <>
  class DemagAsymptoticIntegral<Direction::X>
    : public DemagAsymptoticBase<Topo> {
  public:
    DemagAsymptoticIntegral(OC_REAL8m hx,OC_REAL8m hy,OC_REAL8m hz,int degree)
      : DemagAsymptoticBase(hx,hy,hz,degree,
                            IxDipoleNxx,IxDipoleNxy,        // Txx,x ; Txy,x
                            InterchangeYZ(IxDipoleNxy),     // Txz,x
                            RotateCoordsXYZ(IzDipoleNxx),   // Tyy,x
                            InterchangeXZ(IzDipoleNxy),     // Tyz,x
                            InterchangeXZ(IzDipoleNxx)) {}  // Tzz,x
  };

  template <>
  class DemagAsymptoticIntegral<Direction::Y>
    : public DemagAsymptoticBase<Topo> {
  public:
    DemagAsymptoticIntegral(OC_REAL8m hx,OC_REAL8m hy,OC_REAL8m hz,int degree)
      : DemagAsymptoticBase(hx,hy,hz,degree,
                            InterchangeYZ(IzDipoleNxx),       // Txx,y
                            InterchangeXY(IxDipoleNxy),       // Txy,y
                            InterchangeYZ(IzDipoleNxy),       // Txz,y
                            InterchangeXY(IxDipoleNxx),       // Tyy,y
                            RotateCoordsXYZ(IxDipoleNxy),     // Tyz,y
                            RotateCoordsXZY(IzDipoleNxx)) {}  // Tzz,y
  };

  template <>
  class DemagAsymptoticIntegral<Direction::Z>
    : public DemagAsymptoticBase<Topo> {
  public:
    DemagAsymptoticIntegral(OC_REAL8m hx,OC_REAL8m hy,OC_REAL8m hz,int degree)
      : DemagAsymptoticBase(hx,hy,hz,degree,
                            IzDipoleNxx,IzDipoleNxy,        // Txx,z, Txy,z
                            RotateCoordsXZY(IxDipoleNxy),   // Txz,z
                            InterchangeXY(IzDipoleNxx),     // Tyy,z
                            InterchangeXZ(IxDipoleNxy),     // Tyz,z
                            InterchangeXZ(IxDipoleNxx)) {}  // Tzz,z
  };

  // -------------------------------------------------------------------

  // Template class for 2D integrals of DemagAsymptotic, used in
  // Euler-Maclaurin series convergence acceleration. See NOTES IX,
  // 5-Sep-2025, p123 for symmetry relations.

  template <Direction U,Direction V>
  class DemagAsymptoticIntegral2D : public DemagAsymptoticBase<Topo> {
  public:
    DemagAsymptoticIntegral2D() = delete;
    DemagAsymptoticIntegral2D(OC_REAL8m hx,OC_REAL8m hy,OC_REAL8m hz,
                              int degree);
    // Compile should throw an error if a template without a specialization
    // below is requested, as there will not be any constructor for it.
    // For example, DemagAsymptoticIntegral2D<Direction::X,Direction::X>
    // and DemagAsymptoticIntegral2D<Direction::Y,Direction::X> shouldn't
    // compile.
  };

  // Specializations for each direction pair
  template <>
  class DemagAsymptoticIntegral2D<Direction::X,Direction::Y>
    : public DemagAsymptoticBase<Topo> {
  public:
    DemagAsymptoticIntegral2D(OC_REAL8m hx,OC_REAL8m hy,OC_REAL8m hz,
                              int degree)
      : DemagAsymptoticBase(hx,hy,hz,degree,
                            IxyDipoleNxx,                     // Txx,xy
                            IxyDipoleNxy,                     // Txy,xy
                            RotateCoordsXZY(IyzDipoleNxy),    // Txz,xy
                            InterchangeXY(IxyDipoleNxx),      // Tyy,xy
                            InterchangeXZ(IyzDipoleNxy),      // Tyz,xy
                            InterchangeXZ(IyzDipoleNxx))   {} // Tzz,xy
  };

  template <>
  class DemagAsymptoticIntegral2D<Direction::X,Direction::Z>
    : public DemagAsymptoticBase<Topo> {
  public:
    DemagAsymptoticIntegral2D(OC_REAL8m hx,OC_REAL8m hy,OC_REAL8m hz,
                              int degree)
      : DemagAsymptoticBase(hx,hy,hz,degree,
                            InterchangeYZ(IxyDipoleNxx),      // Txx,xz
                            InterchangeXY(IyzDipoleNxy),      // Txy,xz
                            InterchangeYZ(IxyDipoleNxy),      // Txz,xz
                            InterchangeXY(IyzDipoleNxx),      // Tyy,xz
                            RotateCoordsXYZ(IyzDipoleNxy),    // Tyz,xz
                            RotateCoordsXZY(IxyDipoleNxx)) {} // Tzz,xz
  };

  template <>
  class DemagAsymptoticIntegral2D<Direction::Y,Direction::Z>
    : public DemagAsymptoticBase<Topo> {
  public:
    DemagAsymptoticIntegral2D(OC_REAL8m hx,OC_REAL8m hy,OC_REAL8m hz,
                              int degree)
      : DemagAsymptoticBase(hx,hy,hz,degree,
                            IyzDipoleNxx,                     // Txx,yz
                            IyzDipoleNxy,                     // Txy,yz
                            InterchangeYZ(IyzDipoleNxy),      // Txz,yz
                            RotateCoordsXYZ(IxyDipoleNxx),    // Tyy,yz
                            InterchangeXZ(IxyDipoleNxy),      // Tyz,yz
                            InterchangeXZ(IxyDipoleNxx))   {} // Tzz,yz
  };


  // -------------------------------------------------------------------

  template <Direction U>
  class DemagPeriodicTail {
    // Computes the tail term for the demag tensor 1D periodic in U,
    // using an asymptotic approximation to the non-periodic tensor of
    // user-specified degree asymp_degree, and the Euler-Maclaurin
    // formula of order EM_order. See NOTES VIII: 24-Feb/18-Mar-2020
    // p123-134, 16-Oct-2020 p151-157, and NOTES IX 9-Jun-2025 p112,
    // 28-Aug-2025 p120-122.
  public:
    DemagPeriodicTail() = delete;
    DemagPeriodicTail(OC_REAL8m hx,OC_REAL8m hy,OC_REAL8m hz,
                      OC_REAL8m window_width,OC_INT8m tail_start,
                      int asymp_degree,int EM_order);

    // The following member functions return approximations to the
    // tail sum
    //
    //   Tuv(x,y,z)
    //    = [\sum_(j=m)^(\infty) + \sum_(j=-\infty)^(-m)]
    //       Nuv(x,jW+y,z)
    //
    // where Nuv is the usual demag tensor element,
    //       W = window_width, m = tail_start
    // Substitute x/y/z depending on template parameter U
    // NB: Don't confuse tensor component u with periodic
    //     direction U.
    OC_REAL8m Txx(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const;
    OC_REAL8m Txy(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const;
    OC_REAL8m Txz(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const;
    OC_REAL8m Tyy(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const;
    OC_REAL8m Tyz(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const;
    OC_REAL8m Tzz(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const;
    size_t TermsN() const { return N.TermCount(); }
    size_t TermsN_I() const { return N_I.TermCount(); }
    std::string DumpN_I() const {
      return N_I.DumpTerms();
    }
    size_t TermsNp() const {
      size_t count=0;
      for(const DemagAsymptotic& tNp : Np) { count += tNp.TermCount(); }
      return count;
    }
  private:
    DemagAsymptotic N;        // Standard demag tensor asymptotic
    DemagAsymptoticIntegral<U> N_I;  // Integral wrt U of N
    std::vector<DemagAsymptotic> Np; // Derivatives wrt U of N
    const OC_REAL8m winoff;
    const OC_REAL8m c0;
    const OC_REAL8m c1;
    std::vector<OC_REAL8m> cw; // EM weights

    OC_REAL8m Tuv
    (OC_REAL8m(DemagAsymptotic::*Nuv)(ThreeVec) const,
     OC_REAL8m(DemagAsymptoticIntegral<U>::*NIuv)(ThreeVec) const,
     ThreeVec) const;
  };

  template <Direction U>
  DemagPeriodicTail<U>::DemagPeriodicTail
  (OC_REAL8m hx,OC_REAL8m hy,OC_REAL8m hz,
   OC_REAL8m window_width,OC_INT8m tail_start,
   int asymp_degree,int EM_order)
    : N(hx,hy,hz,asymp_degree),
      N_I(hx,hy,hz,asymp_degree),
      winoff(tail_start*window_width),
      c0(-1.0/window_width), c1(0.5)
  { // Note: EM_order is interpreted as 2*floor(EM_order/2),
    // i.e., it is converted to an even value.

    // Setup for Euler-Maclaurin summation weights (cw).
    // See NOTES VIII, 1-Mar-2020, (1)-(7) p129.
    if(EM_order<2) return;
    Bernoulli Bn;
    Np.reserve(EM_order/2);
    cw.reserve(EM_order/2);
    OC_REAL8m W = -0.5*window_width;
    DemagAsymptotic work = N;
    switch(U) { // U is a constexpr so switch should be optimized away
    case Direction::X:  work.Diff(TriPoly(1.0,1,0,0)); break;
    case Direction::Y:  work.Diff(TriPoly(1.0,0,1,0)); break;
    case Direction::Z:  work.Diff(TriPoly(1.0,0,0,1)); break;
    }
    work.Simplify();
    Np.push_back(work);
    cw.push_back(W*Bn[2]); // Holds c2, c4, c6, ... in (6;p129 NOTES VIII).
    for(int k=1;k<EM_order/2;++k) {
      switch(U) {
      case Direction::X:  work.Diff(TriPoly(1.0,2,0,0)); break;
      case Direction::Y:  work.Diff(TriPoly(1.0,0,2,0)); break;
      case Direction::Z:  work.Diff(TriPoly(1.0,0,0,2)); break;
      }
      work.Simplify();
      Np.push_back(work);
      W *= window_width*window_width/static_cast<OC_REAL8m>((2*k+1)*(2*k+2));
      cw.push_back(W*Bn[2*k+2]);
    }
  }

  template <Direction U>
  OC_REAL8m DemagPeriodicTail<U>::Tuv
  (OC_REAL8m(DemagAsymptotic::*Nuv)(ThreeVec) const,
   OC_REAL8m(DemagAsymptoticIntegral<U>::*NIuv)(ThreeVec) const,
   ThreeVec v) const
  {
    // Check centering; otherwise, shift by winoff
    assert(fabs(SelectComponent<U>(v)) < winoff/2);

    ThreeVec vp = Increment<U>(v,winoff);
    ThreeVec vm = Increment<U>(v,-winoff);

    // Integrals, (U+winoff,+\infty) + (-\infty,U-winoff).
    // Note the assumption that Nuv is 0 at (+-)\infty.
    // NB: c0 = -1/window_width
    OC_REAL8m G0 = c0*((N_I.*NIuv)(vp) - (N_I.*NIuv)(vm));

    // Lead correction term, 0.5*(Nuv(x,y+winoff,z) + Nuv(x,y-winoff,z)),
    // respectively x, z.
    OC_REAL8m G1 = c1*((N.*Nuv)(vp) + (N.*Nuv)(vm));

    // Euler-Maclaurin summation terms with Bernoulli coefficients.
    // This again assumes the derivative terms -> 0 at (+/-)\infty.
    // This is NOTES VIII, 1-Mar-2020 (7,p129).
    OC_REAL8m Bsum = 0.0;
    for(int k=0;static_cast<size_t>(k)<Np.size();++k) {
      OC_REAL8m Bk
        = cw[k]*((Np[k].*Nuv)(vp) - (Np[k].*Nuv)(vm));
#define SHOW_DETAILS 0
#if SHOW_DETAILS
      std::cout << "B[" << k << "] = " << Bk/N_I.SizeScale() << std::endl;
#endif
      Bsum += Bk;
    }

#if SHOW_DETAILS
    std::cout << "Tuv integrals/-window_y = A27 = "
              << OxsDemagV2Tensor::GroupDigits<OC_REAL8m>(16,G0/N_I.SizeScale())
              << std::endl;
    std::cout << "               G1 terms = A26 = "
              << OxsDemagV2Tensor::GroupDigits<OC_REAL8m>(16,G1/N_I.SizeScale())
              << std::endl;
    std::cout << "             Bsum terms = A25 = "
              << OxsDemagV2Tensor::GroupDigits<OC_REAL8m>(16,Bsum/N_I.SizeScale())
              << std::endl;
#endif
#undef SHOW_DETAILS
    return G0 + G1 + Bsum;
  }


  template <Direction U>
  OC_REAL8m DemagPeriodicTail<U>::Txx
  (OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const
  {
    return Tuv(&DemagAsymptotic::Nxx,&DemagAsymptoticIntegral<U>::Nxx,
               ThreeVec(x,y,z));
  }


  template <Direction U>
  OC_REAL8m DemagPeriodicTail<U>::Txy
  (OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const
  {
    return Tuv(&DemagAsymptotic::Nxy,&DemagAsymptoticIntegral<U>::Nxy,
               ThreeVec(x,y,z));
  }

  template <Direction U>
  OC_REAL8m DemagPeriodicTail<U>::Txz
  (OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const
  {
    return Tuv(&DemagAsymptotic::Nxz,&DemagAsymptoticIntegral<U>::Nxz,
               ThreeVec(x,y,z));
  }

  template <Direction U>
  OC_REAL8m DemagPeriodicTail<U>::Tyy
  (OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const
  {
    return Tuv(&DemagAsymptotic::Nyy,&DemagAsymptoticIntegral<U>::Nyy,
               ThreeVec(x,y,z));
  }

  template <Direction U>
  OC_REAL8m DemagPeriodicTail<U>::Tyz
  (OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const
  {
    return Tuv(&DemagAsymptotic::Nyz,&DemagAsymptoticIntegral<U>::Nyz,
               ThreeVec(x,y,z));
  }

  template <Direction U>
  OC_REAL8m DemagPeriodicTail<U>::Tzz
  (OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const
  {
    return Tuv(&DemagAsymptotic::Nzz,&DemagAsymptoticIntegral<U>::Nzz,
               ThreeVec(x,y,z));
  }

  // -------------------------------------------------------------------

  class DemagPeriodicTail2D_Interface {
  public:
    DemagPeriodicTail2D_Interface() {}
    virtual ~DemagPeriodicTail2D_Interface() {}
    virtual OC_REAL8m Txx(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const = 0;
    virtual OC_REAL8m Txy(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const = 0;
    virtual OC_REAL8m Txz(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const = 0;
    virtual OC_REAL8m Tyy(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const = 0;
    virtual OC_REAL8m Tyz(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const = 0;
    virtual OC_REAL8m Tzz(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const = 0;
    virtual size_t TermsN()       const = 0;
    virtual size_t TermsN_I()     const = 0;
    virtual std::string DumpN_I() const = 0;
    virtual size_t TermsNp()      const = 0;
  };

  template <Direction U,Direction V>
  class DemagPeriodicTail2D : public DemagPeriodicTail2D_Interface {
    // Computes the frame tail term for the demag tensor 2D periodic in
    // U,V using an asymptotic approximation to the non-periodic tensor
    // of user-specified degree asymp_degree, and the Euler-Maclaurin
    // formula of order EM_order. See NOTES VIII: 24-Feb/18-Mar-2020
    // p123-134 (in particular p129), 11/16-Oct-2020 p142-157, and NOTES
    // IX 9-Jun-2025 p112, 5-Sep-2025 p123.
  public:
    DemagPeriodicTail2D() = delete;
    DemagPeriodicTail2D(OC_REAL8m hx,OC_REAL8m hy,OC_REAL8m hz,
                        OC_REAL8m window_width_u,OC_INT8m tail_start_u,
                        OC_REAL8m window_width_v,OC_INT8m tail_start_v,
                        int asymp_degree,int EM_order,
                        int pbc_dimension_);
    // The following member functions return approximations to the
    // corner tail sums
    //
    //   Tuv(x,y,z)
    //    = [\sum_(j=tu,k=tv)^(\infty,\infty) +
    //       \sum_(j=-\infty,k=tv)^(-tu,\infty)
    //       \sum_(j=-\infty,k=-\infty)^(-tu,-tv)
    //       \sum_(j=tu,k=-\infty)^(\infty,-tv)
    //       Nuv(jWx+x,kWy+y,z)
    //
    // where Nuv is the usual demag tensor element,
    //       Wu,v = window_width, tu,v = tail_start
    // Substitute x/y/z depending on template parameters U,V
    // NB: Don't confuse tensor components u,v with periodic
    //     directions U,V
    OC_REAL8m Txx(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const;
    OC_REAL8m Txy(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const;
    OC_REAL8m Txz(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const;
    OC_REAL8m Tyy(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const;
    OC_REAL8m Tyz(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const;
    OC_REAL8m Tzz(OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const;
    size_t TermsN() const { return N.TermCount(); }
    size_t TermsN_I() const { return c_F00.TermCount(); }
    std::string DumpN_I() const {
      return c_F00.DumpTerms();
    }
    size_t TermsNp() const {
      size_t count=0;
      for(auto tNp : c_Fm0) { count += tNp.TermCount(); }
      for(auto tNp : c_F0n) { count += tNp.TermCount(); }
      for(auto tNp : c_Fmn) { count += tNp.TermCount(); }
      return count;
    }
  private:
    // Notes:
    //
    //  (1) The c_F?? terms each include the corresponding cu(Wu).cv(Wv)
    //      factor.
    //
    //  (2) The cF??(j[,k]) accessors include appropriate offsets into the
    //      underlying vector arrays to follow the notation used in NOTES
    //      VIII p130. Specifically, cFmn(j,k) referencing
    //      cj(Wu).ck(Wv).Fjk accesses c_Fmn[j-1][k-1], cFm0(j)
    //      referencing cj(Wu).Fj0 accesses c_Fm0[j-1], and cF0n(k) for
    //      ck(Wv).F0k goes to c_F0n[k-1].
    //
    //  (3) c_F00, c_Fm0, and c_F0n are all DemagAsymptoticBase<Topo>
    //      objects, while Fmn are DemagAsymptoticBase<Topolino>. (Class
    //      DemagAsymptotic is literally a bare wrapper around
    //      DemagAsymptoticBase<Topolino>.)

    DemagAsymptotic N;  // Standard demag tensor asymptotic, == Fmn[1][1]
    DemagAsymptoticIntegral<U> N_Iu; // Dog run integrals.
    DemagAsymptoticIntegral<V> N_Iv; // These DON'T include the cu,cv coefs??
    DemagAsymptoticIntegral2D<U,V> c_F00; // 2D integral wrt U and V of N.

    // Derivative terms for Euler-Maclaurin summation, These all include
    // cu,cv weights
    std::vector< DemagAsymptoticBase<Topo> > c_Fm0; // m>=1, derivatives of F00 wrt U.
    std::vector< DemagAsymptoticBase<Topo> > c_F0n; // n>=1, derivatives of F00 wrt V
    std::vector< DemagAsymptotic > c_Fmn; // m>=1, n>=1

    // Accessor functions
    inline const DemagAsymptoticBase<Topo>& cFm0(int m) const { // m >=1
      assert(1<=m && m<=1+EM_order/2);
      return c_Fm0[m-1];
    }
    inline const DemagAsymptoticBase<Topo>& cF0n(int n) const { // n >=1
      assert(1<=n && n<=1+EM_order/2);
      return c_F0n[n-1];
    }
    inline const DemagAsymptotic& cFmn(int m,int n) const { // m,n >=1
      assert(1<=m && m<=1+EM_order/2 && 1<=n && n<=1+EM_order/2);
      return c_Fmn[(1+EM_order/2)*(n-1)+(m-1)];
    }

    const OC_INT8m tail_start_u, tail_start_v;
    const int  pbc_dimension;
    const OC_REAL8m window_width_u, window_width_v;

    const OC_REAL8m c0u,c0v;
    const OC_REAL8m c1u,c1v;
    std::vector<OC_REAL8m> cwu; // EM weights, u direction // Q: Do we need to store these?
    std::vector<OC_REAL8m> cwv; // EM weights, v direction

    const int EM_order;

    // The next-to-last argument has to be DemagAsymptoticBase<Topo>::*
    // so that it can be used with Fm0 and F0n. But a
    // DemagAsymptoticIntegral2D<U,V>::* can be passed in, as
    // DemagAsymptoticIntegral2D is a child of
    // DemagAsymptoticBase<Topo>.  DemagAsymptoticIntegral is also a
    // child of DemagAsymptoticBase<Topo>, so perhaps all three of these
    // could be replaced with a single argument.
    //
    // OTOH, DemagAsymptotic is a child of DemagAsymptoticBase<Topolino>,
    // so we do need a separate function pointer argument for that, unless
    // we want to create a generic non-templated wrapper to DemagAsymptoticBase
    // with virtual function calls to Nxx, Nxy, etc.
    OC_REAL8m Tuv
    (OC_REAL8m(DemagAsymptotic::*Nuv)(ThreeVec) const,
     OC_REAL8m(DemagAsymptoticIntegral<U>::*NIu)(ThreeVec) const,
     OC_REAL8m(DemagAsymptoticIntegral<V>::*NIv)(ThreeVec) const,
     OC_REAL8m(DemagAsymptoticBase<Topo>::*NIuv)(ThreeVec) const,
     ThreeVec) const;
  };

  template <Direction U,Direction V>
  DemagPeriodicTail2D<U,V>::DemagPeriodicTail2D
  (OC_REAL8m hx,OC_REAL8m hy,OC_REAL8m hz,
   OC_REAL8m window_width_u_,OC_INT8m tail_start_u_,
   OC_REAL8m window_width_v_,OC_INT8m tail_start_v_,
   int asymp_degree,int EM_order_,
   int pbc_dimension_)
    : N(hx,hy,hz,asymp_degree),
      N_Iu(hx,hy,hz,asymp_degree),
      N_Iv(hx,hy,hz,asymp_degree),
      c_F00(hx,hy,hz,asymp_degree),
      tail_start_u(tail_start_u_),
      tail_start_v(tail_start_v_),
      pbc_dimension(pbc_dimension_),
      window_width_u(window_width_u_),
      window_width_v(window_width_v_),
      c0u(-1.0/window_width_u_),
      c0v(-1.0/window_width_v_),
      c1u(0.5),c1v(0.5),EM_order(EM_order_)
  { // Note: EM_order is interpreted as 2*floor(EM_order/2),
    // i.e., it is converted to an even value.

    // NB: c_F00 has to be constructed in the initializer list because the
    // DemagPeriodicTail2D class has no default constructor. But we want to
    // compute derivatives off of the bare F00 without its cu.cv summation
    // weight, so at this point c_F00 is really just F00. The weighting
    // is added later before return.

    if(pbc_dimension<0 || pbc_dimension>2) {
      std::string errmsg = "Programming error: Invalid pbc dimension, "
        + std::to_string(pbc_dimension)
        + ", to DemagPeriodicTail2D constructor. Should be 0, 1, or 2.";
      throw(errmsg);
    }
    if(pbc_dimension == 0) {
      return; // This class is a NOP for pbc_dimension == 0
    }

    // Setup for Euler-Maclaurin summation weights (cw).
    // See NOTES VIII, 1-Mar-2020, (1)-(7) p129.
    std::vector<OC_REAL8m> cu; cu.reserve(2+EM_order/2);
    std::vector<OC_REAL8m> cv; cv.reserve(2+EM_order/2);
    cu.push_back(-1.0/window_width_u); cu.push_back(0.5); // Bn[1] = -0.5
    cv.push_back(-1.0/window_width_v); cv.push_back(0.5);
    if(EM_order>=2) {
      Bernoulli Bn;
      OC_REAL8m Bwgt = Bn[2];
      OC_REAL8m cu_scale = -0.5*window_width_u;
      OC_REAL8m cv_scale = -0.5*window_width_v;
      cu.push_back(cu_scale*Bwgt);
      cv.push_back(cv_scale*Bwgt);
      for(int k=4;k<=EM_order;k+=2) {
        Bwgt = Bn[k];
        cu_scale *= window_width_u*window_width_u/(k*(k-1));
        cu.push_back(cu_scale*Bwgt);
        cv_scale *= window_width_v*window_width_v/(k*(k-1));
        cv.push_back(cv_scale*Bwgt);
      }
    }

    c_Fmn.reserve((1+EM_order/2)*(1+EM_order/2));
    DemagAsymptotic workbase = N;
    for(int k=1;k<2+EM_order/2;++k) {
      if(k==2) {
        switch(V) { // V is a constexpr so switch should be optimized away
        case Direction::X:  workbase.Diff(TriPoly(1.0,1,0,0)); break;
        case Direction::Y:  workbase.Diff(TriPoly(1.0,0,1,0)); break;
        case Direction::Z:  workbase.Diff(TriPoly(1.0,0,0,1)); break;
        }
      } else if(k>2) {
        switch(V) {
        case Direction::X:  workbase.Diff(TriPoly(1.0,2,0,0)); break;
        case Direction::Y:  workbase.Diff(TriPoly(1.0,0,2,0)); break;
        case Direction::Z:  workbase.Diff(TriPoly(1.0,0,0,2)); break;
        }
      }
      workbase.Simplify();
      c_Fmn.push_back(workbase);  // j == 1 pass
      c_Fmn.back().Rescale(cu[1] * cv[k]);  // Include cu.cv weight
      DemagAsymptotic work = workbase;
      for(int j=2;j<2+EM_order/2;++j) {
        if(j==2) {
          switch(U) { // U is a constexpr so switch should be optimized away
          case Direction::X:  work.Diff(TriPoly(1.0,1,0,0)); break;
          case Direction::Y:  work.Diff(TriPoly(1.0,0,1,0)); break;
          case Direction::Z:  work.Diff(TriPoly(1.0,0,0,1)); break;
          }
        } else {
          switch(U) {
          case Direction::X:  work.Diff(TriPoly(1.0,2,0,0)); break;
          case Direction::Y:  work.Diff(TriPoly(1.0,0,2,0)); break;
          case Direction::Z:  work.Diff(TriPoly(1.0,0,0,2)); break;
          }
        }
        work.Simplify();
        c_Fmn.push_back(work);
        c_Fmn.back().Rescale(cu[j] * cv[k]);  // cu.cv weight
      }
    }

    { // Fill Fm0
      c_Fm0.reserve(1+EM_order/2);
      DemagAsymptoticBase<Topo> edgeworkU = c_F00; // As noted above,
      // here c_F00 is really just F00 without the cu.cv weight.  Unlike
      // the Fmn case above where we start with N, here we start with F00
      // and so need to take 1 derivative to get F10. We take 1 derivative
      // again to get F20. Each successive Fn0 is built taking 2
      // derivatives of the previous element.
      switch(U) { // U is a constexpr so switch should be optimized away
      case Direction::X:  edgeworkU.Diff(TriPoly(1.0,1,0,0)); break;
      case Direction::Y:  edgeworkU.Diff(TriPoly(1.0,0,1,0)); break;
      case Direction::Z:  edgeworkU.Diff(TriPoly(1.0,0,0,1)); break;
      }
      edgeworkU.Simplify();
      c_Fm0.push_back(edgeworkU);
      c_Fm0.back().Rescale(cu[1] * cv[0]); // F10
      for(int j=2;j<2+EM_order/2;++j) {
        if(j==2) {
          switch(U) {
          case Direction::X:  edgeworkU.Diff(TriPoly(1.0,1,0,0)); break;
          case Direction::Y:  edgeworkU.Diff(TriPoly(1.0,0,1,0)); break;
          case Direction::Z:  edgeworkU.Diff(TriPoly(1.0,0,0,1)); break;
          }
        } else {
          switch(U) {
          case Direction::X:  edgeworkU.Diff(TriPoly(1.0,2,0,0)); break;
          case Direction::Y:  edgeworkU.Diff(TriPoly(1.0,0,2,0)); break;
          case Direction::Z:  edgeworkU.Diff(TriPoly(1.0,0,0,2)); break;
          }
        }
        edgeworkU.Simplify();
        c_Fm0.push_back(edgeworkU);
        c_Fm0.back().Rescale(cu[j] * cv[0]); // Fj0
      }
    }

    { // Fill F0n
      c_F0n.reserve(1+EM_order/2);
      DemagAsymptoticBase<Topo> edgeworkV = c_F00; // Actually "F00"
      switch(V) { // V is a constexpr so switch should be optimized away
      case Direction::X:  edgeworkV.Diff(TriPoly(1.0,1,0,0)); break;
      case Direction::Y:  edgeworkV.Diff(TriPoly(1.0,0,1,0)); break;
      case Direction::Z:  edgeworkV.Diff(TriPoly(1.0,0,0,1)); break;
      }
      edgeworkV.Simplify();
      c_F0n.push_back(edgeworkV);
      c_F0n.back().Rescale(cu[0] * cv[1]); // F01
      for(int k=2;k<2+EM_order/2;++k) {
        if(k==2) {
          switch(V) {
          case Direction::X:  edgeworkV.Diff(TriPoly(1.0,1,0,0)); break;
          case Direction::Y:  edgeworkV.Diff(TriPoly(1.0,0,1,0)); break;
          case Direction::Z:  edgeworkV.Diff(TriPoly(1.0,0,0,1)); break;
          }
        } else {
          switch(V) {
          case Direction::X:  edgeworkV.Diff(TriPoly(1.0,2,0,0)); break;
          case Direction::Y:  edgeworkV.Diff(TriPoly(1.0,0,2,0)); break;
          case Direction::Z:  edgeworkV.Diff(TriPoly(1.0,0,0,2)); break;
          }
        }
        edgeworkV.Simplify();
        c_F0n.push_back(edgeworkV);
        c_F0n.back().Rescale(cu[0] * cv[k]); // F0k
      }
    }

    // Include the "c0" weights in F00
    c_F00.Rescale(cu[0] * cv[0]);
  }

  bool showme(0);

  template <Direction U,Direction V>
  OC_REAL8m DemagPeriodicTail2D<U,V>::Tuv
  (OC_REAL8m(DemagAsymptotic::*Nuv)(ThreeVec) const,
   OC_REAL8m(DemagAsymptoticIntegral<U>::*NIu)(ThreeVec) const,
   OC_REAL8m(DemagAsymptoticIntegral<V>::*NIv)(ThreeVec) const,
   OC_REAL8m(DemagAsymptoticBase<Topo>::*NIuv)(ThreeVec) const,
   ThreeVec r) const
  { // Computes 1D and 2D framing tails:
    //
    // In the 1D case ---
    //   2 dog runs:
    //      (U + e_u.[M1+1].W1, e_u.\infty)   x V
    // with e_u \in {-1,1}.
    // NB: In 1D PBC case, "u" is the periodic dimension.
    //
    // In the 2D case ---
    //   4 dog runs:
    //      (U + e_u.[M1+1].W1, e_u.\infty)   x (V - M2.W2, V + M2.W2)
    //      (U - M1.W1, U + M1.W1)     x (V + e_v.[M2+1].W2, e_v.\infty)
    // and
    //   4 corners:
    //      (U + e_u.[M1+1].W1, e_u.\infty) x (V + e_v.[M2+1].W2,e_v.\infinty)
    // with e_u, e_v \in {-1,1}.
    //
    // See NOTES VIII, 1-Mar-2020, p129-131.
    //
    // The companion finite sums should cover
    //
    //   ([-M1,M1].W1+r1) x ([-M2,M2].W2+r2)
    //
    // inclusive, so that tensor N is computed at each periodic image
    // exactly once.

    // TODO: (1) Find bug for mu/mv = 0
    //       (2) Dog runs should converge with lower order k/p than
    //           corners, which may speed up results considerably.
    //           Alternately, perhaps the 1D sums could be combined
    //           into a 2D integral, finite along one dimension?

    // Set up corner offsets
    const OC_REAL8m winoff_u0 = tail_start_u*window_width_u;     // M1.W1
    const OC_REAL8m winoff_u1 = (tail_start_u+1)*window_width_u; // (M1+1).W1
    const OC_REAL8m winoff_v0 = tail_start_v*window_width_v;     // M2.W2
    const OC_REAL8m winoff_v1 = (tail_start_v+1)*window_width_v; // (M2+1).W2

    // Location base
    OC_REAL8m ru = SelectComponent<U>(r);
    OC_REAL8m rv = SelectComponent<V>(r);
    assert(-window_width_u/2. <= ru && ru < window_width_u/2.);
    assert(-window_width_v/2. <= rv && rv < window_width_v/2.);

    assert(EM_order > 0);
    const int pu = 1 + EM_order/2;
    const int pv = pu;

    // Dog runs with infinite tails along U
    // NB: The N_Iu/v terms DO NOT include the cu/cv coefs.
    //     --> Should this be changed?
    OC_REAL8m G0u=0; // Integral terms
    OC_REAL8m EMu=0; // Euler-Maclaurin summation Bernoulli coefficients
    {
      OC_REAL8m half_EMu = 0;
      ThreeVec vm(0,0,0), vp(0,0,0);
      vp = Increment<V>(Increment<U>(r,winoff_u1), -winoff_v0);
      vm = Increment<V>(Increment<U>(r,-winoff_u1),-winoff_v0);
      for(OC_INT8m k = -tail_start_v; k <= tail_start_v; ++k) {
        // Integrals, (U+winoff,+\infty) + (-\infty,U-winoff).
        // Note the assumption that Nuv is 0 at (+-)\infty.
        // NB: c0u = -1/window_width_u. The terms have different
        // signs because one is from up to \infty, and the other
        // is from -infty to -um.
        G0u += c0u*((N_Iu.*NIu)(vp) - (N_Iu.*NIu)(vm));

        // EM correction terms, including lead terms. Check NOTES VIII,
        // 1-Mar-2020 (14; p130) concerning the sign on the c_k
        // coefficients.
        // Note: The cFmn terms embed the cu * cv coefficient, as needed for
        // the 2D sums. However, for the 1D sum we need only the cu for
        // u-sums, and only cv for v-sums. But cu_1(Wu) = cv_1(Wv) = 1/2 for
        // all W, so we just need to include a correction factor of "2".
        // See NOTES IX, 16-Apr-2026, (13,p161).
        half_EMu += (cFmn(1,1).*Nuv)(vp) + (cFmn(1,1).*Nuv)(vm);
        for(int i=2; i<=pu; ++i) {
          half_EMu += (cFmn(i,1).*Nuv)(vp) - (cFmn(i,1).*Nuv)(vm);
        }

        vp = Increment<V>(vp, window_width_v);
        vm = Increment<V>(vm, window_width_v); // Is it better to run vm
        /// from top to bottom instead?
      }
      EMu += 2 * half_EMu;
      if(showme) { std::cerr << "G0u = " << G0u << ", EMu = " << EMu << std::endl; }
    }

    if(pbc_dimension == 1) return G0u + EMu;

    // Dog runs with infinite tails along V
    // NB: The N_Iu/v terms DO NOT include the cu,cv coefs. Should this be changed?
    OC_REAL8m G0v=0; // Integral terms
    OC_REAL8m EMv=0; // Euler-Maclaurin summation Bernoulli coefficients
    {
      OC_REAL8m half_EMv = 0;
      ThreeVec um(0,0,0), up(0,0,0);
      up = Increment<U>(Increment<V>(r,winoff_v1), -winoff_u0);
      um = Increment<U>(Increment<V>(r,-winoff_v1),-winoff_u0);
      for(OC_INT8m k = -tail_start_u; k <= tail_start_u; ++k) {
        // Integrals, (V+winoff,+\infty) + (-\infty,V-winoff).
        // Note the assumption that Nuv is 0 at (+-)\infty.
        // NB: c0u = -1/window_width_v. The term have different
        // signs because one is from vp to \infty, and the other
        // is from -infty to vm.
        G0v += c0v*((N_Iv.*NIv)(up) - (N_Iv.*NIv)(um));

        // EM correction terms, including lead terms. Check NOTES VIII,
        // 1-Mar-2020 (14; p130) concerning the sign on the c_k
        // coefficients.
        // Note: The cFmn terms embed the cu * cv coefficient, as needed for
        // the 2D sums. However, for the 1D sum we need only the cu for
        // u-sums, and only cv for v-sums. But cu_1(Wu) = cv_1(Wv) = 1/2 for
        // all W, so we just need to include a correction factor of "2".
        // See NOTES IX, 16-Apr-2026, (13,p161).
        half_EMv += (cFmn(1,1).*Nuv)(up) + (cFmn(1,1).*Nuv)(um);
        for(int i=2; i<=pv; ++i) {
          half_EMv += (cFmn(1,i).*Nuv)(up) - (cFmn(1,i).*Nuv)(um);
        }

        up = Increment<U>(up, window_width_u);
        um = Increment<U>(um, window_width_u); // Is it better to run um
        /// from top to bottom instead?
      }
      EMv += 2 * half_EMv;
      if(showme) { std::cerr << "G0v = " << G0v << ", EMv = " << EMv << std::endl; }
    }

    // Corners
    OC_REAL8m G0uv=0; // Integral terms
    OC_REAL8m EMuv=0; // Euler-Maclaurin summation Bernoulli coefficients
    { // Note coefficient sign reversals, vis-a-vis NOTES VIII
      // 1-Mar-2020 (14; p130).
      const ThreeVec upp(Increment<U>(Increment<V>(r, winoff_v1), winoff_u1));
      const ThreeVec ump(Increment<U>(Increment<V>(r, winoff_v1),-winoff_u1));
      const ThreeVec umm(Increment<U>(Increment<V>(r,-winoff_v1),-winoff_u1));
      const ThreeVec upm(Increment<U>(Increment<V>(r,-winoff_v1), winoff_u1));
      // iu = iv = 0
      G0uv = (c_F00.*NIuv)(upp) - (c_F00.*NIuv)(ump)
           + (c_F00.*NIuv)(umm) - (c_F00.*NIuv)(upm);

      // iu = 0, iv = 1
      G0uv += (cF0n(1).*NIuv)(upp) - (cF0n(1).*NIuv)(ump)
            - (cF0n(1).*NIuv)(umm) + (cF0n(1).*NIuv)(upm);

      // iu = 1, iv = 0
      G0uv += (cFm0(1).*NIuv)(upp) + (cFm0(1).*NIuv)(ump)
            - (cFm0(1).*NIuv)(umm) - (cFm0(1).*NIuv)(upm);

      // iu = 0, iv > 1
      for(int iv=2; iv<=pv; ++iv) {
        G0uv +=  (cF0n(iv).*NIuv)(upp) - (cF0n(iv).*NIuv)(ump)
               + (cF0n(iv).*NIuv)(umm) - (cF0n(iv).*NIuv)(upm);
      }

      // iu > 1, iv = 0
      for(int iu=2; iu<=pu; ++iu) {
        G0uv += (cFm0(iu).*NIuv)(upp) - (cFm0(iu).*NIuv)(ump)
              + (cFm0(iu).*NIuv)(umm) - (cFm0(iu).*NIuv)(upm);
      }

      // iu = 1, iv = 1
      EMuv += (cFmn(1,1).*Nuv)(upp) + (cFmn(1,1).*Nuv)(ump)
            + (cFmn(1,1).*Nuv)(umm) + (cFmn(1,1).*Nuv)(upm);

      // iu = 1, iv > 1
      for(int iv=2; iv<=pv; ++iv) {
        EMuv += (cFmn(1,iv).*Nuv)(upp) + (cFmn(1,iv).*Nuv)(ump)
              - (cFmn(1,iv).*Nuv)(umm) - (cFmn(1,iv).*Nuv)(upm);
      }

      // iu > 1, iv = 1
      for(int iu=2; iu<=pu; ++iu) {
        EMuv += (cFmn(iu,1).*Nuv)(upp) - (cFmn(iu,1).*Nuv)(ump)
              - (cFmn(iu,1).*Nuv)(umm) + (cFmn(iu,1).*Nuv)(upm);
      }

      // iu > 2, iv >2
      for(int iu=2; iu<=pu; ++iu) {
        for(int iv=2; iv<pv; ++iv) {
          EMuv += (cFmn(iu,iv).*Nuv)(upp) - (cFmn(iu,iv).*Nuv)(ump)
                + (cFmn(iu,iv).*Nuv)(umm) - (cFmn(iu,iv).*Nuv)(upm);
        }
      }
      if(showme) { std::cerr << "G0uv = " << G0uv << ", EMuv = " << EMuv << std::endl; }
    }

#define SHOW_CHECK 0
#if SHOW_CHECK  // Corner checks
    static int corner_pass_count = 0;
    const std::array<const char*, 6> corner_tensor_component =
      {"Nxx","Nxy","Nxz","Nyy","Nyz","Nzz"}; // Assume client uses this order
    std::cout << corner_tensor_component[corner_pass_count] << " corners: ";
    if(++corner_pass_count
       >= static_cast<int>(corner_tensor_component.size())) {
      corner_pass_count = 0; // Safety
    }
    for(int qi=-1;qi<2;qi+=2) {    // qi \in {-1,1}
      for(int qj=-1;qj<2;qj+=2) {  // qj \in {-1,1}
        // The sign weights come from the Euler-Maclaurin summation weights,
        // cw.  The total weight cw_k = c_k(u).c_k(v), where (u,v) is the
        // evaluation point.  In particular, sign(ck(u)) = 1 if k=1, and
        // sign(u) for k=0 or k>1.  For each of u and v, here sign(u)=qi,
        // and sign(v)=qj.

        OC_REAL8m qsum = 0.0;
        const ThreeVec qpp(Increment<U>(Increment<V>(r, qj*winoff_v1),
                                        qi*winoff_u1));
        // iu = iv = 0
        qsum += qi*qj*(c_F00.*NIuv)(qpp);

        // iu = 0, iv = 1
        qsum += qi*(cF0n(1).*NIuv)(qpp);

        // iu = 1, iv = 0
        qsum += qj*(cFm0(1).*NIuv)(qpp);

        // iu = 0, iv > 1
        for(int iv=2; iv<=pv; ++iv) {
          qsum += qi*qj*(cF0n(iv).*NIuv)(qpp);
        }

        // iu > 1, iv = 0
        for(int iu=2; iu<=pu; ++iu) {
          qsum += qi*qj*(cFm0(iu).*NIuv)(qpp);
        }

        // iu = 1, iv = 1
        qsum += (cFmn(1,1).*Nuv)(qpp);

        // iu = 1, iv > 1
        for(int iv=2; iv<=pv; ++iv) {
          qsum += qj*(cFmn(1,iv).*Nuv)(qpp);
        }

        // iu > 1, iv = 1
        for(int iu=2; iu<=pu; ++iu) {
          qsum += qi*(cFmn(iu,1).*Nuv)(qpp);
        }

        // iu > 2, iv >2
        for(int iu=2; iu<=pu; ++iu) {
          for(int iv=2; iv<pv; ++iv) {
            qsum += qi*qj*(cFmn(iu,iv).*Nuv)(qpp);
          }
        }

        std::cout << "   " << GroupDigits(15,qsum /* -1*2*3/4./PI */);
      }
    }
    std::cout << std::endl;
    //    std::cout << "Corners 4  = " << G0uv + EMuv << "\n" << std::endl;
#endif // SHOW_CHECK, corner checks
#undef SHOW_CHECK

#define SHOW_CHECK 0
#if SHOW_CHECK  // Dog run checks
    static int dogrun_pass_count = 0;
    const std::array<const char*, 6> dogrun_tensor_component =
      {"Nxx","Nxy","Nxz","Nyy","Nyz","Nzz"}; // Assume client uses this order
    std::cout << dogrun_tensor_component[dogrun_pass_count] << " Dog runs:";
    if(++dogrun_pass_count
       >= static_cast<int>(dogrun_tensor_component.size())) {
      dogrun_pass_count = 0; // Safety
    }

    OC_REAL8m qsumup = 0.0;
    OC_REAL8m qsumum = 0.0;
    OC_REAL8m qsumvp = 0.0;
    OC_REAL8m qsumvm = 0.0;
    // Dog runs with infinite tails along U
    // NB: The N_Iu/v terms DO NOT include the cu/cv coefs. Should this be changed?
    {
      ThreeVec vm(0,0,0), vp(0,0,0);
      vp = Increment<V>(Increment<U>(r,winoff_u1), -winoff_v0);
      vm = Increment<V>(Increment<U>(r,-winoff_u1),-winoff_v0);
      for(OC_INT8m k = -tail_start_v; k <= tail_start_v; ++k) {
        // Integrals, (U+winoff,+\infty) + (-\infty,U-winoff).
        // Note the assumption that Nuv is 0 at (+-)\infty.
        // NB: c0u = -1/window_width_u. The terms have different
        // signs because one is from up to \infty, and the other
        // is from -infty to -um.
        qsumup += c0u*(N_Iu.*NIu)(vp);
        qsumum -= c0u*(N_Iu.*NIu)(vm);

        // EM correction terms, including lead terms. Check NOTES VIII,
        // 1-Mar-2020 (14; p130) concerning the sign on the c_k
        // coefficients.
        // Note: The cu * cv coefficients are included in cFmn.
        qsumup += 2*(cFmn(1,1).*Nuv)(vp);  // Is "2" factor correction for 1D sums
        qsumum += 2*(cFmn(1,1).*Nuv)(vm);  // See NOTES IX, 16-Apr-2026, (13,p161)
        for(int i=2; i<=pu; ++i) {
          qsumup += 2*(cFmn(i,1).*Nuv)(vp);
          qsumum -= 2*(cFmn(i,1).*Nuv)(vm);
        }

        vp = Increment<V>(vp, window_width_v);
        vm = Increment<V>(vm, window_width_v); // Is it better to run vm
        /// from top to bottom instead?
      }
    }

    // Dog runs with infinite tails along V
    // NB: The N_Iu/v terms DO NOT include the cu,cv coefs. Should this be changed?
    {
      ThreeVec um(0,0,0), up(0,0,0);
      up = Increment<U>(Increment<V>(r,winoff_v1), -winoff_u0);
      um = Increment<U>(Increment<V>(r,-winoff_v1),-winoff_u0);
      for(OC_INT8m k = -tail_start_u; k <= tail_start_u; ++k) {
        // Integrals, (U+winoff,+\infty) + (-\infty,U-winoff).
        // Note the assumption that Nuv is 0 at (+-)\infty.
        // NB: c0u = -1/window_width_v. The term have different
        // signs because one is from vp to \infty, and the other
        // is from -infty to vm.
        qsumvp += c0v*(N_Iv.*NIv)(up);
        qsumvm -= c0v*(N_Iv.*NIv)(um);

        // EM correction terms, including lead terms. Check NOTES VIII,
        // 1-Mar-2020 (14; p130) concerning the sign on the c_k
        // coefficients.
        // Note: The cu * cv coefficients are included in cFmn.
        qsumvp += 2*(cFmn(1,1).*Nuv)(up); // DITTO on "2" AS ABOVE
        qsumvm += 2*(cFmn(1,1).*Nuv)(um);
        for(int i=2; i<=pv; ++i) {
          qsumvp += 2*(cFmn(1,i).*Nuv)(up);
          qsumvm -= 2*(cFmn(1,i).*Nuv)(um);
        }

        up = Increment<U>(up, window_width_u);
        um = Increment<U>(um, window_width_u); // Is it better to run um
        /// from top to bottom instead?
      }
    }
    std::cout << "  " << GroupDigits(15,qsumup)
              << "  " << GroupDigits(15,qsumvp)
              << "  " << GroupDigits(15,qsumum)
              << "  " << GroupDigits(15,qsumvm)
              << std::endl;
#endif // SHOW_CHECK, dog run checks
#undef SHOW_CHECK

    // Test case: hx=1, hy=2, hz=3
    // Base point: (3,8,6), Wx=50, Wy=70
    //
    // Results from Mathematica via
    //
    //    Corner sums:
    //     sum := NSum[q[3+50 i,8+70 j, 6], {i,4,Infinity}, {j,4,Infinity},
    //                 Method -> EulerMaclaurin, PrecisionGoal -> 12];
    //    for quadrant I, and adjusted suitably for the other quadrants.
    //
    //    Interleaved are results from dipole_sum.cc (labeled "DPSUM") with
    //    upper bound 10^7. Note that dipole_sum.cc excludes the upper
    //    bound in the sum, so while the command for the first quadrant is
    //
    //      ./dipole_sum --volume 6 Nxx 3 8 6 50 70 4 10000000 4 10000000
    //
    //    for the second quadrant the equivalent command is
    //
    //      ./dipole_sum --volume 6 Nxx 3 8 6 50 70 -9999999 -3 4 10000000
    //
    //
    //    Dog run sums:
    //     sum := NSum[q[3+50  i,8+70 j,6] , {i, 4, Infinity}, {j, -3, 3},
    //                 Method -> EulerMaclaurin, PrecisionGoal -> 15];
    //    for x-->+inf, and adjusted suitably for the other runs.
    //
    // Many warnings were issued during the Mathematica run concerning
    // precision issues, so caveat emptor:
    //
    // *************************************************
    // *** Results for dipole O(1/R^3) term:
    //   --- CORNERS Nxx ---
    //   i=-1, j=-1, Nxx = -1.5013 7487 2510 42e-7
    //              DPSUM: -1.5013 5267 0940 2635 e-07
    //
    //   i=-1, j= 1, Nxx = -1.3629 4797 6926 80e-7
    //              DPSUM: -1.3629 2577 5363 6296 e-07
    //
    //   i= 1, j=-1, Nxx = -1.5251 8788 7398 45e-7
    //              DPSUM: -1.5251 6568 5831 0098 e-07
    //
    //   i= 1, j= 1, Nxx = -1.3867 6095 8930 34e-7
    //              DPSUM: -1.3867 3875 7369 9335 e-07
    //   ---
    //   --- CORNERS Nxy ---
    //   i=-1, j=-1, Nxy = -4.6466 9070 7741 70e-7
    //   i=-1, j= 1, Nxy =  4.4483 6124 3796 88e-7
    //   i= 1, j=-1, Nxy =  4.5913 3545 1743 68e-7
    //   i= 1, j= 1, Nxy = -4.3997 1435 8029 78e-7
    //   ---
    //   --- CORNERS Nxz ---
    //   i=-1, j=-1, Nxz =  5.2179 8257 2245 11e-9
    //   i=-1, j= 1, Nxz =  4.7383 8857 8336 56e-9
    //   i= 1, j=-1, Nxz = -5.1224 7647 6148 45e-9
    //   i= 1, j= 1, Nxz = -4.6589 7731 3880 93e-9
    //   ---
    //   --- CORNERS Nyy ---
    //   i=-1, j=-1, Nyy = -2.3728 6464 9350 97e-7
    //   i=-1, j= 1, Nyy = -2.3579 4937 2275 43e-7
    //   i= 1, j=-1, Nyy = -2.2973 8229 5260 52e-7
    //   i= 1, j= 1, Nyy = -2.2871 7675 8981 62e-7
    //   ---
    //   --- CORNERS Nyz ---
    //   i=-1, j=-1, Nyz =  5.9613 8433 7932 14e-9
    //   i=-1, j= 1, Nyz = -5.5525 9428 1966 91e-9
    //   i= 1, j=-1, Nyz =  5.7729 0831 2994 84e-9
    //   i= 1, j= 1, Nyz = -5.3868 6562 5973 77e-9
    //   ---
    //   --- CORNERS Nzz ---
    //   i=-1, j=-1, Nzz =  3.8742 3952 1861 76e-7
    //   i=-1, j= 1, Nzz =  3.7208 9734 9202 58e-7
    //   i= 1, j=-1, Nzz =  3.8225 7018 2659 35e-7
    //   i= 1, j= 1, Nzz =  3.6739 3771 7912 35e-7
    //   ---
    //   --- DOG RUN Nxx ---
    //   x-->+inf, Nxx = -1.2301 0678 4321 04e-6
    //   y-->+inf, Nxx =  2.7497 0893 5857 57e-7
    //   x-->-inf, Nxx = -1.2871 1867 3613 58e-6
    //   y-->-inf, Nxx =  3.0265 6275 9910 76e-7
    //   ---
    //   --- DOG RUN Nxy ---
    //   x-->+inf, Nxy = -1.9162 6390 2045 38e-8
    //   y-->+inf, Nxy = -4.8646 8857 6713 99e-9
    //   x-->-inf, Nxy =  1.9833 8679 4159 94e-8
    //   y-->-inf, Nxy =  5.5355 2559 9869 50e-9
    //   ---
    //   --- DOG RUN Nxz ---
    //   x-->+inf, Nxz = -4.0854 7295 5496 40e-8
    //   y-->+inf, Nxz = -7.9411 2644 5604 68e-11
    //   x-->-inf, Nxz =  4.4199 3385 8998 91e-8
    //   y-->-inf, Nxz = -9.5506 0960 7914 74e-11
    //   ---
    //   --- DOG RUN Nyy ---
    //   x-->+inf, Nyy =  4.5845 6495 9651 35e-7
    //   y-->+inf, Nyy = -6.0660 5004 7898 43e-7
    //   x-->-inf, Nyy =  4.7308 2428 8741 87e-7
    //   y-->-inf, Nyy = -6.7534 9817 7586 43e-7
    //   ---
    //   --- DOG RUN Nyz ---
    //   x-->+inf, Nyz = -3.8605 8310 3575 99e-10
    //   y-->+inf, Nyz = -1.4152 6534 4302 97e-8
    //   x-->-inf, Nyz = -4.0881 8066 0623 32e-10
    //   y-->-inf, Nyz =  1.6786 8684 5061 30e-8
    //   ---
    //   --- DOG RUN Nzz ---
    //   x-->+inf, Nzz =  7.7165 0288 3559 01e-7
    //   y-->+inf, Nzz =  3.3163 4111 2040 80e-7
    //   x-->-inf, Nzz =  8.1403 6244 7393 97e-7
    //   y-->-inf, Nzz =  3.7269 3541 7675 63e-7
    //   ---
    //
    // *************************************************
    //
    // *** Results for the O(1/R^5) term:
    //   Thu Apr 16 08:20:57 PM EDT 2026
    //   --- CORNERS Nxx2 ---
    //   i=-1, j=-1, Nxx2 = -1.3433 2600 6561 68e-13
    //   i=-1, j= 1, Nxx2 = -1.6482 8734 3925 97e-13
    //   i= 1, j=-1, Nxx2 = -9.7166 9901 5670 02e-14
    //   i= 1, j= 1, Nxx2 = -1.3550 1300 9443 53e-13
    //   ---
    //   --- CORNERS Nxy2 ---
    //   i=-1, j=-1, Nxy2 =  2.2436 1645 7032 26e-12
    //   i=-1, j= 1, Nxy2 = -1.8703 8833 5784 67e-12
    //   i= 1, j=-1, Nxy2 = -2.2260 3345 0279 76e-12
    //   i= 1, j= 1, Nxy2 =  1.8615 2872 1162 88e-12
    //   ---
    //   --- CORNERS Nxz2 ---
    //   i=-1, j=-1, Nxz2 = -1.1834 8517 5290 33e-13
    //   i=-1, j= 1, Nxz2 = -9.6379 0060 2401 87e-14
    //   i= 1, j=-1, Nxz2 =  1.1492 0355 1512 45e-13
    //   i= 1, j= 1, Nxz2 =  9.3875 5118 7129 57e-14
    //   ---
    //   --- CORNERS Nyy2 ---
    //   i=-1, j=-1, Nyy2 =  3.7549 8287 9643 75e-12
    //   i=-1, j= 1, Nyy2 =  3.3309 6280 2292 34e-12
    //   i= 1, j=-1, Nyy2 =  3.6014 3811 7390 52e-12
    //   i= 1, j= 1, Nyy2 =  3.2067 1159 0798 69e-12
    //   ---
    //   --- CORNERS Nyz2 ---
    //   i=-1, j=-1, Nyz2 = -1.8550 7931 2929 60e-13
    //   i=-1, j= 1, Nyz2 =  1.5695 7460 6144 89e-13
    //   i= 1, j=-1, Nyz2 = -1.7646 7856 1194 11e-13
    //   i= 1, j= 1, Nyz2 =  1.4983 4518 6822 93e-13
    //   ---
    //   --- CORNERS Nzz2 ---
    //   i=-1, j=-1, Nzz2 = -3.6206 8752 6916 82e-12
    //   i=-1, j= 1, Nzz2 = -3.1662 7210 6580 69e-12
    //   i= 1, j=-1, Nzz2 = -3.5043 2728 5251 37e-12
    //   i= 1, j= 1, Nzz2 = -3.0712 7986 1667 37e-12
    //   ---
    //   --- DOG RUN Nxx2 ---
    //   x-->+inf, Nxx2 =  6.1950 6834 3382 55e-11
    //   y-->+inf, Nxx2 =  3.0012 2424 3959 42e-13
    //   x-->-inf, Nxx2 =  6.8500 5793 2176 92e-11
    //   y-->-inf, Nxx2 =  2.3140 6182 6187 67e-13
    //   ---
    //   --- DOG RUN Nxy2 ---
    //   x-->+inf, Nxy2 =  3.6573 7199 7372 21e-13
    //   y-->+inf, Nxy2 =  8.8596 1458 8375 74e-15
    //   x-->-inf, Nxy2 = -3.7538 1792 4687 27e-13
    //   y-->-inf, Nxy2 = -1.7583 0064 9648 35e-14
    //   ---
    //   --- DOG RUN Nxz2 ---
    //   x-->+inf, Nxz2 =  5.8997 0179 9857 68e-12
    //   y-->+inf, Nxz2 =  2.5124 2383 7013 01e-15
    //   x-->-inf, Nxz2 = -6.7610 6804 8831 86e-12
    //   y-->-inf, Nxz2 =  3.4290 0421 2157 98e-15
    //   ---
    //   --- DOG RUN Nyy2 ---
    //   x-->+inf, Nyy2 = -6.8095 1445 5882 56e-12
    //   y-->+inf, Nyy2 =  6.9539 6314 3618 59e-12
    //   x-->-inf, Nyy2 = -7.0883 2775 2270 93e-12
    //   y-->-inf, Nyy2 =  8.9695 8662 0714 35e-12
    //   ---
    //   --- DOG RUN Nyz2 ---
    //   x-->+inf, Nyz2 =  2.6679 6515 6482 02e-14
    //   y-->+inf, Nyz2 =  6.3196 4607 0297 55e-13
    //   x-->-inf, Nyz2 =  2.8634 3727 4551 18e-14
    //   y-->-inf, Nyz2 = -8.4721 7144 8204 12e-13
    //   ---
    //   --- DOG RUN Nzz2 ---
    //   x-->+inf, Nzz2 = -5.5141 1689 7794 29e-11
    //   y-->+inf, Nzz2 = -7.2540 8556 7919 87e-12
    //   x-->-inf, Nzz2 = -6.1412 2515 6949 82e-11
    //   y-->-inf, Nzz2 = -9.2009 9280 3596 33e-12
    //   ---
    //   16.94user 101.09system 6:38:24elapsed 0%CPU (0avgtext+0avgdata 108348maxresident)k
    //   40inputs+8outputs (8major+19796minor)pagefaults 0swaps
    //   Fri Apr 17 02:59:21 AM EDT 2026
    // *************************************************
    //
    //   Test runs, demagpbc.cc, for base point r=(3,8,6), h=(1,2,3), Wx=50, Wy=70,
    //   and corner start point r + (4 Wx, 4 Wy, 0) (inclusive):
    //
    //                 -------------- Asymptotic order k = 3 -----------------------
    //   [mepuche:~/git-oommf/work/oommf/dvl]$ ./linux-x86_64/demagpbc 3 1 2 3 xy 50 3 70 3 15 3 8 6
    //   #    Corner:              -/-                        -/+                        +/-                        +/+
    //   Nxx corners:   -1.5013 7487 2584 929e-07  -1.3629 4797 7024 511e-07  -1.5251 8788 7401 864e-07  -1.3867 6095 8986 623e-07
    //   Nxy corners:   -4.6466 9070 7463 320e-07   4.4483 6124 3681 355e-07   4.5913 3545 1500 604e-07  -4.3997 1435 7914 949e-07
    //   Nxz corners:    5.2179 8257 2378 983e-09   4.7383 8857 8599 753e-09  -5.1224 7647 6075 281e-09  -4.6589 7731 4011 296e-09
    //   Nyy corners:   -2.3728 6464 9255 704e-07  -2.3579 4937 2172 218e-07  -2.2973 8229 5236 165e-07  -2.2871 7675 8917 945e-07
    //   Nyz corners:    5.9613 8433 7088 744e-09  -5.5525 9428 1610 886e-09   5.7729 0831 2284 071e-09  -5.3868 6562 5633 485e-09
    //   Nzz corners:    3.8742 3952 1840 636e-07   3.7208 9734 9196 729e-07   3.8225 7018 2638 029e-07   3.6739 3771 7904 569e-07
    //
    //   #    Dog run:           x-->+inf                   y-->+inf                   -inf<--x                   -inf<--y
    //   Nxx Dog runs:  -1.2301 0678 7039 651e-06   2.7497 0893 6023 558e-07  -1.2871 1867 8323 758e-06   3.0265 6276 0173 292e-07
    //   Nxy Dog runs:  -1.9162 6403 5376 039e-08  -4.8646 8857 8307 376e-09   1.9833 8703 3385 017e-08   5.5355 2560 1983 094e-09
    //   Nxz Dog runs:  -4.0854 7302 7479 323e-08  -7.9411 2645 4711 390e-11   4.4199 3398 3967 406e-08  -9.5506 0963 3549 864e-11
    //   Nyy Dog runs:   4.5845 6497 3859 138e-07  -6.0660 5005 4616 659e-07   4.7308 2431 4106 823e-07  -6.7534 9819 4479 625e-07
    //   Nyz Dog runs:  -3.8605 8423 7332 940e-10  -1.4152 6536 7676 502e-08  -4.0881 8284 0538 821e-10   1.6786 8690 7973 764e-08
    //   Nzz Dog runs:   7.7165 0289 6537 373e-07   3.3163 4111 8593 103e-07   8.1403 6246 9130 742e-07   3.7269 3543 4306 333e-07
    //
    //   --- Point (3,8,6) ---
    //      3.0144 9676 3996 8564e-004   -2.9143 7079 2065 0993e-004   -2.1029 1976 5572 1638e-004
    //                                   -3.4137 5597 8665 1053e-004   -5.4931 4212 4855 8332e-004
    //                                                                  3.9925 9214 6682 4889e-005
    //
    //
    //                 -------- Asymptotic order k = 3 & 5 combined ----------------
    //   [mepuche:~/git-oommf/work/oommf/dvl]$ ./linux-x86_64/demagpbc 5 1 2 3 xy 50 3 70 3 15 3 8 6
    //   #    Corner:              -/-                        -/+                        +/-                        +/+
    //   Nxx corners:   -1.5013 7621 5538 247e-07  -1.3629 4962 3931 400e-07  -1.5251 8885 8509 999e-07  -1.3867 6231 3303 843e-07
    //   Nxy corners:   -4.6466 6827 1298 657e-07   4.4483 4253 9797 911e-07   4.5913 1319 1166 069e-07  -4.3996 9574 2627 687e-07
    //   Nxz corners:    5.2178 6421 6543 909e-09   4.7382 9212 0098 724e-09  -5.1223 6154 9245 887e-09  -4.6588 8336 7933 404e-09
    //   Nyy corners:   -2.3728 2709 9427 088e-07  -2.3579 1606 2544 251e-07  -2.2973 4628 0855 153e-07  -2.2871 4469 1802 099e-07
    //   Nyz corners:    5.9611 9882 9157 318e-09  -5.5524 3732 4150 038e-09   5.7727 3184 4428 022e-09  -5.3867 1579 1114 690e-09
    //   Nzz corners:    3.8742 0331 4965 335e-07   3.7208 6568 6475 650e-07   3.8225 3513 9365 152e-07   3.6739 0700 5105 944e-07
    //
    //   #    Dog run:           x-->+inf                   y-->+inf                   -inf<--x                   -inf<--y
    //   Nxx Dog runs:  -1.2300 4483 6346 316e-06   2.7497 1193 7247 795e-07  -1.2870 5017 7726 726e-06   3.0265 6507 4235 086e-07
    //   Nxy Dog runs:  -1.9162 2746 1257 593e-08  -4.8646 7971 8692 003e-09   1.9833 4949 4472 007e-08   5.5355 0801 8977 662e-09
    //   Nxz Dog runs:  -4.0848 8305 6936 475e-08  -7.9408 7521 2407 679e-11   4.4192 5787 6499 309e-08  -9.5502 6673 3015 241e-11
    //   Nyy Dog runs:   4.5844 9687 8673 630e-07  -6.0659 8051 4975 969e-07   4.7307 5343 0754 573e-07  -6.7534 0849 8587 282e-07
    //   Nyz Dog runs:  -3.8603 1743 5609 832e-10  -1.4152 0217 1178 651e-08  -4.0878 9648 6421 893e-10   1.6786 0218 6147 843e-08
    //   Nzz Dog runs:   7.7159 5148 4789 532e-07   3.3162 6857 7728 173e-07   8.1397 4834 6512 685e-07   3.7268 4342 4352 199e-07
    //
    //   --- Point (3,8,6) ---
    //      3.0144 9806 8509 7606e-004   -2.9143 7079 2161 5787e-004   -2.1029 1977 4185 8563e-004
    //                                   -3.4137 5581 9467 1566e-004   -5.4931 4212 7007 0482e-004
    //                                                                  3.9925 7750 9573 9604e-005
    //
    //                 ------------ Asymptotic order k = 5 - 3 ---------------------
    //  The computed difference between these, which should represent the
    //  O(1/R^5) term contribution:
    //
    //   #    Corner:              -/-                        -/+                        +/-                        +/+
    //   Nxx Cnr/Diffs: -1.3429 5331 8109 737e-13  -1.6469 0688 9154 431e-13  -9.7110 8134 9013 099e-14  -1.3543 1722 0126 802e-13
    //   Nxy Cnr/Diffs:  2.2436 1646 6327 623e-12  -1.8703 8834 4390 554e-12  -2.2260 3345 3488 361e-12   1.8615 2872 6198 750e-12
    //   Nxz Cnr/Diffs: -1.1835 5835 0739 923e-13  -9.6458 5010 2876 642e-14   1.1492 6829 3932 952e-13   9.3946 0778 9268 996e-14
    //   Nyy Cnr/Diffs:  3.7549 8286 1601 104e-12   3.3309 6279 6684 792e-12   3.6014 3810 1202 842e-12   3.2067 1158 4579 915e-12
    //   Nyz Cnr/Diffs: -1.8550 7931 4266 688e-13   1.5695 7460 8477 523e-13  -1.7646 7856 0492 699e-13   1.4983 4518 7951 580e-13
    //   Nzz Cnr/Diffs: -3.6206 8753 0081 298e-12  -3.1662 7210 7901 698e-12  -3.5043 2728 7712 711e-12  -3.0712 7986 2514 295e-12
    //
    //   #    Dog run:           x-->+inf                   y-->+inf                   -inf<--x                   -inf<--y
    //   Nxx Dog/Diffs:  6.1950 6933 3484 332e-11   3.0012 2423 6600 873e-13   6.8500 5970 31899 06e-11   2.3140 6179 3941 809e-13
    //   Nxy Dog/Diffs:  3.6574 1184 4615 462e-13   8.8596 1537 3600 208e-15  -3.7538 9130 09953 25e-13  -1.7583 0054 3186 014e-14
    //   Nxz Dog/Diffs:  5.8997 0542 8478 295e-12   2.5124 2303 7112 062e-15  -6.7610 7468 09705 17e-12   3.4290 0534 6231 821e-15
    //   Nyy Dog/Diffs: -6.8095 1855 0794 283e-12   6.9539 6406 8994 618e-12  -7.0883 3522 50245 08e-12   8.9695 8923 4264 695e-12
    //   Nyz Dog/Diffs:  2.6680 1723 1081 578e-14   6.3196 4978 5092 198e-13   2.8635 4116 92772 64e-14  -8.4721 8259 2100 591e-13
    //   Nzz Dog/Diffs: -5.5141 1747 8410 197e-11  -7.2540 8649 3025 282e-12  -6.1412 2618 05709 88e-11  -9.2009 9541 3447 117e-12
    //
    //   --- Point (3,8,6) DIFF ---
    //       1.3045 1290 4491 163e-10    -9.6479 3566 2188 134e-15     -8.6136 9271 2659 132e-13
    //                                    1.5919 7948 8773 515e-11     -2.1512 1431 9526 251e-13
    //                                                                 -1.4637 1085 2826 414e-10
    //

    return G0u + G0v + G0uv +  EMu + EMv + EMuv;
  }


  template <Direction U,Direction V>
  OC_REAL8m DemagPeriodicTail2D<U,V>::Txx
  (OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const
  {
    return Tuv(&DemagAsymptotic::Nxx,             // AFAICT it should suffice
               &DemagAsymptoticIntegral<U>::Nxx,  // to pass in one Base<Topo>
               &DemagAsymptoticIntegral<V>::Nxx,  // and one Base<Topolino>
               &DemagAsymptoticBase<Topo>::Nxx,
               ThreeVec(x,y,z));
  }


  template <Direction U,Direction V>
  OC_REAL8m DemagPeriodicTail2D<U,V>::Txy
  (OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const
  {
#if ZERO_BRANCH_CODE
    if(x==0.0 || y==0.0) return 0.0;
#endif
    return Tuv(&DemagAsymptotic::Nxy,
               &DemagAsymptoticIntegral<U>::Nxy,
               &DemagAsymptoticIntegral<V>::Nxy,
               &DemagAsymptoticIntegral2D<U,V>::Nxy,
               ThreeVec(x,y,z));
    // Note: DemagAsymptoticIntegral2D<U,V>::* gets downcast to
    //       DemagAsymptoticBase<Topo>::*
  }

  template <Direction U,Direction V>
  OC_REAL8m DemagPeriodicTail2D<U,V>::Txz
  (OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const
  {
#if ZERO_BRANCH_CODE
    if(x==0.0 || z==0.0) return 0.0;
#endif
    return Tuv(&DemagAsymptotic::Nxz,
               &DemagAsymptoticIntegral<U>::Nxz,
               &DemagAsymptoticIntegral<V>::Nxz,
               &DemagAsymptoticIntegral2D<U,V>::Nxz,
               ThreeVec(x,y,z));
  }

  template <Direction U,Direction V>
  OC_REAL8m DemagPeriodicTail2D<U,V>::Tyy
  (OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const
  {
    return Tuv(&DemagAsymptotic::Nyy,
               &DemagAsymptoticIntegral<U>::Nyy,
               &DemagAsymptoticIntegral<V>::Nyy,
               &DemagAsymptoticIntegral2D<U,V>::Nyy,
               ThreeVec(x,y,z));
  }

  template <Direction U,Direction V>
  OC_REAL8m DemagPeriodicTail2D<U,V>::Tyz
  (OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const
  {
#if ZERO_BRANCH_CODE
    if(y==0.0 || z==0.0) return 0.0;
#endif
    return Tuv(&DemagAsymptotic::Nyz,
               &DemagAsymptoticIntegral<U>::Nyz,
               &DemagAsymptoticIntegral<V>::Nyz,
               &DemagAsymptoticIntegral2D<U,V>::Nyz,
               ThreeVec(x,y,z));
  }

  template <Direction U,Direction V>
  OC_REAL8m DemagPeriodicTail2D<U,V>::Tzz
  (OC_REAL8m x,OC_REAL8m y,OC_REAL8m z) const
  {
    return Tuv(&DemagAsymptotic::Nzz,
               &DemagAsymptoticIntegral<U>::Nzz,
               &DemagAsymptoticIntegral<V>::Nzz,
               &DemagAsymptoticIntegral2D<U,V>::Nzz,
               ThreeVec(x,y,z));
  }

} // Namespace OxsDemag


////////////////////////////////////////////////////////////////////////
// ENTRY CODE BLOCK

class Oxs_DemagV2Tensor : public Oxs_DemagTensor {
public:
  virtual const char* ClassName() const; // ClassName() is
  /// automatically generated by the OXS_EXT_REGISTER macro.

  Oxs_DemagV2Tensor() = delete;
  Oxs_DemagV2Tensor
  (const char* name,     // Child instance id
   Oxs_Director* newdtr, // App director
   const char* argstr)   // MIF input block parameters
    : Oxs_DemagTensor(name,newdtr,argstr),
      asymptotic_order(7), EM_p_order(12), EM_tail_start(1000.) {

    // NOTE: The following 3 parameters affect the tail sum only.
    //       Additional controls would be needed to change the default
    //       direct sum region.
    asymptotic_order = GetIntInitValue("asymptotic_order",asymptotic_order);
    if(asymptotic_order < 3 || asymptotic_order%2 == 0) {
      throw Oxs_ExtError(this,"Invalid demag tensor parameter request:"
                         " asymptotic_order must be >= 3 and odd.");
    }

    EM_p_order = GetIntInitValue("EM_p_order",EM_p_order);
    if(EM_p_order<1 || (EM_p_order>1 && EM_p_order%2 != 0)) {
      throw Oxs_ExtError(this,"Invalid demag tensor parameter request:"
                         " EM_p_order must be either 1 or >= 2 and even.");
    }

    EM_tail_start = GetRealInitValue("EM_tail_start",EM_tail_start);
    if(EM_tail_start<=0.0) {
      throw Oxs_ExtError(this,"Invalid demag tensor parameter request:"
                         " EM_tail_start must be a non-negative offset"
                         " distance in cell units.");
    }
  }

  virtual ~Oxs_DemagV2Tensor() noexcept {}

  virtual void FillDemagTensor
  (const Oxs_Mesh* mesh,
   Oxs_3DArray<Oxs_DemagTensor::A_coefs>& Atensor);
  // NB: It is the responsibility of FillDemagTensor to allocate
  //     Atensor memory to size matching *mesh import.

private:
  int asymptotic_order;     // Should be odd and >=3
  int EM_p_order;           // Should be either 1 or >=2 and even
  OC_REAL8m EM_tail_start;  // Euler-Maclaurin tail start, in cells.
};

void Oxs_DemagV2Tensor::FillDemagTensor
(const Oxs_Mesh* genmesh,
 Oxs_3DArray<Oxs_DemagTensor::A_coefs>& Atensor)
{
  // DemagV2Tensor requires a rectangular mesh
  const Oxs_CommonRectangularMesh* mesh
    = dynamic_cast<const Oxs_CommonRectangularMesh*>(genmesh);
  if(mesh==nullptr) {
    std::string msg=std::string("Object ")
      + std::string(genmesh->InstanceName())
      + std::string(" is not a rectangular mesh.");
    throw msg;
  }

  // Consistency checks
  const Oxs_RectangularMesh* rectmesh
    = dynamic_cast<const Oxs_RectangularMesh*>(mesh);
  const Oxs_PeriodicRectangularMesh* pbcmesh
    = dynamic_cast<const Oxs_PeriodicRectangularMesh*>(mesh);
  if(rectmesh == nullptr && pbcmesh == nullptr) {
    std::string msg=std::string("Object ")
      + std::string(genmesh->InstanceName())
      + std::string(" is neither Oxs_RectangularMesh nor"
                    " Oxs_PeriodicRectangularMesh as required by \"")
      + std::string(ClassName())
      + std::string("\".");

    throw msg;
  }

  // Discretization cell dimensions, in meters
  OC_REAL8m hx = mesh->EdgeLengthX();
  OC_REAL8m hy = mesh->EdgeLengthY();
  OC_REAL8m hz = mesh->EdgeLengthZ();
  if(hx<=0.0 || hy<=0.0 || hz<=0.0) {
    std::string msg=std::string("Invalid mesh discretization");
    throw msg;
  }

  //////////////////////////////////////////////
  // For demag calculation, all that matters is the relative
  // size of dx, dy and dz.  If possible, rescale these to
  // integers, as this may help reduce floating point error
  // a wee bit.  If not possible, then rescale so largest
  // value is 1.0.
  {
    OXS_DEMAG_REAL_ANALYTIC ddx = hx;
    OXS_DEMAG_REAL_ANALYTIC ddy = hy;
    OXS_DEMAG_REAL_ANALYTIC ddz = hz;
    OXS_DEMAG_REAL_ANALYTIC p1,q1,p2,q2;
    if(Xp_FindRatApprox(ddx,ddy,1e-12,1000,p1,q1)
       && Xp_FindRatApprox(ddz,ddy,1e-12,1000,p2,q2)) {
      OC_REALWIDE q1w,q2w;
      q1.DownConvert(q1w); q2.DownConvert(q2w);
      OXS_DEMAG_REAL_ANALYTIC gcd = Nb_GcdFloat(q1w,q2w);
      ddx = p1*q2/gcd;
      ddy = q1*q2/gcd;
      ddz = p2*q1/gcd;
    } else {
      OXS_DEMAG_REAL_ANALYTIC maxedge=ddx;
      if(ddy>maxedge) maxedge=ddy;
      if(ddz>maxedge) maxedge=ddz;
      ddx/=maxedge; ddy/=maxedge; ddz/=maxedge;
    }
    ddx.DownConvert(hx);  ddy.DownConvert(hy);  ddz.DownConvert(hz);
  }

  // Base window dimensions, in number of cells
  const OC_INDEX rdimx = mesh->DimX();
  const OC_INDEX rdimy = mesh->DimY();
  const OC_INDEX rdimz = mesh->DimZ();
  if(rdimx==0 || rdimy==0 || rdimz==0) return; // Empty mesh!

  // NB: It is the responsibility of FillDemagTensor to allocate
  //     Atensor memory to size matching *mesh import.
  Atensor.SetDimensions(rdimx,rdimy,rdimz);

  // Base window dimension, in meters. We may want to allow optional
  // specification of larger windows to support periodic patterns with
  // large non-magnetic gaps.
  const OC_REAL8m Wx = hx*rdimx;
  const OC_REAL8m Wy = hy*rdimy;
  const OC_REAL8m Wz = hz*rdimz;

  // The following parameters should be controllable from the MIF
  // Specify block, but for now just use reasonable defaults. Here k
  // is the order of the asymptotic approximation, p is the number of
  // E-M correction terms, {+,-}mu*Wu is tail integral start offset
  // for the first periodic direction (if any), and {+,-}mv*Wv is the
  // tail integral start offset for the second periodic direction (if
  // any), where "u" stands in for the 1D periodic direction, and
  // "u,v" are the 2D periodic directions in alphabetical order.  To
  // simplify the coding "u" is taken to be "x" and "v" is "y", with
  // rotation corrections applied following the tensor computation.
  // Cf. NOTES IX p160.
  const int korder = asymptotic_order; // Should be odd and >=3
  const int p      = EM_p_order; // Should be either 1 or >=2 and even
  OC_INT8m mu = 0;
  OC_INT8m mv = 0;
  const OC_REAL8m cell_delta = pow(hx*hy*hz,1./3.);
  const OC_REAL8m tail_start = EM_tail_start/cell_delta;

  enum class PBC { NONE, X, Y, Z, XY, XZ, YZ, XYZ };
  PBC pbc_type(PBC::NONE);

  int pbc_dimension = 0;
  if(pbcmesh == nullptr) {
    pbc_type = PBC::NONE;
  } else {
    int xperiodic = 0;
    int yperiodic = 0;
    int zperiodic = 0;
    xperiodic = pbcmesh->IsPeriodicX();
    yperiodic = pbcmesh->IsPeriodicY();
    zperiodic = pbcmesh->IsPeriodicZ();
    pbc_dimension = xperiodic + yperiodic + zperiodic;
    if(pbc_dimension == 0) {
      std::string msg
        = std::string("No periodic direction(s) specified for object ")
        + std::string(genmesh->InstanceName())
        + std::string(" which is of periodic type (\"")
        + std::string(ClassName())
        + std::string("\").");
      throw msg;
    } else if(pbc_dimension == 1) {
      if(xperiodic)      {
        pbc_type = PBC::X;
        mu = 1 + static_cast<OC_INT8m>(ceil(tail_start/Wx));
      } else if(yperiodic) {
        pbc_type = PBC::Y;
        mu = 1 + static_cast<OC_INT8m>(ceil(tail_start/Wy));
      } else if(zperiodic) {
        pbc_type = PBC::Z;
        mu = 1 + static_cast<OC_INT8m>(ceil(tail_start/Wz));
      } else {
        throw(std::string("Coding error."));
      }
    } else if(pbc_dimension == 2) {
      if(xperiodic && yperiodic)      {
        pbc_type = PBC::XY;
        mu = 1 + static_cast<OC_INT8m>(ceil(tail_start/Wx));
        mv = 1 + static_cast<OC_INT8m>(ceil(tail_start/Wy));
      } else if(xperiodic && zperiodic) {
        pbc_type = PBC::XZ;
        mu = 1 + static_cast<OC_INT8m>(ceil(tail_start/Wx));
        mv = 1 + static_cast<OC_INT8m>(ceil(tail_start/Wz));
      } else if(yperiodic && zperiodic) {
        pbc_type = PBC::YZ;
        mu = 1 + static_cast<OC_INT8m>(ceil(tail_start/Wy));
        mv = 1 + static_cast<OC_INT8m>(ceil(tail_start/Wz));
      }
      else {
        throw(std::string("Coding error."));
      }
    } else {
      std::string msg=std::string("Object ")
        + std::string(genmesh->InstanceName())
        + std::string(" supports at most 2 periodic directions, not ")
        + std::to_string(pbc_dimension)
        + std::string(".");
      throw msg;
    }
  }

  std::vector< std::string > errors;
  if(pbc_type == PBC::NONE) {
    if(mu != 0 || mv != 0) {
      errors.push_back("mu and mv should be 0 for PBC == none");
    }
  } else {
    if(korder<3 || korder%2 != 1) {
      errors.push_back("Bad k; should be odd and >= 3");
    }
    if(p<1 || (p>1 && p%2 == 1)) {
      errors.push_back("Bad p; should be either 1 or even");
    }
    if(mu<1) {
      errors.push_back("Bad tail margin mu; should be >= 1 for PBC");
    }
    if(pbc_dimension == 1 && mv != 0) {
      errors.push_back("Bad mv; should be 0 for 1D PBC");
    } else if(mv<1) {
      errors.push_back("Bad tail margin mv; should be >= 1 for 2D PBC");
    }
  }

  if(errors.size()>0) {
    std::string errmsg;
    for(auto msg : errors) {
      errmsg += msg + "\n";
    }
    errmsg.pop_back();
    throw(errmsg);
  }

  // Internal PBC coordiate transformation:
  //
  //   PBC == X : No change
  //          Y : (xyz) -> (yzx)
  //          Z : (xyz) -> (zxy)
  //         XY : No change
  //         XZ : (xyz) -> (zxy)
  //         YZ : (xyz) -> (yzx)
  //
  // Computations using the transformed coordinates are then always
  // periodic in X for 1D PBC, and XY for 2D PBC. The transformation is
  // then undone on the back side before writing the output tensor file.
  //
  // Note 1: The dsr output, if requested, is always in the transformed
  //         coordinate space.
  //
  // Note 2: These transformation retain the coordinate righthand
  //         chirality.
  //
  // Note 3: In the implementation, dummy coordinates (u,v,w) replace
  //         (x,y,z) in the transformed coordinate space.
  OC_REAL8m hu=0.0, hv=0.0,  hw=0.0;
  OC_REAL8m Wu=0.0, Wv=0.0,  Ww=0.0;
  if(pbc_type == PBC::NONE
     || pbc_type == PBC::X
     || pbc_type == PBC::XY) {
    hu = hx;  hv = hy;  hw = hz;
    Wu = Wx;  Wv = Wy;  Ww = Wz;
    // mu and mv are unchanged
  } else if(pbc_type == PBC::Z
            || pbc_type == PBC::XZ) {
    hu = hz;  hv = hx;  hw = hy;
    Wu = Wz;  Wv = Wx;  Ww = Wy;
    auto mtmp = mu; mu = mv; mv = mtmp;
    /// Note: "XZ" is treated internally as "ZX" to maintain chirality.
  } else if(pbc_type == PBC::Y
            || pbc_type == PBC::YZ) {
    hu = hy;  hv = hz;  hw = hx;
    Wu = Wy;  Wv = Wz;  Ww = Wx;
    // mu and mv are unchanged
  } else {
    throw(std::string("Coding error."));
  }

  // Initialize tensor and frame support:
  //
  // 1) tensor_calc computes the demag tensor for a single offset, using
  //    the analytic formulae for the near field, and transitioning to
  //    various order asymptotics in the far field.
  //
  // 2) frame contains the code for computing the demag tensor tail
  //    truncation adjustment for a single offset.
  //
  // 3) tensor is an Nu x Nv x Nw array created to hold the demag tensor
  //    values across the full sample volume.
  //    NOTE: OxsDemagV2Tensor::DemagTensor<> default initializes with zeros.
  //

  const OC_INT8m Nu = static_cast<OC_INT8m>(round(Wu/hu));
  if(abs(Nu*hu - Wu) > 0.01*hu) {
    throw(std::string("Wu not an integral multiple of hu"));
  }
  const OC_INT8m Nv = static_cast<OC_INT8m>(round(Wv/hv));
  if(abs(Nv*hv - Wv) > 0.01*hv) {
    throw(std::string("Wv not an integral multiple of hv"));
  }
  const OC_INT8m Nw = static_cast<OC_INT8m>(round(Ww/hw));
  if(abs(Nw*hw - Ww) > 0.01*hw) {
    throw(std::string("Ww not an integral multiple of hw"));
  }
  // Fix up window sizes to match cell boundaries; should be NOPs.
  // (Note: Ww = Nw*hw is not used.)
  Wu = Nu*hu;  Wv = Nv*hv;

  const OC_INT8m sample_size = Nu * Nv * Nw;
  OxsDemagV2Tensor::ComputeDemagTensor tensor_calc(hu,hv,hw); // Single tensor

  using TAIL_TYPE = OxsDemagV2Tensor::DemagPeriodicTail2D<OxsDemagV2Tensor::Direction::X,
                                                  OxsDemagV2Tensor::Direction::Y>;
  std::unique_ptr<TAIL_TYPE> frame;

  if(pbc_type != PBC::NONE) {
    frame = std::make_unique<TAIL_TYPE>(hu,hv,hw,Wu,mu,Wv,mv,
                                        korder,p,pbc_dimension);
  }

  std::vector< OxsDemagV2Tensor::DemagTensor<OC_REAL8m> > tensor(sample_size);

  // Set up tensor inside direct evaluation region. Note: Single point
  // analytic computations used in the "near field" regime. This could
  // be changed to compute using the tensor 6-fold antiderivatives
  // across an Xp_DoubleDouble array sized to fit the near field volume
  // (accuracy), reduce to tensor values by applying 6-fold central
  // differences (speed), and then adding in the rest of the direct
  // evaluation points using asymptotics (speed and accuracy). Maybe the
  // holding area should all be double-doubles?  (Check for speed.)
  //
  // TODO: Modify point conversion code (tensor_calc.Compute)
  //       so that analytic and asymptotic are (a) combined
  //       sensibly, and (b) compute full tensor rather than
  //       individual components so that R and R^m computations
  //       can be reused. Also maybe (c) report result as
  //       double-double to help control rounding errors in
  //       double-computed far field accumulation.

#if 1 // Parallel version
  std::cerr << "h=(" << hu << "," << hv << "," << hw << ")"
            << " N=(" << Nu << "," << Nv << ")"
            << " W=(" << Wu << "," << Wv << ")"
            << " m=(" << mu << "," << mv << ")"
            << std::endl;
  auto Nchunk = [&tensor,&tensor_calc,&frame,
                 hu,hv,hw,Nu,Nv,Wu,Wv,pbc_type,mu,mv]
    (OC_INT8m offset_start,OC_INT8m offset_end) {
    for(OC_INT8m offset=offset_start; offset<offset_end; ++offset) {
      const OC_INT8m k = offset/(Nv*Nu);
      const OC_INT8m j = (offset - k*Nv*Nu)/Nu;
      const OC_INT8m i = offset - k*Nv*Nu - j*Nu;
      const OC_REAL8m rw = k*hw;
      const OC_REAL8m rv = (2*j<Nv ? j*hv : (j-Nv)*hv); // Center image
      const OC_REAL8m ru = (2*i<Nu ? i*hu : (i-Nu)*hu); // Center image
      OxsDemagV2Tensor::DemagTensorXp wrk_tensor;

      // Direct sum
      for(OC_INT8m jv = -mv; jv <= mv ; ++jv) { // v-axis
        const OC_REAL8m rvoff = rv + jv*Wv;
        for(OC_INT8m iu = -mu; iu <= mu ; ++iu) { // u-axis
          wrk_tensor += tensor_calc.Compute(ru + iu * Wu,rvoff,rw);
        }
      }

      // Include periodic frame tail adjustment (all four sides)
      if(pbc_type != PBC::NONE) {
        wrk_tensor += OxsDemagV2Tensor::DemagTensorXp
          (frame->Txx(ru,rv,rw),frame->Txy(ru,rv,rw),frame->Txz(ru,rv,rw),
           frame->Tyy(ru,rv,rw),frame->Tyz(ru,rv,rw),frame->Tzz(ru,rv,rw));
      }

      // Copy complete result into tensor[]
      wrk_tensor.Nxx.DownConvert(tensor[offset].Nxx);
      wrk_tensor.Nxy.DownConvert(tensor[offset].Nxy);
      wrk_tensor.Nxz.DownConvert(tensor[offset].Nxz);
      wrk_tensor.Nyy.DownConvert(tensor[offset].Nyy);
      wrk_tensor.Nyz.DownConvert(tensor[offset].Nyz);
      wrk_tensor.Nzz.DownConvert(tensor[offset].Nzz);
    }
  };

  OC_INT8m job_chunk_size = -1; // Default is auto size
  if(job_chunk_size < 1) {
    // Auto size chunks relative to the thread limit.
    // NB: If job_chunk_size is too small then a
    //
    //    EXCEPTION: Resource temporarily unavailable
    //
    // error is thrown.
    constexpr int tasks_per_processor = 16; // Arbitrary?!
#if 0
    job_chunk_size
      = sample_size/(tasks_per_processor*OxsDemagV2Tensor::NumberOfProcessors());
#else
    job_chunk_size = sample_size/(tasks_per_processor*Oc_GetMaxThreadCount());
#endif
    if(job_chunk_size < 4) {
      job_chunk_size = 4;  // Fallback
    }
  }

  const OC_INT8m CHUNK_REQUEST = job_chunk_size; // Arbitrary!?
  /// This should be big enough that the overhead from context switching
  /// is small relative to the computation time, but not so big that job
  /// balancing is hindered.
  OC_INT8m chunk_size,remainder,piece_count;
  OxsDemagV2Tensor::JobChunkSize(sample_size,CHUNK_REQUEST,
                         chunk_size,remainder,piece_count);
  std::vector< std::future<void> > bits;
  {
    OC_INT8m offset=0;
    while(offset<remainder*(chunk_size+1)) {
      OC_INT8m offset_start = offset;
      OC_INT8m offset_end = (offset += (chunk_size+1));
      bits.push_back(std::async(std::launch::async,
                                Nchunk,offset_start,offset_end));
    }
    while(offset<sample_size) {
      OC_INT8m offset_start = offset;
      OC_INT8m offset_end = (offset += chunk_size);
      bits.push_back(std::async(std::launch::async,
                                Nchunk,offset_start,offset_end));
    }
    assert(offset == sample_size);
    if(offset != sample_size) {
      std::string errmsg = "Programming error: Parallel decomposition"
        " piece size mismatch; offset " + std::to_string(offset)
        + " != sample_size " + std::to_string(sample_size);
      throw(errmsg);
    }
  }
  for(auto& onebit : bits) onebit.get(); // Sync

#else // Serial version
  for(OC_INT8m k=0 ; k<Nw ; ++k) {
    const OC_REAL8m rw = k*hw;
    for(OC_INT8m j=0 ; j<Nv ; ++j) {
      const OC_REAL8m rv = (2*j<Nv ? j*hv : (j-Nv)*hv); // Center image
      for(OC_INT8m i=0 ; i<Nu ; ++i) {
        const OC_INT8m offset = (k*Nv+j)*Nu+i; // Offset into tensor array
        const OC_REAL8m ru = (2*i<Nu ? i*hu : (i-Nu)*hu); // Center image
        // Loop through 2D periodic images across direct evaluation region
        OxsDemagV2Tensor::DemagTensorXp wrk_tensor;
        for(OC_INT8m jv = -mv; jv <= mv ; ++jv) { // v-axis
          const OC_REAL8m rvoff = rv + jv*Wv;
          for(OC_INT8m iu = -mu; iu <= mu ; ++iu) { // u-axis
            wrk_tensor += tensor_calc.Compute(ru + iu * Wu,rvoff,rw);
          }
        }
        // End periodic image sweep

        // Include periodic frame tail adjustment (all four sides)
        if(pbc_type != PBC::NONE) {
          wrk_tensor += OxsDemagV2Tensor::DemagTensorXp
            (frame->Txx(ru,rv,rw),frame->Txy(ru,rv,rw),frame->Txz(ru,rv,rw),
             frame->Tyy(ru,rv,rw),frame->Tyz(ru,rv,rw),frame->Tzz(ru,rv,rw));
        }

        // Copy complete result into tensor[]
        wrk_tensor.Nxx.DownConvert(tensor[offset].Nxx);
        wrk_tensor.Nxy.DownConvert(tensor[offset].Nxy);
        wrk_tensor.Nxz.DownConvert(tensor[offset].Nxz);
        wrk_tensor.Nyy.DownConvert(tensor[offset].Nyy);
        wrk_tensor.Nyz.DownConvert(tensor[offset].Nyz);
        wrk_tensor.Nzz.DownConvert(tensor[offset].Nzz);
      }
    }
  }
#endif // Parallel vs serial versions

  // Apply rotation if periodic plane is not xy.
  //
  // Rather than doing the rotation in place, create a separate tensor
  // array to hold the results. This is less prone to error, and will
  // probably be the way it is done in the Oxs_Demag computation as the
  // results need to go into a larger zero-padded array for FFT-ing
  // anyway.
  std::vector< OxsDemagV2Tensor::DemagTensor<OC_REAL8m> > scratch_tensor;
  const std::vector< OxsDemagV2Tensor::DemagTensor<OC_REAL8m> >* output_tensor;
  OC_INT8m Nx=0, Ny=0, Nz=0;
  if(pbc_type == PBC::NONE
     || pbc_type == PBC::X
     || pbc_type == PBC::XY) {
    Nx = Nu; Ny = Nv; Nz = Nw;
    output_tensor = &tensor;
  } else {
    scratch_tensor.reserve(sample_size);
    if(pbc_type == PBC::Z
       || pbc_type == PBC::XZ) {
      // u -> z, v -> x, w -> y
      Nz = Nu; Nx = Nv; Ny = Nw;
      for(OC_INT8m k=0;k<Nz;++k) { // Process in output order
        for(OC_INT8m j=0;j<Ny;++j) {
          for(OC_INT8m i=0;i<Nx;++i) {
            // Convert output position to input position
            const OC_INT8m uvwoffset = (j*Nv+i)*Nu+k;
            assert(uvwoffset<sample_size);
            OxsDemagV2Tensor::DemagTensor<OC_REAL8m>& ref = tensor[uvwoffset];
            scratch_tensor.push_back(OxsDemagV2Tensor::DemagTensor<OC_REAL8m>
                                     (ref.Nyy,ref.Nyz,ref.Nxy,
                                      ref.Nzz,ref.Nxz,ref.Nxx));
          }
        }
      }
    } else if(pbc_type == PBC::Y
              || pbc_type == PBC::YZ) {
      // u -> y, v -> z, w -> x
      Ny = Nu; Nz = Nv; Nx = Nw;
      for(OC_INT8m k=0;k<Nz;++k) { // Process in output order
        for(OC_INT8m j=0;j<Ny;++j) {
          for(OC_INT8m i=0;i<Nx;++i) {
            // Convert output position to input position
            const OC_INT8m uvwoffset = (i*Nv+k)*Nu+j;
            assert(uvwoffset<sample_size);
            OxsDemagV2Tensor::DemagTensor<OC_REAL8m>& ref = tensor[uvwoffset];
            scratch_tensor.push_back(OxsDemagV2Tensor::DemagTensor<OC_REAL8m>
                                     (ref.Nzz,ref.Nxz,ref.Nyz,
                                      ref.Nxx,ref.Nxy,ref.Nyy));
          }
        }
      }
    } else {
      throw(std::string("Coding error."));
    }
    output_tensor = &scratch_tensor;
  }

  // Copy results from output_tensor to export Atensor
  std::vector< OxsDemagV2Tensor::DemagTensor<OC_REAL8m> >::const_iterator
    output_it = output_tensor->cbegin();
  for(OC_INDEX k=0;k<rdimz;++k) {
    for(OC_INDEX j=0;j<rdimy;++j) {
      for(OC_INDEX i=0;i<rdimx;++i) {
        if(output_it == output_tensor->cend()) {
          throw(std::string("Coding error."));
        }
        Oxs_DemagTensor::A_coefs
          tmp(output_it->Nxx,output_it->Nxy,output_it->Nxz,
                             output_it->Nyy,output_it->Nyz,
                                            output_it->Nzz);
        Atensor(i,j,k) = tmp;
        ++output_it;
      }
    }
  }
  assert(output_it == output_tensor->cend());

  // All done
  return;
}

// Oxs_Ext registration support
OXS_EXT_REGISTER(Oxs_DemagV2Tensor);
