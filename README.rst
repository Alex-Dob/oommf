===============================================
Object Oriented MicroMagnetic Framework (OOMMF)
===============================================

+---------------------------------------------------------+-----------------------------------+
|Description                                              | Badge                             |
+=========================================================+===================================+
|Build (this repo) on 'latest Ubuntu' (Github workflow)   | |on-ubuntu-latest|                |
+---------------------------------------------------------+-----------------------------------+
|Build (this repo) on Ubuntu 22.04 in Docker container    | |on-ubuntu-in-docker|             |
+---------------------------------------------------------+-----------------------------------+
|Build (this repo) on OSX (Github workflow)               | |badge-osx|                       |
+---------------------------------------------------------+-----------------------------------+
|Release on conda-forge                                   | |Anaconda-Server Badge|           |
+---------------------------------------------------------+-----------------------------------+
|oommf/oommf Docker image on Dockerhub                    | |oommf-oommf-docker-image|        |
+---------------------------------------------------------+-----------------------------------+
|License                                                  | |License Badge|                   |
+---------------------------------------------------------+-----------------------------------+

.. sectnum::

.. contents:: 

OOMMF Git repository
====================


About
-----

This is a repository of the
`OOMMF <https://math.nist.gov/oommf/oommf.html>`__ software. It holds
the OOMMF source files as distributed by
`NIST <https://www.nist.gov/>`__ available
`here <https://math.nist.gov/oommf/software.html>`__ in the
`oommf <oommf>`__ subdirectory of this repository.

The intention is to

1. provide the OOMMF distribution files in a git repository for those who prefer to pull them via git

2. include additional user-contributed OOMMF extensions, which have not made it
   into the official distribution from NIST into this git repository. Those can
   be seen from the `Makefile-update-oommf <Makefile-update-oommf>`__. See also
   `Extensions <#Extensions>`__ below.

Compilation of OOMMF (for example by running ``make build``) is expected to work
on Linux and OS X.

Version
-------

The current version of OOMMF code in this repository is the beta
release of OOMMF 2.0 (``20b0-1 20220930 b0``).

You can check which version you have, by inspecting the content of the
`oommf-version <oommf-version>`__ file.

The history of all OOMMF versions hosted in this directory is provided
in `versionlog.txt <versionlog.txt>`__.

Clone and build OOMMF from source
---------------------------------

If you want to build OOMMF from source, clone the repository:

::

   git clone https://github.com/fangohr/oommf.git

and build it

::

   cd oommf
   make build

Smoke test
----------

As a quick test of the compilation, you can compute standard problems 3
and 4 as a test of your build by running:

::

   make test-all

CUDA demagnetizing field on Linux
---------------------------------

Build CUDA into the Oxs executable from the repository root. The CUDA 12.4
toolkit must include cuFFT and use a supported Linux host compiler.

::

   make cuda-demag CUDA_HOME=/usr/local/cuda-12.4

Set ``CUDA_LIBDIR`` if the toolkit libraries live outside
``$CUDA_HOME/lib64``. Set ``CUDA_ARCH`` to target a specific architecture,
for example ``sm_86``.
Use the same target for incremental CUDA builds. The ordinary ``make build``
target builds CPU-only Oxs.

Select the CUDA backend in the existing demag block in your MIF file.

::

   Specify Oxs_Demag {
      backend cuda
   }

The default is ``backend cpu``. With CUDA selected, Oxs builds the demag
tensor on the CPU and reuses it on the GPU for double-precision FFTs and
spectral convolution. The field returns to the CPU for the energy and
torque calculation. Running the CUDA build requires the NVIDIA toolkit
runtime libraries. Selecting ``backend cuda`` also requires a compatible
driver and GPU.

Run ``make test-cuda-demag`` to compare field and energy-density outputs
with the CPU backend for a 3D mesh, a periodic film, and a mesh with a
singleton x dimension.

Run ``make benchmark-cuda-demag`` on a GPU node to measure acceleration.
The benchmark reports CPU and CUDA wall time in milliseconds per demag
call and the CPU/CUDA ratio. It skips the first three calls per run,
including tensor construction and CUDA plan setup. Timed calls include
transfers and CPU-side energy and torque calculations. The benchmark
reports the median of the run means and counts the timed calls.

Set the CPU thread count to match the resources allocated to your job.
You can also choose the mesh sizes and number of runs.

::

   python3 oommf/app/oxs/regression_tests/cuda/benchmark-demag.py \
       --threads 8 --sizes 128x128x1 256x256x1 64x64x32 --repeats 5

To measure end-to-end acceleration, run ``make benchmark-cuda-stdprob4``
on the GPU node. It runs the bundled muMAG problem 4b on its standard
200 × 50 × 1 mesh until the relaxation criterion is reached. The elapsed
time includes startup, tensor and plan setup, integration and final output.
The test fails if either run does not converge or if the final spins,
mean magnetization, energies or simulated time differ beyond the
printed tolerances. Both ODT tables, spin fields and logs are retained
in the printed results directory.

