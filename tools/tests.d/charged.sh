set -e
photon="$DATA71/photon"
if [ ! -f "$photon/Au.h5" ] || [ ! -f "$photon/Si.h5" ] || [ ! -f "$photon/Na.h5" ] || [ ! -f "$DATA71/neutron/Li7.h5" ]; then
  bash "$(dirname "$0")/../fetch_test_data.sh" "$(dirname "$(dirname "$DATA71")")" >/dev/null 2>&1 || true
fi
if [ ! -f "$photon/Au.h5" ] || [ ! -f "$photon/Na.h5" ] || [ ! -f "$DATA71/neutron/Li7.h5" ]; then
  echo "FAIL: CHARGED needs the Au and Si photon files (tools/fetch_test_data.sh)"
  exit 1
fi
out=$(KEFF_TEST_PHOTON="$photon" KEFF_TEST_DATA="$DATA71" "$BUILD_DIR/electron_test") || { echo "$out" | grep -E "FAIL|CHARGED"; exit 1; }
echo "$out" | grep -E "FAIL|CHARGED|largest deviation|Hanson|Berger|deposited"
ions=$(KEFF_TEST_PHOTON="$photon" KEFF_TEST_DATA="$DATA71" "$BUILD_DIR/ion_test") || { echo "$ions" | grep -E "FAIL|CHARGED"; exit 1; }
echo "$ions" | grep -E "FAIL|CHARGED|largest|left out|projected|source|effective"
rx=$(KEFF_TEST_PHOTON="$photon" KEFF_TEST_DATA="$DATA71" "$BUILD_DIR/reaction_test") || { echo "$rx" | grep -E "FAIL|CHARGED"; exit 1; }
echo "$rx" | grep -E "FAIL|CHARGED|thick-target|within|neutrons per|reaction energy"
export QT_QPA_PLATFORM=xcb LIBGL_ALWAYS_SOFTWARE=1 MESA_GL_VERSION_OVERRIDE=3.3 MESA_GLSL_VERSION_OVERRIDE=330
ui=$(KEFF_TEST_DATA="$DATA71" xvfb-run -a -s "-screen 0 1700x1000x24" "$BUILD_DIR/ui_electron" 2>&1) || { echo "$ui" | grep -E "FAIL|CHARGED"; exit 1; }
echo "$ui" | grep -E "FAIL|CHARGED"
