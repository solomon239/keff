# Building from source

## Dependencies

| Component | Version | Note |
|---|---|---|
| C++ compiler | C++20 | MSVC 2022, GCC 11 or later, Clang 14 or later |
| CMake | 3.21 or later | |
| Qt | 6.4 or later | Core, Gui, Widgets, OpenGLWidgets, Concurrent; Qt 6.7 LTS is used for the Windows releases |
| HDF5 | 1.10 or later | C library |
| OpenMP | optional | Used for parallel execution of the transport loop when found |
| OpenGL | 3.3 core profile | Required by the three-dimensional viewer at run time |

## Linux

On Ubuntu 24.04 the dependencies are installed by

```bash
bash tools/setup_linux.sh
```

which installs the compiler, CMake, Ninja, Qt 6 development packages, HDF5 and a virtual X server used by the interface tests. The program is then built with

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

The executable is `build/keff`. The test programs are built by default; configure with `-DKEFF_BUILD_TESTS=OFF` to omit them.

## Windows

Requirements: Visual Studio 2022 (workload *Desktop development with C++*), Qt 6 for MSVC 2022 64-bit, CMake, Ninja and, for the installer, Inno Setup 6. HDF5 is obtained through vcpkg.

```powershell
.\build_windows.ps1 -QtDir "C:\Qt\6.7.3\msvc2022_64" -NuclearData "D:\data\endfb-viii.0-hdf5"
```

The script builds the application, collects the runtime with `windeployqt` and writes the installer to `installer\Output\KEFF-Setup-<version>.exe`. The parameter `-NuclearData` names a folder that contains `cross_sections.xml`; its contents are copied into the installation (KEFF Alpha). Omitting the parameter produces the KEFF Gamma installer.

An MSIX package is produced with `packaging\build_msix.ps1`; the option `-TestSign` creates a self-signed certificate for local installation tests. The workflow `.github/workflows/windows.yml` performs the build, the portable tests and the packaging on a hosted runner.

## Version

The version is defined in `CMakeLists.txt`, `src/main.cpp` and `installer/keff.iss`.
