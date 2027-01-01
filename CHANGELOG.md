# Changelog

All notable changes to KEFF are recorded in this file. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and versions follow `MAJOR.MINOR.PATCH`. The version is defined in `CMakeLists.txt`, `src/main.cpp` and `installer/keff.iss`.

## 0.6.0 (2026-12-31)

### Added
- Geometry import from STEP, IGES, OpenCASCADE BREP, STL, 3MF, Wavefront OBJ and glTF/GLB files, through File > Import Geometry, Part or Assembly, by drag and drop, or by opening a file with KEFF. Each solid is represented as a body to which a material is assigned, is used directly by particle tracking and is stored in the project file. Part names are preserved where the format provides them. Length unit, up axis and tessellation quality are requested where the format requires them.
- Run check diagnostics for imported bodies that are missing or not watertight.
- Build dependencies on OpenCASCADE and zlib.
- Linux packaging scripts (`build_linux.sh`, `build_linux_wsl.ps1`, `packaging/linux/`) producing AppImage, `.deb` and `.rpm` packages.

### Changed
- Small overlaps involving tessellated bodies are reported as warnings instead of errors.
- `build_windows.ps1` names installers by edition (`KEFF-Alpha-Windows-Setup.exe`, `KEFF-Gamma-Windows-Setup.exe`).

### Fixed
- Linux packaging: an Alpha-only build compiles the program before packaging it; `setup_ubuntu_2204.sh` installs the Qt runtime libraries absent from minimal Ubuntu and WSL installations; the RPM package does not require libraries that it contains.
- Windows packaging: a Gamma build removes nuclear data retained from a preceding Alpha build.

### Limitations
- Export to the imported formats is not provided.
- Tracking in tessellated bodies is slower than in analytic bodies. Curved surfaces are approximated by triangles; at the Fine setting the volume of a sphere is reduced by approximately 0.1 %.
- Simulation requires each body to be watertight. Self-intersecting surfaces are not detected.
- Holes cut into an imported body are applied in the physics calculation but are not rendered as cuts in the three-dimensional view.

## Changes preceding 0.6.0, first released in 0.6.0

### Added
- Public source release under the MIT Licence.
- Linux build and continuous integration; test programs are registered with CTest and tests that require a nuclear data library are disabled when none is configured.
- macOS: `KEFF.app` bundle, `build_macos.sh` (Apple Silicon and Intel `.dmg` images, Alpha and Gamma editions), workflow `macos.yml`, data lookup in `Contents/Resources/data`, and opening of `.kfs`, `.kfp`, `.kfa` and `.kfr` files from Finder. See `docs/MACOS_BUILD.md`.
- Documentation in `docs/`, example projects in `examples/`, citation metadata and contribution guidelines.

### Changed
- Test programs, data resource bundles and helper scripts are named by subject instead of by development stage.
- `tools/fetch_test_data.sh` retrieves every library file used by the tests.

### Fixed
- The unit test for length units expected four units; five are offered since version 0.5.0.
- The slice-readout test derived the plot area from fixed margins; it now uses the font-dependent layout of the viewer.

## 0.5.1

Release of 17 December 2026.

## 0.5.0

- Five guided tutorials (Help > Tutorials): Rutherford gold foil, nuclear decay, small modular reactor, shielding with variance reduction, criticality experiment; JSON data, schema test, generated printable docs with screenshots.
- Screened-Rutherford single scattering for ions (large-angle option), micrometre unit, photon weight windows.
- Fixes: stale help and README claims (decay data location, quasi-static k per time step), Run page note clipped at 1100x660, Build toolbar controls overlapping with the tutorial panel open, micro sign shown garbled.

## 0.4.0

### Added
- Length units: millimetres, centimetres, metres and inches, chosen per project in the Build toolbar. Used by every length field, the 3D grid, the selection size label, the properties summaries, the results axes, tooltips and cut positions. Files still store centimetres, so existing files and the engine are unchanged; a file only gains a `length_unit` key when the unit is not centimetres.
- Results viewer: optional model outlines over the slice maps and the 3D cutaway (hidden edges are not drawn), click-to-read values in both views (mean, standard deviation, relative error, voxel position, particle types, energy group), logarithmic axis for the time plot.
- Library manager in Settings: lists neutron nuclides with temperatures, thermal scattering tables with the nuclides they apply to, and photon elements; reports missing files, Git LFS placeholders, truncated files and files without an HDF5 signature; summarises the library state in Settings.
- In-app help for each simulation mode, each Setup section, units, the results viewer, the data library and logs (F1).
- Keyboard shortcuts for results, type change and part/assembly export; the shortcut list in the Help menu is complete.
- Crash reports (terminate handler and fatal signals) and per-run logs under the application data folder; the next start tells the user where the crash report is. Help > Open Log Folder.
- Installer: licence page, information page, uninstall check for a running program, optional removal of settings and logs on uninstall, data checks in `build_windows.ps1 -NuclearData`.

### Changed
- About dialog shows the real version.
- Size label of the selected shape widens to fit longer texts.

### Not changed
- Transport physics, the file formats other than the optional `length_unit` key, and the validation status.

## 0.3.0
Baseline release preceding the 0.4.0 development series.

## Interface restyle

- Neutral grey dark theme with Segoe UI (fallbacks Open Sans, Noto Sans, DejaVu Sans), flat controls, gold selection marker.
- Tutorial panel and chooser text is laid out with auto-sizing text widgets and no longer clips.
- Live plot and slice view layouts are derived from font metrics; the legend is on its own row.
- User-facing wording revised to formal technical language. Layout and controls are unchanged.

- Results to collect: typing a name no longer loses focus after each character; toggling particle types no longer relayouts the page.
- Run page scrolls instead of overlapping when the window is short.
- Shielding tutorial uses the default air background, reports dose in pSv per source particle, and no longer quotes hardware-dependent timings.
- Tutorials use "result" instead of "tally", µm for micrometers, and set the length unit back to cm before the Rutherford beam step.
- Editing is faster on large models: the body list is rebuilt only when bodies change, icons are cached, and the 3D view reuses its scene between repaints.