Use the script directly to select the CPU thread count for your job.

::

   python3 oommf/app/oxs/regression_tests/cuda/benchmark-stdprob4.py --threads 8

Add ``--profile`` to measure where time goes in the same model.

::

   python3 oommf/app/oxs/regression_tests/cuda/benchmark-stdprob4.py \
       --threads 32 --profile

The profile reports total demag time after three warm-up calls and the
remaining simulation time, including startup, warm-up, other energy terms
and integration. The CUDA profile shows host packing, the CUDA call with
waits, and host energy and torque calculations. CUDA events break down
the CUDA call into transfers, padding, cuFFT, spectral multiplication
and cropping. The event intervals are nested inside the CUDA call's host
wall time and can include scheduling gaps.

The same report measures Runge–Kutta step attempts (including retries),
their time excluding energy evaluations, and the total time spent in
energy evaluations. The exchange kernel is measured in worker-seconds
summed across participating threads. That number overlaps the energy
evaluation timing and cannot be added to the wall time.

The energy wall times distinguish term setup, non-chunk terms such as
demag, and the chunk phase. The chunk phase separates worker setup,
parallel work and joining, and final reduction and output handling.
The parallel interval covers all participating local energy terms,
including exchange, plus the chunk-loop torque work.

To compare the standard host buffer with a reusable page-locked CUDA
host buffer, run the same model in both modes:

::

   python3 oommf/app/oxs/regression_tests/cuda/benchmark-stdprob4.py \
       --threads 32 --cuda-buffer both

This compares both CUDA results against the CPU, then reports the
pageable/pinned speedup. Use runs without ``--profile`` for speedup and
runs with it to inspect the timing breakdown. The default buffer is
pageable. Select ``cuda_pinned 1`` in an ``Oxs_Demag`` block to opt in
when using ``backend cuda`` outside the benchmark.

To compare CPU thread counts for packing magnetization and computing
energy and torque around the CUDA call, hold the buffer type and the
simulation thread count fixed:

::

   python3 oommf/app/oxs/regression_tests/cuda/benchmark-stdprob4.py \
       --threads 32 --cuda-buffer pinned --cuda-host-threads 1 2 4 8

Each CUDA result is checked against the same CPU reference. Add
``--profile`` to inspect packing and postprocessing times. In an
``Oxs_Demag`` block, ``cuda_host_threads`` sets the maximum number
of threads for those two phases, including the calling thread. The
default is one. The CUDA calls stay on the calling thread.

Compare the two ways of preparing the CUDA FFT input with the same
buffer and thread count:

::

   python3 oommf/app/oxs/regression_tests/cuda/benchmark-stdprob4.py \
       --threads 32 --cuda-buffer pinned --cuda-pack both

GPU packing combines multiplication by saturation magnetization,
component layout and zero-padding in a single kernel. Each spin still
goes to the GPU at every evaluation. For pinned transfers the host copies
the interleaved spins into the pinned buffer. The GPU keeps the saturation
magnetization until the simulation supplies a different array. Select
``cuda_pack_on_gpu 1`` in an ``Oxs_Demag`` block to opt in. CPU packing
remains the default.

With GPU packing enabled, compare CPU and GPU calculation of demag
energy and torque:

::

   python3 oommf/app/oxs/regression_tests/cuda/benchmark-stdprob4.py \
       --threads 32 --cuda-buffer pinned --cuda-pack gpu --cuda-post both

GPU postprocessing downloads the requested outputs and block energy sums.
Oxs still combines energy terms on the CPU. Add ``--profile`` to see the GPU
output kernel, download and CPU postprocessing times. To check the final
demag field and energy density separately on the small regression meshes,
run:

::

   python3 oommf/app/oxs/regression_tests/cuda/compare-demag.py --gpu-post

Use ``cuda_pack_on_gpu 1`` and ``cuda_post_on_gpu 1`` in an
``Oxs_Demag`` block to select GPU postprocessing outside the benchmark.
CPU postprocessing remains the default.

On small meshes, the repeated vector passes in Runge–Kutta can benefit
from fewer threads. Compare limits for those passes while keeping the
simulation and energy-evaluation thread count fixed:

::

   python3 oommf/app/oxs/regression_tests/cuda/benchmark-stdprob4.py \
       --threads 32 --cuda-buffer pinned --cuda-pack gpu --cuda-post gpu \
       --rk-threads 0 2 4 8

Zero uses the original thread scheduling. Each positive limit below
the simulation thread count splits vector work into contiguous blocks
on that many existing Oxs threads. All variants are checked against
the CPU reference. Add ``--profile`` to see Runge–Kutta time excluding
energy evaluations, or ``--cpu-only`` to compare the limits on a CPU
build. Set ``vector_threads`` in an ``Oxs_RungeKuttaEvolve`` block to
apply a measured limit in another model.

