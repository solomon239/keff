# Architecture

KEFF is a C++20 application with a Qt 6 interface. The source is organised as a static library `keffcore` (geometry, model, data and transport, with no dependence on the interface) and the application `keff`, which adds the interface and the three-dimensional viewer. Programs that use `keffcore` alone, such as `benchmark`, run without a display.

## Source layout

| Directory | Content |
|---|---|
| `src/core` | Mathematical helpers |
| `src/geometry` | Surfaces, regions (constructive solid geometry), the shape library, cell trees and meshes |
| `src/model` | Project description, materials, scene, model validator, tutorials and reactor kinetics |
| `src/data` | Nuclear library index and scanner, reference tables, dose coefficients, decay data and the CRAM solver |
| `src/transport` | Transport engine: nuclide and photon data, thermal scattering, temperature treatment, resonance scattering, variance reduction, quasi-static runs, results output |
| `src/transport/charged` | Electron, positron and ion physics and particle-induced reactions |
| `src/app` | Qt interface: pages, panels, dialogs, plots and the results viewer |
| `src/gl` | OpenGL three-dimensional viewport |
| `resources` | Reference data, tutorial definitions and Qt resource bundles |
| `tests` | Test and verification programs |
| `tools` | Scripts for data preparation, comparison with OpenMC and test execution |
| `installer`, `packaging` | Inno Setup installer and MSIX package |

## Data flow

```
 Project (JSON)  ->  Validator  ->  TransportModel::build  ->  runSimulation  ->  SimulationResults  ->  ResultsIO (.kfr)
   bodies, materials,   model         cells, materials,        batches,           k estimators,          viewer, export
   sources, tallies     check         nuclide data             tallies            tally fields
```

## Programming interfaces

The classes below form the interface between the layers. Each is declared in the header of the same name.

| Declaration | Responsibility |
|---|---|
| `keff::Project` (`model/Project.h`) | Complete description of a simulation: bodies, sources, tallies and settings. `Project::fromJson` and `Project::toJson` convert to and from the JSON of project files. |
| `keff::Material` (`model/Material.h`) | Material composition by atom density, isotope or chemical formula, with thermal scattering assignments; resolved into nuclides for transport. |
| `runCheck` (`model/Validator.h`) | `CheckResult runCheck(const Project&, const ProgressCallback&, const std::atomic<bool>* cancel)` examines a project and returns a `CheckResult` whose issues carry a severity and a plain-language explanation. |
| `keff::NuclearLibrary` (`data/NuclearLibrary.h`) | Index of a nuclear data library. `load` reads a library, `autoDetect` applies the search order, `neutronPath`, `photonPath` and `thermalPath` return data file locations. |
| `keff::transport::TransportModel` (`transport/TransportModel.h`) | Flattened geometry and materials prepared for transport. `TransportModel::build(project, options, &error, &warnings, progress)` returns the model, or null with an error message. |
| `keff::transport::runSimulation` (`transport/Simulation.h`) | `SimulationResults runSimulation(const Project&, TransportModel&, const RunCallbacks&)` executes a run. `RunCallbacks` supplies a per-batch progress function and a cancellation predicate. |
| `keff::transport::SimulationResults` (`transport/Simulation.h`) | k-effective estimates (`kCollision`, `kAbsorption`, `kTracklength`, `kCombined`), per-batch history, leakage, deposited energy and tally results. |
| `keff::transport::saveResults`, `loadResults` (`transport/ResultsIO.h`) | Reading and writing of `.kfr` files. |
| `keff::transport::extractField` (`transport/Field.h`) | `Field extractField(const SimulationResults&, const FieldRequest&)` extracts a scalar field (mean or uncertainty) from tally results for display or export. |

## Example: running a model without the interface

```cpp
#include "data/NuclearLibrary.h"
#include "model/Project.h"
#include "transport/Simulation.h"
#include "transport/TransportModel.h"

using namespace keff;

NuclearLibrary::instance().load("/data/endfb71/cross_sections.xml");

Project project = /* Project::fromJson(...) of a .kfs file */;
transport::TransportOptions options;
QString error;
QStringList warnings;
auto model = transport::TransportModel::build(project, options, &error, &warnings,
                                              [](int percent, const QString& stage) {});

transport::RunCallbacks callbacks;
transport::SimulationResults results = transport::runSimulation(project, *model, callbacks);
// results.kCombined.mean, results.kCombined.stdev
```

The programs `tests/benchmark.cpp` and `tests/keff_case.cpp` are complete working examples.

## Parallel execution and reproducibility

Histories are distributed over threads with OpenMP. The random-number generator is a 64-bit permuted congruential generator with skip-ahead, as in OpenMC, and the stream of a secondary particle is derived from its parent by a 64-bit mixing function. Runs that generate weight windows accumulate scores with atomic additions and are therefore not reproducible bit for bit across thread counts.

## Extending KEFF

- **New primitive shape:** add a `PrimitiveKind` to `geometry/Primitives.h` with its parameters and surface construction, and extend `tests/geometry_test.cpp`.
- **New tally score:** add a `ScoreKind` in `transport/Simulation.h`, score it in the transport loop and extend `tests/tally_test.cpp`.
- **New tutorial:** add a JSON definition in `resources/data/tutorials`, register it in `index.json` and run `tutorial_schema_test`.
