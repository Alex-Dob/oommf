// From app/oxs:
// nvcc -std=c++14 ext/rkf-cuda.cu regression_tests/cuda/rkf-spin-test.cu -o /tmp/rkf-spin-test
// /tmp/rkf-spin-test
#include "../../ext/rkf-cuda-api.h"
#include <cuda_runtime.h>
#include <cstdio>

#define CHECK(expr) do { if(!(expr)) { \
  std::fprintf(stderr,"Failed at line %d: %s\n",__LINE__,#expr); return 1; \
} } while(false)

int main()
{
  int devices = 0;
  const auto status = cudaGetDeviceCount(&devices);
  if(status!=cudaSuccess || devices==0) {
    std::fprintf(stderr,"No CUDA device available (%s)\n",cudaGetErrorString(status));
    return 77;
  }
  std::unique_ptr<Oxs_CudaRkfWorkspace,decltype(&Oxs_CudaRkfDestroy)>
    work(Oxs_CudaRkfCreate(1),Oxs_CudaRkfDestroy);
  auto* w = work.get();
  CHECK(w);
  const double x[] = {1,0,0}, y[] = {0,1,0}, zero[] = {0,0,0};
  CHECK(Oxs_CudaRkfStart(w,Oxs_CudaRkfInput::Host,x,zero));
  const auto* first = Oxs_CudaRkfAdvance(w,0,nullptr,true,0,{},{});
  CHECK(first && Oxs_CudaRkfSetMaterial(w,zero,zero,zero));
  for(unsigned stage=1;stage<6;++stage) {
    CHECK(Oxs_CudaRkfAdvance(w,stage,nullptr,true,0,{},{})==first);
  }
  CHECK(Oxs_CudaRkfFinish(w,nullptr,nullptr,true,1,1,{},{},0));
  Oxs_CudaRkfDiagnostics summary;
  CHECK(Oxs_CudaRkfDownloadDiagnostics(w,summary));
  auto saved = Oxs_CudaRkfRetainSpin(w);

  // Check that the input survives rotation before replacing it with y.
  CHECK(Oxs_CudaRkfStart(w,Oxs_CudaRkfInput::Endpoint,nullptr,nullptr));
  CHECK(Oxs_CudaRkfAdvance(w,0,nullptr,true,0,{},{})!=first);
  double input[3], span[2];
  CHECK(Oxs_CudaRkfDownloadSpin(w,input,span));
  CHECK(input[0]==1 && input[1]==0 && input[2]==0);
  CHECK(Oxs_CudaRkfStart(w,Oxs_CudaRkfInput::Host,y,zero));
  const auto* second = Oxs_CudaRkfAdvance(w,0,nullptr,true,0,{},{});
  CHECK(second && second!=first);
  CHECK(Oxs_CudaRkfStart(w,Oxs_CudaRkfInput::Retry,nullptr,nullptr));
  CHECK(Oxs_CudaRkfAdvance(w,0,nullptr,true,0,{},{})==second);
  CHECK(cudaDeviceSynchronize()==cudaSuccess);
  auto current = Oxs_CudaRkfRetainSpin(w);
  unsigned long long retained, downloaded;
  Oxs_CudaRkfSpinCounts(w,retained,downloaded);
  CHECK(retained==2 && downloaded==0);
  double output[3];
  CHECK(Oxs_CudaRkfDownloadAcceptedSpin(*current,output));
  CHECK(output[0]==0 && output[1]==1 && output[2]==0);
  Oxs_CudaRkfSpinCounts(w,retained,downloaded);
  CHECK(downloaded==1);
  current.reset();
  CHECK(Oxs_CudaRkfStart(w,Oxs_CudaRkfInput::Host,y,zero));
  CHECK(Oxs_CudaRkfAdvance(w,0,nullptr,true,0,{},{})==second);
  work.reset();
  CHECK(Oxs_CudaRkfDownloadAcceptedSpin(*saved,output));
  CHECK(output[0]==1 && output[1]==0 && output[2]==0);
  return 0;
}