``Oxs_UniformExchange`` also supports ``backend cuda`` for the
``6ngbr`` kernel with exchange stiffness ``A`` on rectangular meshes.
The CUDA implementation handles open and periodic boundaries and
skips cells with zero saturation magnetization. The default is
``backend cpu``. The experimental CUDA path transfers spins and
requested outputs separately from CUDA demag.

Compare both exchange backends in problem 4b with identical demag
and integrator settings:

::

   python3 oommf/app/oxs/regression_tests/cuda/benchmark-stdprob4.py \
       --threads 32 --cuda-buffer pinned --cuda-pack gpu --cuda-post gpu \
       --rk-threads 16 --exchange both

Add ``--profile`` to see CUDA exchange time within chunk setup and
the remaining CPU chunk work. Check the exchange field and energy
density on the small regression meshes with:

::

   python3 oommf/app/oxs/regression_tests/cuda/compare-demag.py --exchange

The FlexoMEEnergy model benchmark uses your original MIF as input.
Use an Oxs build that includes the ``FlexoMEEnergy`` extension:

::

   python3 oommf/app/oxs/regression_tests/cuda/benchmark-flexo.py \
       /path/to/flexo_test_4nm_E_5e6.mif --threads 32

It times CPU, CUDA with CPU exchange, and CUDA with CUDA exchange.
Copies of the input use a single final archive write and disable
checkpoints. Each CUDA run is compared against the CPU on final spins,
simulated time and the energy outputs, including flexomagnetoelectric
energy. The original MIF is left untouched.

For a shorter profile that isolates the choice of demag backend, keep
exchange on the CPU in both runs:

::

   python3 oommf/app/oxs/regression_tests/cuda/benchmark-flexo.py \
       /path/to/flexo_test_4nm_E_5e6.mif --threads 32 \
       --exchange cpu --time-ns 1.92 --profile

The report includes the physical demag mesh, the actual padded FFT grid
and the per-phase timings. Use the uninstrumented run to measure speedup.
With ``--time-ns``, both runs must reach the same physical time before
their final spins are compared. An iteration cap can end at different
physical times because Runge–Kutta chooses its time steps adaptively.

To isolate the CUDA implementation of ``FlexoMEEnergy``, hold demag
and exchange fixed and compare both flexo backends at the same time:

::

   python3 oommf/app/oxs/regression_tests/cuda/benchmark-flexo.py \
       /path/to/flexo_test_4nm_E_5e6.mif --threads 32 \
       --exchange cpu --flexo both --time-ns 1.92

``FlexoMEEnergy`` defaults to its CPU backend. Set ``backend cuda``
in its MIF block to opt in. The CUDA implementation uses the same
cell formulas and surface differences as the CPU implementation.
It caches the electric field and material arrays on the device and
returns the requested energy, field and torque outputs. Polarization
is evaluated on demand for the requested state. Use ``--profile`` to
see CUDA flexo time inside energy worker setup.

Compare separate and shared spin uploads for CUDA demag and CUDA flexo:

::

   python3 oommf/app/oxs/regression_tests/cuda/benchmark-flexo.py \
       /path/to/flexo_test_4nm_E_5e6.mif --threads 32 \
       --exchange cpu --flexo cuda --share-spins both --time-ns 1.92

The shared run reports how many flexo uploads were avoided. Set
``cuda_share_spins 1`` in both demag and flexo MIF blocks to opt in.
Demag must use CUDA packing and CUDA postprocessing so its device
input stays intact. Flexo uses its own upload when no compatible
spin buffer is available for the current energy evaluation.

To measure the incremental benefit of sharing the same spin upload with
CUDA six-neighbor exchange, keep sharing enabled for flexo:

::

   python3 oommf/app/oxs/regression_tests/cuda/benchmark-flexo.py \
       /path/to/flexo_test_4nm_E_5e6.mif --threads 32 \
       --exchange cuda --flexo cuda --share-spins on \
       --share-exchange both --time-ns 1.92

The shared exchange run reports its own avoided uploads. In a MIF file,
enable it with ``cuda_share_spins 1`` in the CUDA ``Oxs_UniformExchange``
block and the same option in CUDA demag.

Compare separate output downloads with GPU accumulation while all three
CUDA terms share spins:

::

   python3 oommf/app/oxs/regression_tests/cuda/benchmark-flexo.py \
       /path/to/flexo_test_4nm_E_5e6.mif --threads 32 \
       --exchange cuda --flexo cuda --share-spins on \
       --share-exchange on --sum-outputs both --time-ns 1.92

The combined mode adds the exchange and flexo arrays directly into the
demag device arrays and downloads the sum once per energy evaluation.
Each term still returns its own block energy sums and diagnostics.
Requests for individual fields or energy densities use the separate
path. In a MIF file, add ``cuda_sum_outputs 1`` to CUDA demag when spin
sharing is active. The combined download occurs inside chunk setup
in ``--profile`` output.

