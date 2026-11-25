set -u
status=0
export QT_QPA_PLATFORM=xcb LIBGL_ALWAYS_SOFTWARE=1 MESA_GL_VERSION_OVERRIDE=3.3 MESA_GLSL_VERSION_OVERRIDE=330
cd "$BUILD_DIR"
run() {
  name="$1"; shift
  out="$("$@" 2>&1)" || status=1
  echo "$out" | grep -E "FAIL|PASSED"
  if ! echo "$out" | grep -q "PASSED"; then echo "FAIL: $name did not report PASSED"; status=1; fi
}
X='xvfb-run -a -s'
run tutorial_steps_test env QT_QPA_PLATFORM=offscreen ./tutorial_steps_test
run tutorial_schema_test env QT_QPA_PLATFORM=offscreen ./tutorial_schema_test
if [ -d "$DATA71/photon" ]; then
  run tutorial_solutions_test env QT_QPA_PLATFORM=offscreen KEFF_TEST_DATA="$DATA71" KEFF_TEST_PHOTON="$DATA71/photon" ./tutorial_solutions_test "$DATA71"
  run rutherford_test env QT_QPA_PLATFORM=offscreen KEFF_TEST_DATA="$DATA71" KEFF_TEST_PHOTON="$DATA71/photon" ./rutherford_test
  run ui_tutorial env KEFF_TAG=tutorial KEFF_W=1400 KEFF_H=800 KEFF_TEST_DATA="$DATA71" $X "-screen 0 1920x1080x24" ./ui_tutorial
  run ui_tutorial_150 env QT_SCALE_FACTOR=1.5 KEFF_TAG=tutorial_150 KEFF_W=1400 KEFF_H=800 KEFF_TEST_DATA="$DATA71" $X "-screen 0 2200x1300x24" ./ui_tutorial
  run ui_tutorial_min env KEFF_TAG=tutorial_min KEFF_W=1100 KEFF_H=660 KEFF_TEST_DATA="$DATA71" $X "-screen 0 1920x1080x24" ./ui_tutorial
fi
exit $status
