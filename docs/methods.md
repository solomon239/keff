# Methods

This document summarises the physical models and numerical methods implemented in KEFF. The validation status of each model is stated in [validation.md](validation.md).

## Neutron transport

The neutron engine (`src/transport`) follows the algorithms of OpenMC (Romano et al., 2015):

- continuous-energy cross sections with a logarithmic energy-grid lookup;
- unresolved-resonance probability tables;
- free-gas target motion below 400 kT, optional resonance scattering by the Doppler-broadened rejection correction (DBRC), and temperature selection or interpolation between tabulated temperatures;
- sampling of secondary distributions of the tabular, Kalbach–Mann, correlated, evaporation, Watt, Maxwell, level and N-body types;
- thermal scattering S(α,β) with coherent elastic, incoherent elastic and incoherent inelastic components;
- prompt and delayed fission neutrons.

### Eigenvalue calculations

The fission source is advanced by power iteration over batches. The multiplication factor is estimated by the collision, absorption and track-length estimators and by their combination. The Shannon entropy of the fission source on a spatial mesh is recorded per batch. Inactive batches are discarded.

### Fixed-source and time-dependent calculations

Particles carry a time coordinate. Sources may be pulsed or active in a time window, and mesh results may be binned in time. Particle speeds follow the relativistic expression used by OpenMC; photons travel at the speed of light. Bodies may translate or rotate according to a prescribed motion; the geometry is piecewise constant, each time step using the poses at the midpoint of the step. Eigenvalue runs with moving parts (quasi-static runs) compute k-effective for each step.

## Photon transport

Photoelectric absorption with atomic relaxation (fluorescence), incoherent scattering with Doppler broadening, coherent scattering, pair and triplet production, and positron annihilation are sampled from the ENDF/B photon data of the library. Electrons produced by photon interactions are either deposited locally or converted into photons by the thick-target bremsstrahlung approximation with Seltzer–Berger tables.

## Charged particles

Optional transport (`src/transport/charged`) is enabled in the run settings.

- **Electrons and positrons.** Condensed-history transport with collision and radiative stopping powers, restricted ionisation loss and delta-ray production (Møller and Bhabha cross sections), Gaussian energy-loss fluctuation (Bohr), and multiple scattering by a Highland Gaussian core with a screened-Rutherford tail.
- **Protons, alpha particles and heavy ions.** Stopping powers from the NIST PSTAR and ASTAR element tables, continued above the tables by the Bethe formula; Bragg additivity for compounds; effective-charge scaling for heavy ions; Bohr straggling; Highland scattering. An optional screened-Rutherford single-scattering model describes large-angle deflection.
- **Nuclear reactions of protons and alpha particles.** Cross sections and emission spectra computed with TALYS 2.24 for alpha particles (0.25–12 MeV) on isotopes from Li to Ru and protons (0.5–20 MeV) on isotopes from Li to Ca. Ejectile energies are sampled from tabulated quantile spectra with isotropic directions; residual excitation energy is emitted as continuum photons where data exist, and otherwise deposited locally.

## Variance reduction

Survival biasing, Russian roulette, weight windows (following the splitting and roulette rules of OpenMC, with the MAGIC method for window generation) and source biasing to a cone around an axis. Weight windows and the generator apply to neutrons and photons.

## Results

Mesh results are scored by particle type, energy group, reaction (MT number), current and effective dose. Dose uses the coefficients of ICRP Publication 116 with log–log interpolation. Summed results use stored covariances between particle types. Standard deviations are computed from batch statistics.

## Radioactive decay

Decay chains are read from an ENDF/B-VII.1 depletion chain file. Nuclide inventories are evolved with the Chebyshev rational approximation method (CRAM). Emission spectra of photons and neutrons are derived from the decay data and sampled in time.

## Geometry

Bodies are combinations of primitive solids (constructive solid geometry) represented by quadric and planar surfaces and organised in cell trees for fast location. Meshes for results are regular voxel grids.

## References

- P. K. Romano, N. E. Horelik, B. R. Herman, A. G. Nelson, B. Forget and K. Smith, "OpenMC: A state-of-the-art Monte Carlo code for research and development", *Annals of Nuclear Energy* 82, 90–97 (2015).
- S. Agostinelli et al., "Geant4—a simulation toolkit", *Nuclear Instruments and Methods A* 506, 250–303 (2003).
- International Commission on Radiological Protection, *Conversion Coefficients for Radiological Protection Quantities for External Radiation Exposures*, ICRP Publication 116, Ann. ICRP 40(2–5) (2010).
- A. J. Koning and D. Rochman, "Modern Nuclear Data Evaluation with the TALYS Code System", *Nuclear Data Sheets* 113, 2841 (2012).
- M. Pusa, "Rational approximations to the matrix exponential in burnup calculations", *Nuclear Science and Engineering* 169, 155–167 (2011).
- International Criticality Safety Benchmark Evaluation Project, *International Handbook of Evaluated Criticality Safety Benchmark Experiments*, NEA/NSC/DOC(95)03 (OECD Nuclear Energy Agency).