To compare direct upload from the Oxs spin array with the default pinned
staging copy, keep GPU output summation enabled::

   python3 oommf/app/oxs/regression_tests/cuda/benchmark-flexo.py \
       /path/to/flexo_test_4nm_E_5e6.mif --threads 32 \
       --exchange cuda --flexo cuda --share-spins on --share-exchange on \
       --sum-outputs on --direct-spin-upload both --time-ns 1.92

Direct upload skips the explicit host copy into the pinned buffer.
CUDA may stage the pageable source internally. Downloads still use
the pinned buffer. In a MIF file, enable this mode with
``cuda_direct_spin_upload 1`` in CUDA demag with ``cuda_pack_on_gpu 1``.

Compare pageable direct upload with CUDA registration of the existing Oxs
spin arrays::

   python3 oommf/app/oxs/regression_tests/cuda/benchmark-flexo.py \
       /path/to/flexo_test_4nm_E_5e6.mif --threads 32 \
       --exchange cuda --flexo cuda --share-spins on --share-exchange on \
       --sum-outputs on --direct-spin-upload compare-registered \
       --registered-spin-mib 64 --time-ns 1.92

The benchmark reports the fraction of uploads using registered pages.
In a MIF file, ``cuda_registered_spin_mib`` enables registration and sets
the spin page budget in MiB. It requires ``cuda_direct_spin_upload 1``.
If a block cannot be registered, uploads from it still use the existing
direct copy. The budget covers registered spin pages, including any
retained in the mesh pool. The pinned output buffer is separate.

Compare interleaving the combined field and torque on the CPU or GPU::

   python3 oommf/app/oxs/regression_tests/cuda/benchmark-flexo.py \
       /path/to/flexo_test_4nm_E_5e6.mif --threads 32 \
       --exchange cuda --flexo cuda --share-spins on --share-exchange on \
       --sum-outputs on --direct-spin-upload registered \
       --pack-sum-outputs both --time-ns 1.92

In a MIF file, set ``cuda_pack_sum_outputs 1`` in CUDA demag with
``cuda_sum_outputs 1``. Packing reuses the FFT workspace when it can
hold the combined output. With ``--profile``, the combined download
timer includes optional GPU packing and reports how often it ran.

Compare downloading cell energy density at every RKF54 evaluation with
omitting it at the five intermediate stages that only consume torque::

   python3 oommf/app/oxs/regression_tests/cuda/benchmark-flexo.py \
       /path/to/flexo_test_4nm_E_5e6.mif --threads 32 \
       --exchange cuda --flexo cuda --share-spins on --share-exchange on \
       --sum-outputs on --direct-spin-upload registered \
       --skip-rkf-stage-energy both --time-ns 1.92

Set ``skip_rkf_stage_energy_density 1`` in ``Oxs_RungeKuttaEvolve`` to
enable this mode for ``rkf54``, ``rkf54m`` and ``rkf54s``. The candidate
endpoint still requests cell energy density for step acceptance.
Intermediate evaluations still compute scalar energies and honor output
and derived-data requests. With ``--profile``, compare the combined CUDA
output volume between the two runs.

Add ``--merge-partials both`` with ``--sum-outputs on`` to compare separate
downloads of the demag, exchange and flexo diagnostics with one combined
download. The MIF option is ``cuda_merge_partials 1`` in CUDA demag.
With ``--profile``, the benchmark reports how many separate downloads
were eliminated. The combined buffer accommodates demag plus one
exchange and one flexo term. Contributions that exceed its capacity
retain their own diagnostic downloads.

An experimental resident RKF54 path keeps the five intermediate torque
evaluations and spin updates on CUDA. It supports the RKF54 variants with
standard LLG damping, merged CUDA demag output and share-enabled CUDA energy
terms, with optional uniform fixed field and uniform K1 anisotropy,
without fixed spins or intermediate field attachments::

   python3 oommf/app/oxs/regression_tests/cuda/benchmark-flexo.py \
       /path/to/flexo_test_4nm_E_5e6.mif --threads 32 \
       --exchange cuda --flexo cuda --share-spins on --share-exchange on \
       --sum-outputs on --merge-partials on --direct-spin-upload registered \
       --skip-rkf-stage-energy on --cuda-rkf-stages both --time-ns 1.92

In a MIF file use ``cuda_rkf_stages 1`` in ``Oxs_RungeKuttaEvolve``. When
the endpoint torque is available from the combined CUDA terms, CUDA
computes the final LLG derivative, the maximum embedded RKF error, and the
derivative and magnetization diagnostics. The next attempt reuses the
device copy of the initial state on rejection, or the previous endpoint
spins and derivative on acceptance. If the torque is unavailable, the
endpoint derivative and diagnostics use the CPU path.

