# Nuclear data

The transport engine reads nuclear data in the OpenMC HDF5 format: one file per nuclide, thermal scattering table and photon element, together with the index `cross_sections.xml`. ENDF/B, JEFF and JENDL evaluations converted to this format are used in the same way. Libraries are not distributed in this repository.

## Sources

Processed libraries are published by the OpenMC project at <https://openmc.org/official-data/>, and as repositories of HDF5 files at <https://github.com/openmc-data-storage>. The terms of each library govern its redistribution; see [THIRD_PARTY_NOTICES.md](../THIRD_PARTY_NOTICES.md).

Files of approximately 130 bytes are Git LFS pointers and do not contain data. The library manager (**Tools > Settings**) reports such files, together with missing, truncated and non-HDF5 files.

## Search order

KEFF locates a library in the following order:

1. the folder stored under **Tools > Settings**;
2. the environment variable `OPENMC_CROSS_SECTIONS`;
3. the `data` folder inside the installation folder (on macOS, `KEFF.app/Contents/Resources/data`).

Either the folder or the `cross_sections.xml` file may be named. The list of nuclides, the thermal scattering tables (for example `c_H_in_H2O`) and the expansion of natural elements into isotopes are derived from the index.

## Libraries used in testing

| Library | Use |
|---|---|
| ENDF/B-VII.1 (NNDC HDF5) | Regression tests, comparison with OpenMC, Godiva benchmark |
| ENDF/B-VIII.0 (NNDC HDF5) | Jezebel benchmark, criticality tutorial |
| JEFF-3.2 (thermal tables) | Thermal scattering tests |

`tools/fetch_test_data.sh` downloads the subset required by the test programs.
