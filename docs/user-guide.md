# User guide

## Workflow

KEFF is organised in four pages, selected in the title bar.

| Page | Purpose |
|---|---|
| 1 Build | Assemble geometry from shapes; combine, subtract, move, rotate, mirror and align bodies; select length units and snap size |
| 2 Setup | Select the simulation type, particle counts, background material, quantities to record, variance reduction, temperature and resonance options |
| 3 Check and Run | *Run Check* examines the model and explains problems in plain language; *Run Simulation* shows progress and the running estimate |
| 4 Results | Overview of k-effective and convergence, slice maps and a three-dimensional cutaway |

![Build page](images/build.webp)

To create a model:

1. On **Build**, add shapes from the library and set size, position and rotation in the Properties panel.
2. Assign a material to each body, from the presets or defined by isotope or chemical formula.
3. Add a source (point source, beam or volume) and select the quantities to record.
4. On **Check and Run**, press *Run Check* and then *Run Simulation*.
5. Open **Results**.

![Setup page](images/setup.webp)

![Check and Run page](images/run.webp)

## Run modes

| Mode | Result |
|---|---|
| Eigenvalue | k-effective from the collision, absorption and track-length estimators, batch convergence, Shannon entropy of the fission source, fission-rate maps |
| Steady state | Fixed-source runs with tallies of flux, reaction rates, energy deposition and dose |
| Transient | Time-dependent runs including delayed neutrons and moving parts, with playback over time |

**Eigenvalue.** The fission source is iterated over a number of batches. The inactive batches are discarded so that the source converges; the active batches contribute to k-effective and to the tallies. The Shannon entropy per batch indicates convergence of the source.

**Fixed source.** Particles are followed from a defined source through the geometry. Typical applications are shielding, dose estimation and detector response.

**Transient.** The run is divided into time bins. Sources may be pulsed or active between a start and a stop time, and bodies may translate or rotate during the run. Mesh results are recorded per time step.

## Results

![Results page](images/results.webp)

- A clipping plane may be moved through the model, keeping either side of the cut.
- The colour scale is linear or logarithmic, and the statistical uncertainty may be displayed instead of the mean.
- Selecting a voxel displays its mean, standard deviation and relative error.
- Time-dependent results are played back over time.

The run summary reports k-effective with its standard deviation, the reactivity in pcm, the number of histories, the run time and the leakage fraction. Results are saved as `.kfr` files and reopened in the viewer.

![Slice maps](images/maps.webp)

![Three-dimensional cutaway](images/cutaway.webp)

## File types

| Extension | Content |
|---|---|
| `.kfs` | Simulation project |
| `.kfp` | Part: a saved shape that can be added to other projects |
| `.kfa` | Assembly: a saved group of shapes that can be added to other projects |
| `.kfr` | Saved results |

Parts and assemblies are imported with **File > Import Part or Assembly**. Project files store lengths in centimetres; a `length_unit` key is added only when the project unit is not centimetres.

## Tutorials

**Help > Tutorials** lists the guided tutorials with their audience, duration and data requirements (see [examples.md](examples.md)).

![Tutorial list](images/tutorials.webp)

## Interactive reactor model

**Help > Interactive Reactor Model** opens a cutaway model of a generic integral pressurised water reactor with an information panel for each component, a control rod slider and a power meter. It is an educational demonstration and does not represent any specific plant.

![Interactive reactor model](images/reactor.webp)

## Logs and crash reports

Each run writes a log to the application data folder. After an abnormal termination the next start reports the location of the crash report. **Help > Open Log Folder** opens the folder.