The accepted and candidate energy density arrays stay on the GPU
when the combined CUDA output supplies the endpoint density. CUDA reduces
their difference, variance estimate, and accepted energy and sends the
three scalars to the host for the existing step-size and acceptance logic.
The density is still downloaded when an output requests it. For ordinary
resident steps, the combined endpoint download contains only individual
term diagnostics. The derivative is downloaded on request and the total
torque is computed on demand for the ``mxH`` output. For resident steps
without cell-output requests, CUDA also evaluates the static energy terms,
normalization bounds and maximum spin displacement before the host makes
its acceptance decision. Accepted spins are downloaded before the driver
receives the state. Rejected candidates stay on the GPU. Use ``--nsys``
to inspect work and transfers across attempts.

Add ``--nsys`` to record each CUDA variant with NVIDIA Nsight Systems.
The ``nsys`` executable must be on ``PATH``. Reports are saved as
``nsys.nsys-rep`` in the corresponding run directories. Correctness checks
still run, and the benchmark omits speedup ratios during tracing.
For a command-line summary, run ``nsys stats path/to/nsys.nsys-rep``.
The ``--profile`` flag can be used separately for Oxs phase timings.

Extensions
----------

A number of OOMMF extensions are included:

We provide Dzyaloshinskii-Moriya interaction extensions for three
different crystallographic classes:

1. Cnv - interfacial DMI
   (`repository <https://github.com/joommf/oommf-extension-dmi-cnv>`__),
2. T(O) - bulk DMI
   (`repository <https://github.com/joommf/oommf-extension-dmi-t>`__),
3. D2d - antiskyrmion DMI
   (`repository <https://github.com/joommf/oommf-extension-dmi-d2d>`__)
4. a generalised DMI extension supporting multiple crystallographic classes
   (`repository <https://github.com/Micromagnetics-Chile/oommf_dmi_extensions>`__)

and

4. the OOMMF Magnetoelastic Extension Module
   (`repository <https://github.com/yuyahagi/oommf-mel>`__) from Yu Yahagi.

and

5. a generalised Zhang-Li extension supporting current in arbitrary direction
   (``Anv_SpinTEvolve_3d``, `repository
   <https://github.com/oommf-extensions/anv-spintevolve-3d>`__, starting with
   `this commit
   <https://github.com/fangohr/oommf/pull/51/commits/990ecd9d09ec6d57c08eb4dd7a2dec18de3bfcaa>`__
   on 2023-07-14)

Docker
------

In the `docker <docker/>`__ directory we provide
`Dockerfile <docker/Dockerfile>`__ and `Makefile <docker/Makefile>`__
for building and running Docker images containg OOMMF. In addition, we
also provide pre-built images at DockerHub under the
`oommf/oommf <https://hub.docker.com/r/oommf/oommf/>`__
repository (`available container images <https://hub.docker.com/r/oommf/oommf/tags>`__).
More information about Docker as well as on how to install
it on your system can be found `here <https://www.docker.com/>`__. This
Docker image is also used by
`Ubermag <https://ubermag.github.io/installation.html#how-does-ubermag-find-oommf>`__.

Getting the Docker image
~~~~~~~~~~~~~~~~~~~~~~~~

If you want to build an image yourself, navigate to the `docker <docker>`__
directory and run

::

   make build

This command builds the image under the ``oommf/oommf:latest`` name.
Otherwise, you can obtain the most recent image by pulling it from
DockerHub
`oommf/oommf <https://hub.docker.com/r/oommf/oommf/>`__
repository

::

   docker pull oommf/oommf

Using the Docker container
~~~~~~~~~~~~~~~~~~~~~~~~~~

To run a container, navigate to `docker <docker>`__ directory and run

::

   make run

Or you can type the full command yourself:

::

   docker run --rm -ti -v `pwd`:/io oommf/oommf:latest 

Once inside the container, the ``oommf.tcl`` file is in
``/usr/local/oommf/oommf/oommf.tcl``. For convenience, we provide a
shell script ``oommf`` in the search path (in ``/usr/local/bin``). This
can be used, for example:

::

   oommfuser@715477218aac:/io# oommf +version
   <7> oommf.tcl 2.0a1  info:
   oommf.tcl 2.0a1

You can also add ``oommf`` commands to the command line from the host, for
example:

::

   docker run --rm -ti -v `pwd`:/io oommf/oommf:latest oommf +version
   <7> oommf.tcl 2.0a1  info:
   oommf.tcl 2.0a1

How can I exchange files between the host and the container?

- The current working directory in the host is shared with the ``/io`` directory in the container.
- This can be used to exchange ``mif`` files and data files with the container environment. For example:

  - create the ``mif`` file on the host
  - then run docker to tell OOMMF to process the ``mif`` file and create data files in the process
  - then analyse data files on the host.


Environment variables in the image 
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

During the build process of the container, we also set an environment variable
``OOMMFTCL`` to point to the ``/usr/local/oommf/oommf/oommf.tcl`` file. This is
used by Ubermag, for example, to find the ``oommf.tcl`` file.

