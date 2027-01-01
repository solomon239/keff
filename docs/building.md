# Building from source

## Dependencies

| Component | Version | Note |
|---|---|---|
| C++ compiler | C++20 | MSVC 2022, GCC 11 or later, Clang 14 or later |
| CMake | 3.21 or later | |
| Qt | 6.4 or later | Core, Gui, Widgets, OpenGLWidgets, Concurrent; Qt 6.7 LTS is used for the Windows releases |
| HDF5 | 1.10 or later | C library |
| OpenCASCADE | 7.5 or later | STEP, IGES and BREP import |
| zlib | | 3MF files and project files |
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

The AppImage, `.deb` and `.rpm` packages are built on Ubuntu 22.04 by `packaging/linux/setup_ubuntu_2204.sh` followed by `packaging/linux/build_variants.sh --only gamma`. On Windows, `build_linux_wsl.ps1 -GammaOnly` executes both under WSL.

The executable is `build/keff`. The test programs are built by default; configure with `-DKEFF_BUILD_TESTS=OFF` to omit them.

## Windows

Requirements: Visual Studio 2022 (workload *Desktop development with C++*), Qt 6 for MSVC 2022 64-bit, CMake, Ninja and, for the installer, Inno Setup 6. HDF5, zlib and OpenCASCADE are obtained through vcpkg; the initial OpenCASCADE build requires considerably more time than later builds.

```powershell
.\build_windows.ps1 -QtDir "C:\Qt\6.7.3\msvc2022_64" -NuclearData "D:\data\endfb-viii.0-hdf5"
```

The script builds the application, collects the runtime with `windeployqt` and writes the installer to `installer\Output\KEFF-<edition>-Windows-Setup.exe`. The parameter `-NuclearData` names a folder that contains `cross_sections.xml`; its contents are copied into the installation (KEFF Alpha). Omitting the parameter produces the KEFF Gamma installer.

An MSIX package is produced with `packaging\build_msix.ps1`; the option `-TestSign` creates a self-signed certificate for local installation tests. The workflow `.github/workflows/windows.yml` performs the build, the portable tests and the packaging on a hosted runner.

## Version

The version is defined in `CMakeLists.txt`, `src/main.cpp` and `installer/keff.iss`.
