#!/usr/bin/env bash
set -e
root="$(cd "$(dirname "$0")/.." && pwd)"
build="${BUILD_DIR:-$root/build}"
data71="${DATA71:-/tmp/nd/v71/h5_files}"
data80="${DATA80:-/tmp/nd/v80/h5_files}"
cmake -S "$root" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release >/dev/null
ninja -C "$build"
export QT_QPA_PLATFORM=xcb LIBGL_ALWAYS_SOFTWARE=1 MESA_GL_VERSION_OVERRIDE=3.3 MESA_GLSL_VERSION_OVERRIDE=330
cd "$build"
echo "--- geometry"; ./geometry_test | tail -1
echo "--- model"; ./model_test | tail -1
if [ -d "$data80" ]; then echo "--- transport (needs data)"; KEFF_TEST_DATA="$data80" ./transport_test | tail -1; fi
if [ -d "$data71/neutron" ]; then
  echo "--- thermal scattering (needs data)"
  python3 "$root/tools/make_synthetic_thermal.py" "$build/synthetic_thermal.h5"
  jeff="${DATAJEFF:-/tmp/nd/jeff/h5_files}"
  [ -d "$jeff" ] || jeff=""
  KEFF_TEST_THERMAL="$data71/neutron" KEFF_TEST_THERMAL_JEFF="$jeff" KEFF_TEST_THERMAL_SYNTH="$build/synthetic_thermal.h5" KEFF_TEST_DATA="$data71" ./thermal_test | grep -E "FAIL|THERMAL"
fi
if [ -d "$data71/photon" ]; then
  echo "--- photon physics (needs data)"
  KEFF_TEST_PHOTON="$data71/photon" KEFF_TEST_DATA="$data71" ./photon_test | grep -E "FAIL|PHOTON"
fi
if [ -d "$data71" ]; then
  echo "--- moving geometry (needs data)"
  KEFF_TEST_DATA="$data71" ./motion_test | grep -E "FAIL|MOTION"
fi
if [ -d "$data71" ]; then
  echo "--- tallies (needs data)"
  KEFF_TEST_DATA="$data71" ./tally_test | grep -E "FAIL|TALLY|voxel"
fi
echo "--- behavior"; xvfb-run -a -s "-screen 0 1700x1000x24" ./ui_behavior 2>&1 | grep -E "FAIL|BEHAVIOR"
echo "--- smoke"; xvfb-run -a -s "-screen 0 1700x1000x24" ./ui_smoke 2>&1 | tail -1
echo "--- window at 150% scaling"; QT_SCALE_FACTOR=1.5 xvfb-run -a -s "-screen 0 2000x1200x24" ./ui_window 2>&1 | grep -E "FAIL|WINDOW"
echo "--- window at minimum size"; KEFF_W=1100 KEFF_H=660 xvfb-run -a -s "-screen 0 1920x1080x24" ./ui_window 2>&1 | grep -E "FAIL|WINDOW"
if [ -d "$data71" ]; then echo "--- end-to-end run in the UI (needs data)"; KEFF_TEST_DATA="$data71" xvfb-run -a -s "-screen 0 1600x1000x24" ./ui_run 2>&1 | grep -E "^k =|CUTAWAY|minimum size"; fi
if [ -d "$data71" ]; then
  echo "--- particle and energy selection in the results viewer (needs data)"
  KEFF_TEST_DATA="$data71" xvfb-run -a -s "-screen 0 1700x1000x24" ./ui_results 2>&1 | grep -E "FAIL|RESULTS UI"
  echo "--- transient results in the UI (needs data)"
  KEFF_TEST_DATA="$data71" xvfb-run -a -s "-screen 0 1700x1000x24" ./ui_transient 2>&1 | grep -E "FAIL|TRANSIENT"
fi
for extra in "$root"/tools/tests.d/*.sh; do
  [ -e "$extra" ] || continue
  echo "--- $(basename "$extra" .sh)"
  BUILD_DIR="$build" DATA71="$data71" DATA80="$data80" bash "$extra"
done
echo "OpenMC photon comparison (optional, needs tools/build_openmc_reference.sh):"
echo "  python3 $root/tools/compare_photon_openmc.py"
echo "  python3 $root/tools/compare_k_openmc.py"
echo "  python3 $root/tools/compare_time_openmc.py"
echo "Benchmarks (optional, 20000 particles x 220 batches):"
echo "  $build/benchmark $data71 godiva 20000 220 40"
echo "  $build/benchmark $data80 jezebel 20000 220 40"