There is also the ``OOMMF_ROOT`` variable which points to the base
directory of the OOMMF sources (that’s currently
``/usr/local/oommf/oommf``). It can be used, for example, to execute an
OOMMF example:

::

   oommf boxsi +fg $OOMMF_ROOT/app/oxs/examples/stdprob3.mif -exitondone 1

No graphical user interface
~~~~~~~~~~~~~~~~~~~~~~~~~~~

Please note that OOMMF’s graphical user interface (GUI) in Docker
container cannot be used (without further work), but it can be used to
execute ``.mif`` files, through ``boxsi``, for example:

::

   root@715477218aac:/io# oommf boxsi

Conda
-----

We also made recipes for building `Conda <https://www.anaconda.com/>`__
OOMMF package and they are available
`here <https://github.com/conda-forge/oommf-feedstock>`__. Information
on how to install Conda on your system as well as how to use it can be
found `here <https://conda.io/docs/>`__. Installing ``oommf``
`package <https://anaconda.org/conda-forge/oommf>`__ using conda can be
done by running

::

   conda install -c conda-forge oommf

Support
-------

For support on OOMMF itself, please refer to OOMMF’s `web
page <https://math.nist.gov/oommf/oommf.html>`__. However, if you have
any difficulties or problems in using any of the features we provide in
this repository, you are welcome to raise an issue in our
`ubermag/help <https://github.com/ubermag/help>`__ repository.

License
-------

The License for the OOMMF code can be found `here <oommf/LICENSE>`__. If you use
any of the following extensions (which do not come with the OOMMF code from NIST
at the moment), please refer to the licenses in the corresponding repositories
(`Cnv <https://github.com/joommf/oommf-extension-dmi-cnv>`__, `T(O)
<https://github.com/joommf/oommf-extension-dmi-t>`__, `D2d
<https://github.com/joommf/oommf-extension-dmi-d2d>`__, and `magnetoelastic
<https://github.com/yuyahagi/oommf-mel>`__).

How to cite
-----------

- Information on how to cite the *usage of OOMMF* can be found
  `here <https://math.nist.gov/oommf/oommf_cites.html>`__.

- If you want to acknowledge the *packaging of OOMMF as a git repository, a
  Docker container, a conda-forge package or the use of Ubermag*, please cite
  this paper:

  M. Beg, M. Lang and H. Fangohr,
  *“Ubermag: Towards more effective micromagnetic workflows,”*
  in `IEEE Transactions on Magnetics, DOI: 10.1109/TMAG.2021.3078896
  <https://doi.org/10.1109/TMAG.2021.3078896>`__ (2021)
  
  BibTeX snippet::
  
      @article{beg2021,
        author = {Beg, Marijan and Lang, Martin and Fangohr, Hans},
        journal = {IEEE Transactions on Magnetics},
        title = {Ubermag: Towards more effective micromagnetic workflows},
        year = {2021},
        volume = {},
        number = {},
        pages = {1-1},
        doi = {10.1109/TMAG.2021.3078896}
      }

- If you use *any of the DMI extensions* in your research, please
  refer to the “How to cite” section in the corresponding repositories for
  the particular crystallographic class
  (`Cnv <https://github.com/joommf/oommf-extension-dmi-cnv>`__,
  `T(O) <https://github.com/joommf/oommf-extension-dmi-t>`__,
  `D2d <https://github.com/joommf/oommf-extension-dmi-d2d>`__, or
  `other <https://github.com/Micromagnetics-Chile/oommf_dmi_extensions>`__).



Acknowledgements
----------------

The repository which holds the OOMMF source code was developed as a part of
`OpenDreamKit <https://opendreamkit.org/>`__ – Horizon 2020 European Research
Infrastructure project (676541) and the `EPSRC Programme grant on Skyrmionics
(EP/N032128/1) <https://www.skyrmions.ac.uk/>`__. Further thanks go to the
`University of Southampton <https://www.soton.ac.uk>`__ and the `Max Planck
Institute for the Structure and Dynamics of Matter <https://mpsd.mpg.de>`__.

Information for Developers
==========================

This repository is providing a git repository of OOMMF source files and
additional extensions (see above for details).

Updating to new OOMMF releases, or including new extensions
-----------------------------------------------------------

If a new OOMMF release (from NIST) should be included here, one should
use the targets in the `Makefile-update-oommf <Makefile-update-oommf>`__
makefile (see comments in makefile). They will (in summary):

1. Using ``make -f Makefile-update-oommf fetch-oommf`` fetch new OOMMF sources from NIST.
   The Makefile will update the
   `versionlog.txt <versionlog.txt>`__ and `oommf-version <oommf-version>`__
   files so that these reflect the new version automatically.
2. Using ``make -f Makefile-update-oommf fetch-all-extensions`` fetch extensions.
   The script `clone-log-and-extract-src.py
   <clone-log-and-extract-src.py>`__ is used to copy the relevant files from
   each extension into the right place with the OOMMF directory structure
   (`oommf/app/oxs/local/ <oommf/app/oxs/local/>`__) into a dedicated
   subdirectory. The script will also add a ``NAME.log`` and ``NAME-HEAD.zip``
   file for each extensions with name ``NAME`` into the relevant subdirectory.
   These files contain additional information about the extension (to provide
   better provenance and reproducibility).

