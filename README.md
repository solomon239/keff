<p align="center">
  <img src="docs/images/logo.png" alt="KEFF logo" width="160">
</p>

<h1 align="center">KEFF</h1>

<p align="center"><strong>Monte Carlo radiation transport for neutrons, photons and charged particles</strong></p>

<p align="center">
  <a href="https://github.com/solomon239/keff/actions/workflows/linux.yml"><img src="https://github.com/solomon239/keff/actions/workflows/linux.yml/badge.svg" alt="Linux build and tests"></a>
  <a href="https://github.com/solomon239/keff/actions/workflows/windows.yml"><img src="https://github.com/solomon239/keff/actions/workflows/windows.yml/badge.svg" alt="Windows build"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/licence-MIT-blue.svg" alt="Licence: MIT"></a>
</p>

KEFF is a Monte Carlo radiation transport program for neutrons, photons and charged particles. Models are assembled in a graphical editor, simulations run in parallel on all processor cores, and results are examined in an integrated two- and three-dimensional viewer. No input files or scripts are required to define a model.

Official website and downloads: **[keff-official.web.app](https://keff-official.web.app)**

Read more about the KEFF software: **[https://doi.org/10.13140/RG.2.2.26712.53767](https://doi.org/10.13140/RG.2.2.26712.53767)**

![The KEFF results viewer: cutaway of the fission rate in a bare highly enriched uranium sphere](docs/images/cutaway.webp)

## Statement of need

Established Monte Carlo transport codes such as OpenMC, MCNP, Serpent, Geant4 and PHITS are controlled through text input files, scripts or programming interfaces. This approach is appropriate for production analysis but presents a considerable barrier to students, to instructors, and to researchers who wish to test a configuration quickly. A model must be written in a specialised syntax before the first result is obtained, and errors in that syntax are frequently reported in terms that do not identify the physical cause.

KEFF addresses this barrier. Geometry is built from a library of shapes by combination, subtraction, translation and rotation; materials are chosen from presets or defined by isotope or chemical formula; sources and recorded quantities are selected from lists. A model check reports problems in plain language before a run starts. The transport engine reads nuclear data in the OpenMC HDF5 format, so that any library converted for OpenMC can be used without modification.

The intended users are:

- students and instructors in nuclear engineering and radiation physics, for whom five guided tutorials are provided;
- researchers who require rapid exploratory calculations of criticality, shielding, dose and detector response before committing to a production model;
- developers of transport methods, who may inspect and modify a complete, tested implementation of continuous-energy neutron, photon and charged-particle transport in a single code base.

## Capabilities

| Area | Capability |
|---|---|
| Neutrons | Continuous-energy transport; thermal scattering S(α,β); delayed neutrons; resonance scattering (DBRC); unresolved resonance probability tables; multi-temperature data |
| Photons | Photoelectric effect with fluorescence, incoherent and coherent scattering, pair production, annihilation, thick-target bremsstrahlung |
| Charged particles | Condensed-history electrons and positrons; protons, alpha particles and heavy ions; screened-Rutherford single scattering for ions; proton and alpha-induced nuclear reactions on light targets |
| Run modes | Eigenvalue (criticality), fixed-source (steady state), transient with moving parts; quasi-static eigenvalue runs with a prescribed motion |
| Variance reduction | Survival biasing, Russian roulette, weight windows with an iterative generator, source biasing |
| Tallies | Mesh and region results by particle, energy group, reaction (MT number), current and ICRP 116 effective dose, with optional time bins |
| Decay | Radioactive decay chains evolved with CRAM; emission sources derived from decay data |
| Interface | Geometry editor, material editor, library manager, live convergence display, slice viewer, three-dimensional cutaway, tutorials, interactive model of an integral pressurised water reactor |

Details of the methods are given in [docs/methods.md](docs/methods.md).

## Geometry import

KEFF imports STEP (`.step`, `.stp`), IGES (`.iges`, `.igs`), OpenCASCADE BREP (`.brep`, `.brp`), STL, 3MF, Wavefront OBJ and glTF/GLB files through File > Import Geometry, Part or Assembly, by drag and drop, or by opening a file with KEFF. Each solid is represented as a body to which a material is assigned.

- STL, OBJ and BREP files do not specify a length unit, and KEFF requests one. For STL and OBJ files the orientation of the up axis is also requested.
- STEP, IGES and BREP surfaces are tessellated. The surface detail setting determines the balance between volume accuracy and computation time.
- Simulation requires each body to be watertight. The run check verifies this condition.
- The listed formats are supported for import only.

## Installation

### Pre-built installer (Windows 10 and 11, 64-bit; macOS 12 or later; 64-bit x86 Linux)

Installers are published on the [KEFF website](https://keff-official.web.app). On Linux, KEFF Gamma is an AppImage, `.deb` or `.rpm` package. On macOS they are disk images (`.dmg`) for Apple Silicon (arm64) and Intel (x86_64); they are built by `build_macos.sh`, normally through the workflow `.github/workflows/macos.yml` (see [docs/MACOS_BUILD.md](docs/MACOS_BUILD.md)). KEFF Alpha includes a nuclear data library; KEFF Gamma uses a library selected by the user. Instructions, including verification of the published SHA-256 checksum, are given in [docs/installation.md](docs/installation.md).

### Building from source (Windows, Linux and macOS)

Requirements: a C++20 compiler, CMake 3.21 or later, Qt 6.4 or later (Core, Gui, Widgets, OpenGLWidgets, Concurrent), the HDF5 C library, zlib, OpenCASCADE 7.5 or later and, optionally, OpenMP.

```bash
git clone https://github.com/solomon239/keff.git keff
cd keff
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/keff
```

On Ubuntu 24.04 the dependencies are installed with `bash tools/setup_linux.sh`. Full instructions for both platforms, including the Windows installer, are given in [docs/building.md](docs/building.md).

### Nuclear data

KEFF does not distribute cross-section data in this repository. A library in OpenMC HDF5 format, for example ENDF/B-VII.1 or ENDF/B-VIII.0, is selected under **Tools > Settings** or through the environment variable `OPENMC_CROSS_SECTIONS`. See [docs/nuclear-data.md](docs/nuclear-data.md).

## Example usage

1. Start KEFF and choose **File > Open Example > Godiva**, or open `examples/critical.kfs`.
2. On the **Check and Run** page press **Run Check** and then **Run Simulation**.
3. Open the **Results** page to read k-effective and its standard deviation, the batch convergence and the Shannon entropy of the fission source.

For the bare highly enriched uranium sphere of radius 8.7407 cm (benchmark HEU-MET-FAST-001, Godiva), KEFF with ENDF/B-VII.1 data gives k-effective = 0.99970 ± 0.00032 (4.4 million histories). The project files in [`examples/`](examples) correspond to the five tutorials and are described in [docs/examples.md](docs/examples.md). The complete workflow is documented in the [user guide](docs/user-guide.md).

A command-line program that runs a benchmark without the graphical interface is built together with the application:

```bash
./build/benchmark <library>/cross_sections.xml godiva 20000 220 40
```

## Tests

The test suite is run with CTest:

```bash
ctest --test-dir build --output-on-failure
```

Tests that require a nuclear data library are enabled when the environment variable `KEFF_TEST_DATA` names the library folder. The required files are downloaded by `tools/fetch_test_data.sh`. The organisation of the suite, the reference comparisons with OpenMC and Geant4 and the known limitations are described in [docs/testing.md](docs/testing.md) and [docs/validation.md](docs/validation.md).

## Documentation

| Document | Content |
|---|---|
| [docs/installation.md](docs/installation.md) | Installation and verification of the Windows installer |
| [docs/building.md](docs/building.md) | Build instructions, dependencies and packaging |
| [docs/user-guide.md](docs/user-guide.md) | Workflow, run modes, results and file types |
| [docs/examples.md](docs/examples.md) | Tutorials and example projects |
| [docs/nuclear-data.md](docs/nuclear-data.md) | Supported libraries and data search order |
| [docs/methods.md](docs/methods.md) | Physical models and numerical methods |
| [docs/architecture.md](docs/architecture.md) | Structure of the source code and programming interfaces |
| [docs/testing.md](docs/testing.md) | Test suite and data requirements |
| [docs/validation.md](docs/validation.md) | Comparison with reference codes and known limitations |

## Contributing and support

Contributions are described in [CONTRIBUTING.md](CONTRIBUTING.md). Defects and questions are reported through the issue tracker; see [SUPPORT.md](SUPPORT.md). Participation is governed by the [Code of Conduct](CODE_OF_CONDUCT.md). Security-relevant reports follow [SECURITY.md](SECURITY.md).

## Citation

If KEFF is used in published work, please cite it using the metadata in [CITATION.cff](CITATION.cff). GitHub displays a ready-made citation in the repository sidebar.

## Licence

KEFF is released under the [MIT Licence](LICENSE). Third-party components and data are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). KEFF was created by Solomon Lim.
