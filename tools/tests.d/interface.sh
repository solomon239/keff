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
run units_test ./units_test
run outline_test ./outline_test
run crash_test env QT_QPA_PLATFORM=offscreen ./crash_test
run library_test env KEFF_TEST_DATA="$DATA71" KEFF_TEST_DATA80="$DATA80" ./library_test
run ui_units $X "-screen 0 1700x1000x24" ./ui_units
if [ -d "$DATA71" ]; then
  run ui_results_view env KEFF_TEST_DATA="$DATA71" $X "-screen 0 1700x1000x24" ./ui_results_view
  run ui_screens env KEFF_TEST_DATA="$DATA71" KEFF_TEST_DATA80="$DATA80" $X "-screen 0 1700x1000x24" ./ui_screens
  run ui_results_view_150 env QT_SCALE_FACTOR=1.5 KEFF_TAG=interface_150 KEFF_W=1400 KEFF_H=800 KEFF_TEST_DATA="$DATA71" $X "-screen 0 2200x1300x24" ./ui_results_view
  run ui_screens_150 env QT_SCALE_FACTOR=1.5 KEFF_TAG=interface_150 KEFF_W=1400 KEFF_H=800 KEFF_TEST_DATA="$DATA71" KEFF_TEST_DATA80="$DATA80" $X "-screen 0 2200x1300x24" ./ui_screens
  run ui_results_view_min env KEFF_TAG=interface_min KEFF_W=1100 KEFF_H=660 KEFF_TEST_DATA="$DATA71" $X "-screen 0 1920x1080x24" ./ui_results_view
  run ui_screens_min env KEFF_TAG=interface_min KEFF_W=1100 KEFF_H=660 KEFF_TEST_DATA="$DATA71" KEFF_TEST_DATA80="$DATA80" $X "-screen 0 1920x1080x24" ./ui_screens
fi
exit $status