The `Makefile <Makefile-update-oommf>`__ will need manual updating (for example
new version number, ...) before being used in steps 1 and 2.

A recommendation is to:

- iterate through steps 1 and 2 until everything works automatically. You can
  use ``make -f Makefile-update-oommf clean`` to remove all downloaded and
  extracted files before starting over.
- then run ``make build`` to build the new OOMMF and ``make test-all`` to run
  standard problem 3 and 4 as a smoke test. Iterate 1 and 2 until the tests pass.

3. At that point, the modifications to ``Makefile-update-oommf`` should be
   committed to the repository (other modifications of scripts as well if any
   were necessary).

4. Remove all generated files (such as `*.o`) using
   ``make -f Makefile-update-oommf clean``,
   remove all modifications using ``git checkout .``, and
   repeat steps 1 and 2 (so that we only have those files in the directories
   that we like to commit to this repository as part of the new released).

Once this is done, one can

5. commit all of the retrieved (and newly created ``zip`` and ``log``) files to
   this repository

6. make a new release for this repository (for example using Github GUI)
 
7. if desired, push a new docker image to docker hub (see `docker/Makefile
   <docker/Makefile>`__). Note that the current `docker/Dockerfile
   <docker/Dockerfile>`__ uses the OOMMF version on the master branch of this
   repository: if a new OOMMF version is added through a pull request, this
   needs to be merged before the Dockerhub image is built.

8. if desired, update other packaging systems providing OOMMF, for example
   `conda-forge <https://github.com/conda-forge/oommf-feedstock>`__, and
   `spack <https://spack.io/>`__
   (`package.py <https://github.com/spack/spack/blob/develop/var/spack/repos/builtin/packages/oommf/package.py>`__)

This `README <README.rst>`__ will need updating (where specific version numbers are mentioned).

Even though steps 1 and 2 above only need to be exercised where there is a new
OOMMF-version (or new extensions to include), we have a 
`github workflow <.github/workflows/in-docker-repeat-oommf-update.yml>`__ to run
through the targets in this `Makefile-update-oommf <Makefile-update-oommf>`__
makefile periodically. 

Github workflows
----------------

-  Compile OOMMF on latest Ubuntu on Github’s systems:
   |on-ubuntu-latest|

-  Compile OOMMF on Ubuntu 22:04 (in Docker container): |on-ubuntu-in-docker|
   This uses the `Dockerfile <Dockerfile>`__ to define the environment, in which
   the compilation is then executed via the `Makefile <Makefile>`__.

-  Compile OOMMF on latest OSX on Github's systems: |badge-osx|

-  Replay OOMMF upgrade procedure (see above):
   |in-docker-repeat-oommf-update|
   
-  Building `Dockerhub image <https://hub.docker.com/u/oommf/oommf>`__ used by
   Ubermag: |ubermag-oommf-docker-image-status|

   This uses the `docker/Dockerfile <docker/Dockerfile>`__: compilation of OOMMF is carried out as
   part of the Dockerfile.

.. |Anaconda-Server Badge| image:: https://anaconda.org/conda-forge/oommf/badges/version.svg
   :target: https://anaconda.org/conda-forge/oommf
.. |License Badge| image:: https://img.shields.io/badge/License-OOMMF-blue.svg
   :target: oommf/LICENSE
.. |on-ubuntu-latest| image:: https://github.com/fangohr/oommf/actions/workflows/on-ubuntu-latest.yml/badge.svg
   :target: https://github.com/fangohr/oommf/actions/workflows/on-ubuntu-latest.yml
.. |on-ubuntu-in-docker| image:: https://github.com/fangohr/oommf/actions/workflows/on-ubuntu-in-docker.yml/badge.svg
   :target: https://github.com/fangohr/oommf/actions/workflows/on-ubuntu-in-docker.yml
.. |badge-osx| image:: https://github.com/fangohr/oommf/actions/workflows/on-osx-latest.yml/badge.svg
   :target: https://github.com/fangohr/oommf/actions/workflows/on-osx-latest.yml
.. |in-docker-repeat-oommf-update| image:: https://github.com/fangohr/oommf/actions/workflows/in-docker-repeat-oommf-update.yml/badge.svg
   :target: https://github.com/fangohr/oommf/actions/workflows/in-docker-repeat-oommf-update.yml
.. |oommf-oommf-docker-image| image:: https://img.shields.io/badge/Dockerhub-Image-blue.svg
   :target: https://hub.docker.com/r/oommf/oommf
.. |ubermag-oommf-docker-image-status| image:: https://github.com/fangohr/oommf/actions/workflows/ubermag-container.yml/badge.svg
   :target: https://github.com/fangohr/oommf/actions/workflows/ubermag-container.yml

