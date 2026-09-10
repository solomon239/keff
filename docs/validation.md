# Validation and verification

This document records the comparisons made between KEFF and reference codes, analytic results and published tables, together with the discrepancies that remain and the quantities that have not been compared. Unless stated otherwise, the comparisons were run on Linux, with ENDF/B-VII.1 data in the OpenMC HDF5 format (<https://github.com/openmc-data-storage>) and with OpenMC built from source (commit `aa698122429b8d51c42f5ec62a09b3edcf96b081`, except where an earlier commit is named). Comparisons with OpenMC use the same nuclear data in both codes and therefore test the transport algorithms, not the accuracy of the evaluated data. Uncertainties are one standard deviation. The Windows build was not used for these comparisons.

The comparison scripts are in `tools/` (`compare_*_openmc.py`, `make_validation_cases.py`) and the corresponding regression tests in `tests/`; see [testing.md](testing.md).

## 1. Criticality benchmarks

| Benchmark | Data | Histories | k-effective | Difference from unity |
|---|---|---|---|---|
| Godiva, HEU-MET-FAST-001 (radius 8.7407 cm, 18.74 g/cm³) | ENDF/B-VII.1 | 4.4 × 10⁶ | 0.99970 ± 0.00032 | −30 pcm |
| Jezebel, PU-MET-FAST-001 (radius 6.385 cm, 15.61 g/cm³) | ENDF/B-VIII.0 | 4.4 × 10⁶ | 0.99962 ± 0.00031 | −38 pcm |
| Bare HEU sphere, radius 8.7407 cm: KEFF against OpenMC | ENDF/B-VII.1 | | 0.99930 ± 0.00070 against 0.99939 ± 0.00066 | −9 pcm |

The three k-effective estimators agree within their uncertainties. The compositions are those commonly used for these benchmarks and have not been checked line by line against the ICSBEP handbook; they should be verified before the values are relied upon beyond a test of an installation. The benchmark values are reproduced with the `benchmark` program (`benchmark <library> godiva|jezebel 20000 220 40`).

Neutron k-effective and thermal scattering have not been compared with published experiments other than these benchmarks.

## 2. Neutron transport against OpenMC

### 2.1 Water spheres with dissolved U-235 (thermal scattering)

Bare sphere of radius 35 cm with vacuum boundary, H 0.0668 and O 0.0334 atoms/b-cm, 100 batches of 20 000 neutrons, 30 inactive.

| U-235 (atoms/b-cm) | Hydrogen | OpenMC | KEFF | Difference |
|---|---|---|---|---|
| 0.00012 | bound (c_H_in_H2O) | 1.34414 ± 0.00084 | 1.34597 ± 0.00081 | +183 pcm (1.6σ) |
| 0.00012 | free gas | 1.33323 ± 0.00076 | 1.33269 ± 0.00093 | −55 pcm (−0.5σ) |
| 0.00004 | bound (c_H_in_H2O) | 0.92941 ± 0.00071 | 0.92818 ± 0.00068 | −123 pcm (−1.3σ) |
| 0.00004 | free gas | 0.91031 ± 0.00074 | 0.91017 ± 0.00067 | −14 pcm (−0.1σ) |

Binding of hydrogen raises k-effective by 1090 and 1910 pcm in OpenMC and by 1330 and 1800 pcm in KEFF. These runs resolve differences of about 200 pcm; they do not constrain smaller biases, other moderators (graphite, polyethylene, ZrH, beryllium), heterogeneous lattices or temperatures other than 293.6 K. The remaining thermal-scattering samplers (mixed elastic, Debye–Waller incoherent elastic, continuous incoherent inelastic) were checked against analytic expectations on a synthetic table (`tools/make_synthetic_thermal.py`) whose layout follows the OpenMC reader, because no file of these types was available.

### 2.2 Moving parts (quasi-static eigenvalue runs)

A highly enriched uranium sphere with a moving U-238 slab, five slab positions, 20 000 particles, 120 batches, 30 inactive. The k-effective of each time step equals that of an independent static run at the step-midpoint pose exactly (difference 0), and every step is reproducible. Against OpenMC static runs:

| Slab centre (cm) | OpenMC | KEFF | Difference |
|---|---|---|---|
| 41 | 0.99710 ± 0.00050 | 0.99594 ± 0.00050 | −116 pcm (−1.6σ) |
| 35 | 0.99835 ± 0.00051 | 0.99791 ± 0.00053 | −44 pcm (−0.6σ) |
| 29 | 1.00058 ± 0.00050 | 0.99806 ± 0.00055 | −253 pcm (−3.4σ) |
| 23 | 1.00363 ± 0.00057 | 1.00326 ± 0.00054 | −38 pcm (−0.5σ) |
| 17 | 1.01375 ± 0.00053 | 1.01205 ± 0.00058 | −170 pcm (−2.2σ) |

All five values lie below those of OpenMC. Repetition of the two largest deviations and of the bare fuel at twice the statistics gave differences of +16, +34 and −41 pcm (+0.4σ, +0.7σ, −1.0σ). The offset of the first set was therefore not confirmed, and a systematic offset below about 50 pcm cannot be excluded. A scan of the number of time steps (2 to 16) shows no resolved trend at a statistical precision of about 100 pcm.

### 2.3 Time-dependent fluxes

Pulsed point source at the centre of a water cube with vacuum boundary; track length per source particle in each time step.

| Case | Histories per code | Result |
|---|---|---|
| 1 MeV neutron pulse, bound hydrogen, 30 cm cube, 20 steps of 20 μs | 10⁶ | all 40 comparisons within 2.2σ, no trend |
| Same, free-gas hydrogen | 4 × 10⁵ | all within 1.7σ |
| 1 MeV photon pulse, 40 cm cube, 20 steps of 0.2 ns | 4 × 10⁶ | early steps agree to 10⁻⁴; later steps up to 2.8σ, mostly positive (0.03 to 0.6 % above OpenMC) |

For photons the total over all steps is 0.056 % higher in KEFF; the same cube without time bins gives 0.042 % (1.2σ). A systematic difference below about 0.1 % in late-time photon flux cannot be excluded.

For a multiplying system (40 cm water cube with 4 × 10⁻⁵ atoms/b-cm of U-235), k-effective agrees (OpenMC 0.76586 ± 0.00077, KEFF 0.76629 ± 0.00073, +43 pcm). The prompt die-away agrees within 2.3σ in every step, although the sum over steps is 0.25 % below OpenMC. The delayed-neutron tail (few thousand delayed neutrons per code) shows delayed neutrons in the correct steps and at approximately the correct level; the sum over steps 1 to 9 is 8 % below OpenMC (about 2.2σ), and a deficit of several percent in the tail is not excluded.

### 2.4 Temperature, resonance scattering and unresolved resonances

Multi-temperature data at 600, 900 and 1200 K used in these comparisons are synthetic (Doppler-broadened from 294 K); both codes read the same files, so agreement demonstrates equivalence of the transport and not accuracy of the data.

| Case | OpenMC | KEFF | Difference |
|---|---|---|---|
| Water and U-235 sphere, interpolation to 424/474 K | 1.33175 ± 0.00088 | 1.33105 ± 0.00077 | −0.6σ |
| Same, nearest temperature 624 K | 1.31727 ± 0.00088 | 1.31523 ± 0.00091 | −1.6σ |
| LEU–water, interpolation 750 K | 1.1274 ± 0.0010 | 1.12686 ± 0.0009 | −0.4σ |
| LEU–water, interpolation 1000 K | 1.11044 ± 0.00099 | 1.11134 ± 0.00094 | +0.7σ |
| HEU bare sphere, 750 K | 0.98950 ± 0.00060 | 0.98845 ± 0.00068 | −1.2σ |
| DBRC off / on, 624 K | 1.13517 / 1.13359 | 1.13543 / 1.13433 | +0.3σ / +0.9σ |
| DBRC off / on, 900 K | 1.11745 / 1.11416 | 1.11688 / 1.11424 | −0.7σ / +0.1σ |
| Unresolved resonances on, UO₂–water | 0.683378 ± 0.00058 | 0.684675 ± 0.00055 | +1.6σ |

Not verified: transport with multipole data, and the sensitivity of the unresolved-resonance comparison (which is weak for this case).

## 3. Photon transport against OpenMC

Single-material vacuum cubes with a central isotropic monoenergetic point source (OpenMC: 10⁶ histories per case; KEFF: 8 × 10⁵ in eight independent runs). Compared quantities are the leakage, the track length in four energy groups and the leaked energy.

| Case | Electrons | Largest difference |
|---|---|---|
| H₂O cube, 20 cm half-width, 1 MeV | local deposition | 1.6σ |
| H₂O cube, 20 cm half-width, 100 keV | local deposition | 1.4σ |
| U cube, 0.15 cm half-width, 200 keV | local deposition | 2.2σ |
| U cube, 5 cm half-width, 10 MeV | local deposition | 1.5σ |
| U cube, 1 cm half-width, 1 MeV | thick-target bremsstrahlung | 1.4σ |
| U cube, 5 cm half-width, 10 MeV | thick-target bremsstrahlung | 2.2σ |
| H₂O cube, 20 cm half-width, 10 MeV | thick-target bremsstrahlung | 1.3σ |

Every comparison lies within 2.3 standard errors and the deposited energy agrees within 0.2 %. Leakage from uranium is slightly low in two cases; a systematic offset below approximately 1 % cannot be excluded. The bremsstrahlung yield tables agree with those of OpenMC to about nine significant digits. Photon heating of a spatial distribution was not compared, because the ENDF/B-VII.1 photon files contain no heating data; only the integrated deposit was compared.

Further photon checks in `photon_test`: cross sections against independent interpolation of the HDF5 files, Klein–Nishina sampling against numerical integration, conservation of E − 2mc² in pair production, bounded atomic relaxation energy, and conservation of deposited plus leaked energy to 10⁻⁹.

## 4. Comparison of tally results with OpenMC

Fourteen models (water, graphite, HEU, shielding, mixed neutron–photon, lattices, among others) were generated from one description for both codes (`tools/make_validation_cases.py`). Quantities compared are leakage, group fluxes, reaction rates, heating and dose, as integrals over the model; the uncertainty of KEFF is derived from ten independent seeds.

Differences exceeding two standard deviations were repeated at higher statistics:

| Observation | First result | Repeat | Status |
|---|---|---|---|
| Photon dose, mixed case | +0.35 % (1.9σ) | 8× histories: −0.004 % | statistical |
| HEU flux above 8 MeV | +4.5 % (3.1σ) | independent seed: −1.0 % (−2.0σ) | not significant |
| HEU (n,2n) | +2.1 % (2.7σ) | −0.54 % (−3.5σ) | follows the flux above threshold; not resolved better than 0.5 % |
| Graphite thermal flux | +5.2 % (2.4σ) | 4× histories: +2.1 % (1.4σ) | statistical |
| **Photon leakage through lead shield** | −0.72 % (−2.9σ) | independent seed: −0.67 % (−4.3σ); with bremsstrahlung disabled in both codes −0.63 % (−3.8σ) | **unresolved offset of approximately −0.7 %; cause unknown** |

Energy-dependent dose coefficients are interpolated log–log in KEFF; OpenMC with log–log and with its default linear–linear interpolation differs by up to 0.15 % for the spectra considered. Time-dependent neutron tallies, tallies for MT numbers other than 2, 16 and 102, and spatially resolved comparisons (beyond box integrals) were not compared. A regression test (`verification_test`) stores three of the fourteen cases.

## 5. Variance reduction

Eigenvalue and fixed-source comparisons against OpenMC were performed for survival biasing and for weight windows with fixed bounds.

- Water sphere, bound hydrogen, R = 35 cm, 2.4 × 10⁶ active histories: analog OpenMC 1.34393 ± 0.00071 against KEFF 1.34601 ± 0.00068 (+154 pcm, 2.1σ); survival biasing 1.34478 ± 0.00051 against 1.34604 ± 0.00052 (+94 pcm, 1.7σ). Survival biasing does not change k-effective in either code (+0.04σ in KEFF, +1.0σ in OpenMC).
- Fixed source, 14 MeV beam on a water slab: the flux per mesh cell agrees with OpenMC in all bins within 2.4σ (analog) and within 0.9σ for identical fixed weight-window bounds.
- Weight windows generated by KEFF were not compared with the output of the generator in OpenMC. Source biasing has no OpenMC reference; the slab flux with and without biasing agrees within 1.2σ, and the leakage fraction in three runs was about 2σ low on average (0.7585, 0.7601, 0.7599 against 0.7624 and 0.7619 for analog), which is not conclusive.
- On a 150 cm slab, weight windows improved the figure of merit only in the deepest bins (factors 1.1, 1.4 and 4.6) and decreased it elsewhere; the cost per history was 4.5 times that of analog. The agreement shows that the methods are unbiased, not that they are efficient on every problem.

## 6. Charged-particle transport

OpenMC does not provide condensed-history electron transport, so the references are Geant4 output, NIST tables as embedded in Geant4 and experimental data distributed with Geant4. Geant4 was not run.

### 6.1 Electrons

| 10 MeV electron in water | KEFF | Geant4 reference | Difference |
|---|---|---|---|
| Collision stopping power (MeV cm²/g) | 1.97083 | 1.99147 | −1.04 % |
| Radiative stopping power (MeV cm²/g) | 0.18201 | 0.181698 | +0.17 % |
| CSDA range (g/cm²) | 4.96174 | 4.93182 | +0.61 % |
| Radiation length (cm) | 36.083 | 36.092 | −0.02 % |

The total stopping power agrees with the ESTAR table at 16 energies from 10 keV to 1 GeV within 1.4 %. Energy is conserved to 10⁻⁹ in slab calculations and to 10⁻⁶ in complete calculations.

Limitations. Multiple scattering uses a Highland Gaussian core with a screened-Rutherford tail instead of the Urban model. For 15.7 MeV electrons through 19.3 μm of gold (Hanson), the central part (up to 5°) is 10 to 20 % too wide, the transition region (7° to 10°) is wrong by up to a factor of 2.2, and the tail is within 20 %. For 1 MeV electrons in 530 μm of silicon (Berger) the most probable energy deposit is 0.175 MeV against 0.170 MeV measured, and the spectrum is too narrow on the low-energy side because energy-loss fluctuations are Gaussian. Backscatter and transmission coefficients, positron transport and annihilation in flight, depth–dose curves and targets other than the gold foil were not validated.

### 6.2 Protons, alpha particles and heavy ions

Stopping power is taken from PSTAR and ASTAR, with Bragg additivity for compounds. Against NIST compound tables the largest deviations are 3.6 to 7.7 % for protons of 0.5 to 2 MeV and 1.5 to 5.4 % for alpha particles of 1.5 to 10 MeV; below those energies deviations reach 12 to 22 % because of the known failure of Bragg additivity for bound atoms. The mean projected depth of 10 MeV protons in water (0.1228 cm) agrees with the CSDA range from the same tables (0.1229 cm), which tests the stepping and not the tables. Ranges against independent tables, Bragg curves, heavy-ion stopping, angular scattering of ions and ions in gases were not validated.

### 6.3 Proton and alpha-particle nuclear reactions

Cross sections and spectra were computed with TALYS 2.24. The thick-target neutron yield of alpha particles from the Th-232 decay chain was compared with the output of SaG4n 1.6 (Geant4): nine of twelve materials agree within 30 % and eleven within 50 %; lithium is higher by a factor of 3.1. The reference is another code, not a measurement. Discrete gamma lines of the residual nucleus are not modelled; proton reaction yields, gamma spectra and angular distributions were not compared with any reference.

### 6.4 Rutherford scattering

Direct counts of 20 × 10⁶ alpha particles in 0.1 μm of gold agree with the analytic screened-Rutherford count in eight angular bins, with the largest deviation 1.2σ. In the tutorial the back fraction of the deposited energy measured on the voxel mesh is approximately 27 % below the analytic expectation; the cause is not established.

## 7. Decay and kinetics

- CRAM against the analytic Bateman solution: largest deviation 2.8 × 10⁻¹⁶ for a two-member chain and 2.1 × 10⁻¹⁵ for the Cs-137 to Ba-137m ingrowth.
- Co-60 emission yields equal values parsed independently from the same chain file.
- Spontaneous-fission neutrons of Cf-252 use the induced-fission spectrum and multiplicity at thermal energy, which exceed the usual spontaneous-fission values by approximately 3 % (ν) and 4 % (mean energy). The treatment is an approximation.
- The chain evolution was not compared with another code, and the decay data were checked only against the chain file. Beta and alpha transport are not implemented.
- Moving geometry has no external reference. Internal consistency was verified (a zero displacement reproduces the static result; poses before and after a step edge reproduce static runs at the initial and final position). For a lead wedge moving into a 2 MeV photon beam the error of the midpoint rule decreases as 1/N²: −31.5 % (1 step), −2.5 % (4), −0.63 % (8), −0.16 % (16), −0.01 % (64).

## 8. Interface and results viewer

Unit conversion, outline geometry, library classification, readouts of the slice viewer against `extractField`, crash reports and unit entry widgets are verified by deterministic tests (`units_test`, `outline_test`, `library_test`, `ui_results_view`, `crash_test`, `ui_units`). The three-dimensional pick is a CPU replica of the shader and not a read-back from the graphics processor. Interface tests were run with software OpenGL under a virtual display and at a display scaling of 150 %.

## 9. Tutorials

| Tutorial | Result |
|---|---|
| Criticality | bare HEU sphere, KEFF 0.99930 ± 0.00070 against OpenMC 0.99939 ± 0.00066; beryllium-reflected case (6 cm radius, 4 cm reflector) +123 pcm (1.2σ); entropy settles by batch 4 |
| Decay | fitted Mo-99 half-life 66.41 ± 0.41 h against 65.976 h in the chain file (+1.1σ) |
| Shielding | figure-of-merit gain of 1.8 for source biasing (suggestive, not precise: seed spread 47 %); weight windows are less efficient than analog on this problem |
| Small modular reactor | k-effective from 0.834 ± 0.002 (rods inserted) to 1.061 ± 0.002 (rods withdrawn), unity at about 50 cm of withdrawal; no OpenMC comparison of this model was completed |

## 10. Summary of limitations

- No comparison with published experiments or ICSBEP benchmarks has been made beyond Godiva and Jezebel.
- Charged-particle physics is validated against tables and Geant4 data only in the cases listed in Section 6.
- An unresolved offset of approximately −0.7 % exists in the photon leakage through heavy shielding relative to OpenMC.
- Delayed-neutron and late-time photon results in time-dependent runs agree with OpenMC within the statistical precision of the comparisons, which is of the order of several percent and 0.1 % respectively.
- Moving geometry is piecewise constant in time; its accuracy depends on the number of time steps.
- Windows behaviour was not part of these comparisons.
