# This Makefile is to build the OOMMF (and extensions)
# that are in this repository / the working directory
#
# To update the OOMMF sources or extensions, please
# use Makefile-update-oommf .
#


OOMMF_ROOT="oommf"
OOMMFTCL=$(OOMMF_ROOT)/oommf.tcl

#
# Compile OOMMF and extensions
#

build:
	cd $(OOMMF_ROOT) && ./oommf.tcl pimake distclean
	cd $(OOMMF_ROOT) && ./oommf.tcl pimake upgrade
	cd $(OOMMF_ROOT) && ./oommf.tcl pimake

# Run some examples as a smoke test

test-all:
	tclsh $(OOMMFTCL) boxsi +fg oommf/app/oxs/examples/stdprob3.mif -exitondone 1
	tclsh $(OOMMFTCL) boxsi +fg oommf/app/oxs/examples/stdprob4.mif -exitondone 1

# Optional Linux CUDA backend for Oxs_Demag
CUDA_HOME ?= /usr/local/cuda
NVCC ?= $(CUDA_HOME)/bin/nvcc
CUDA_LIBDIR ?= $(CUDA_HOME)/lib64
CUDA_ARCH ?= all-major
CUDA_DEMAG_LIBRARY ?= $(CURDIR)/oommf/liboommf_cuda_demag.so

.PHONY: cuda-demag test-cuda-demag
cuda-demag:
	"$(NVCC)" --std=c++14 -arch="$(CUDA_ARCH)" --shared -Xcompiler=-fPIC \
	    oommf/app/oxs/ext/demag-cuda.cu -L"$(CUDA_LIBDIR)" -lcufft \
	    -Xlinker -rpath -Xlinker "$(CUDA_LIBDIR)" -o "$(CUDA_DEMAG_LIBRARY)"

test-cuda-demag:
	OOMMF_DEMAG_CUDA_LIBRARY="$(abspath $(CUDA_DEMAG_LIBRARY))" \
	    python3 oommf/app/oxs/regression_tests/cuda/compare-demag.py

# Carry out the above steps in a container (for better reproducibility)
in-docker:
	docker build --file Dockerfile --no-cache -t dockertestimage .
	docker run -ti -d --name testcontainer dockertestimage
	docker exec testcontainer make build
	docker exec testcontainer make test-all
	docker stop testcontainer
	docker rm testcontainer

