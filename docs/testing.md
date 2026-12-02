# Testing

## Running the suite

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

The interface tests use the Qt `offscreen` platform; CTest sets it automatically. On a clean checkout 15 tests run and 8 that require nuclear data are reported as disabled.

## Tests that require nuclear data

```bash
bash tools/fetch_test_data.sh /tmp/nd
export KEFF_TEST_DATA=/tmp/nd/v71/h5_files
export KEFF_TEST_PHOTON=/tmp/nd/v71/h5_files/photon
cmake -S . -B build
ctest --test-dir build --output-on-failure
```

`fetch_test_data.sh` downloads a subset of ENDF/B-VII.1 and ENDF/B-VIII.0 from the repositories of the OpenMC data project. Run times on a single core are several minutes per suite; a complete run takes about one hour.

## Organisation

| Test | Verifies |
|---|---|
| `geometry_test`, `model_test`, `outline_test` | Surfaces, regions, primitives, project (de)serialisation, model validation, outlines of sections |
| `transport_test`, `thermal_test`, `photon_test`, `tally_test` | Cross-section reading, sampling routines, thermal scattering, photon interactions and energy conservation, tally algebra and dose coefficients |
| `electron_test`, `ion_test`, `reaction_test`, `rutherford_test` | Charged-particle stopping powers, ranges, scattering, nuclear reactions and energy conservation |
| `quasistatic_test`, `decay_test`, `motion_test` | Moving parts, decay chains and emission sources |
| `units_test`, `library_test`, `crash_test` | Length units, library manager, crash reporting |
| `ui_*` | Interface behaviour and screens, using the offscreen platform |
| `tutorial_schema_test`, `tutorial_steps_test`, `tutorial_solutions_test` | Tutorial definitions and finished models |
| `verification_test` | Regression against stored OpenMC results (water, HEU, rod lattice) |

`tools/run_all_tests.sh` runs the complete set, including the staged suites in `tools/tests.d`, and reports a summary.

## Comparison with OpenMC

The scripts `tools/compare_*_openmc.py` and `tools/make_validation_cases.py` generate a model for KEFF and for OpenMC from a single description and compare the results. `tools/build_openmc_reference.sh` builds the reference code. The results of these comparisons are recorded in [validation.md](validation.md).

## Continuous integration

`.github/workflows/linux.yml` builds the project and runs the test suite on every push and pull request. `.github/workflows/windows.yml` builds the Windows application and the portable tests and assembles the installer package.

## Documentation screenshots

The images in `docs/images` are captured from the running application by the program `capture_screens`, which opens `examples/critical.kfs` in the main window, runs it and saves each page:

```bash
export OPENMC_CROSS_SECTIONS=/path/to/library/cross_sections.xml
xvfb-run -a -s "-screen 0 1700x1300x24" build/capture_screens examples/critical.kfs /tmp/screenshots
```

The images are converted to WebP before they are committed. They are regenerated when the appearance of the interface changes.
