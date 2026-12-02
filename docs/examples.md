# Examples and tutorials

Five guided tutorials are available under **Help > Tutorials** and on the start page. Each step describes the action and its purpose and is marked complete when KEFF detects the change. Finished models for each tutorial are provided in [`examples/`](../examples) and may be opened with **File > Open**.

| Tutorial | Project file | Audience | Duration |
|---|---|---|---|
| Rutherford gold foil scattering | `rutherford.kfs` | Students | 45 min |
| Nuclear decay | `decay.kfs` | Students | 30 min |
| Small modular reactor | `smr.kfs` | General audience | 20 min |
| Shielding with variance reduction | `shield.kfs` | Researchers | 30 min |
| Criticality experiment | `critical.kfs` | Researchers | 30 min |

## Rutherford gold foil scattering

Alpha particles of 5.486 MeV (americium-241) strike a gold foil of thickness 2 μm. The Rutherford cross section predicts that about one alpha particle in 6300 is scattered through more than 90 degrees. The tutorial reproduces the large-angle scattering with and without screened-Rutherford single scattering.

## Nuclear decay

A decay chain is evolved in time and the emission of the daughters is recorded. The half-life of Mo-99 is determined by fitting the emission rate and compared with the value in the decay data.

## Small modular reactor

A pool-immersed module with a pin lattice and a control rod bank is run at several rod positions. The multiplication factor rises from approximately 0.83 with the rods inserted to approximately 1.06 with the rods withdrawn, and crosses unity at about 50 cm of withdrawal.

## Shielding with variance reduction

A fixed-source shielding problem is solved without and with variance reduction (survival biasing, Russian roulette, weight windows, source biasing). The figure of merit is compared for each technique.

## Criticality experiment

A bare sphere of highly enriched uranium is modelled and its k-effective is computed. A scan of the radius locates the critical radius, which is compared with the benchmark value of 8.7407 cm (HEU-MET-FAST-001). The tutorial also treats source convergence and the three k-effective estimators.

## Command-line benchmark

```bash
./build/benchmark <library folder> godiva 20000 220 40
./build/benchmark <library folder> jezebel 20000 220 40
```

The arguments are the library, the benchmark, the particles per batch, the number of batches and the number of inactive batches.