Trace RKF step decisions (oxs_cuda_debug)
---------------------------------------

In a copy of the input MIF, add the following options inside the
existing ``Specify Oxs_RungeKuttaEvolve:evolve`` block::

   trace_rkf_steps 1
   trace_rkf_start 1.49e-7
   trace_rkf_stop 1.5e-7
   trace_rkf_cell 0

The example traces attempts overlapping 149--150 ns. Times are in
seconds. Omit the start or stop to leave that side of the window open.
The optional cell is a zero-based linear mesh index; omit it to skip
per-cell magnetization output. Choose a magnetic cell for this sample.

Build with ``make cuda-demag CUDA_HOME=/usr/local/cuda-12.4``. Run CPU,
CUDA host RKF and CUDA resident RKF separately so a failed final field
comparison does not prevent subsequent runs. For example, from the
repository root::

   benchmark=oommf/app/oxs/regression_tests/cuda/benchmark-flexo.py
   model=/path/to/flexo_trace.mif
   for resident in off on; do
     python3 "$benchmark" "$model" --threads 32 \
       --exchange cuda --flexo cuda --share-spins on --share-exchange on \
       --sum-outputs on --merge-partials on \
       --cuda-rkf-stages "$resident" --time-ns 150 --timeout 1000000
   done

Leave ``cuda_rkf_stages`` out of the input MIF when using this benchmark.
It inserts the option itself for the resident run. The trace is written
to stderr and is saved in each run directory's ``console.log``::

   grep '^OXS_RKF_' /path/to/benchmark-run/*/console.log

``OXS_RKF_STEP`` reports each accepted or rejected attempt, with proposed
and next timesteps, error estimates and tolerances, energy delta and
acceptance limit, and rejection flags. Iteration is the candidate's
iteration number; rejected attempts keep the same iteration number.
Skipped or unavailable measurements print as ``nan``.
Rates are in radians per second. ``OXS_RKF_HOST`` and ``OXS_RKF_CUDA``
report the endpoint derivative/error reduction and count cells with
nonfinite diagnostics. A ``nan`` placeholder in a step record is distinct
from a nonzero ``nonfinite_cells`` count. ``OXS_RKF_CELL`` shows the
sampled spin before and after each accepted step. CUDA source values
``upload``, ``retry`` and ``endpoint`` describe which initial spin and
derivative buffers were used.

Match the accepted states by physical time. Use iteration and attempt
numbers to follow retries within each run; adaptive runs can choose
different timesteps. The trace observes step decisions without modifying
the integrator or the Flexo field formulas. Use untraced runs for timing.

Compare CUDA changes one at a time
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Run the ordered comparison with the diagnostic MIF from the preceding
section (or the original MIF if step traces are unnecessary)::

   python3 oommf/app/oxs/regression_tests/cuda/benchmark-flexo.py \
     flexo_test_800x800_4nm_E_2e7_trace.mif \
     --diagnose --time-ns 150 --threads 32 --timeout 1000000

The CPU reference runs once. Every variant starts from the same input
and is checked at the requested physical time against the CPU and its
parent configuration. Do not pass backend or optimization flags along
with ``--diagnose``; the sequence sets them automatically. Each run
keeps its generated MIF, fields, observations and ``console.log``.
The ``diagnostic.tsv`` file records each verdict as soon as the comparison
finishes. A failed comparison or CUDA run does not stop the sequence.
The command exits nonzero if any run or comparison fails.

Steps 01--09 introduce GPU demag FFT, GPU packing, GPU demag
postprocessing, GPU exchange, GPU Flexo, sharing demag spins with
Flexo, sharing them with exchange, summed outputs, and merged partials.

Steps 10--14 add resident RKF cumulatively, via the MIF option
``cuda_rkf_debug_level`` used with ``cuda_rkf_stages 1``:

1. Intermediate spin updates and torques on GPU, with the endpoint
   torque, derivative, error reduction and acceptance energy on the host
   (energy terms still use their selected backends).
2. Resident endpoint spins for the endpoint energy terms, plus GPU
   derivative and error reduction.
3. GPU cellwise energy comparison for step acceptance.
4. Defer the candidate spin download until acceptance and omit the
   endpoint cell outputs when the device calculation supplies them.
5. Reuse GPU input buffers on retries and carry spins and derivatives
   across steps. This is the default resident RKF behavior.

Steps 15--18 start from step 09 and add omission of intermediate
energy arrays, direct upload, registered upload, and packing the combined
output. This group keeps the host RKF integrator so the transfer
optimizations can be measured. For a shorter run use
``--diagnose-through 09`` (energy terms only) or
``--diagnose-through 14`` (through full resident RKF).
Do a short check at ``--time-ns 1`` before the long comparison.
A failed transition shows which change affects the trajectory with the
chosen input and tolerances. It can also reflect accumulation of small
roundoff differences in a sensitive trajectory.
