#!/usr/bin/env bash
status=0
if [ -d "$DATA71" ]; then
  out=$(KEFF_TEST_DATA="$DATA71" "$BUILD_DIR/quasistatic_test" 2>&1) || status=1
  echo "$out" | grep -E "FAIL|TIMEDEP QUASI"
  out=$(KEFF_TEST_DATA="$DATA71" "$BUILD_DIR/decay_test" 2>&1) || status=1
  echo "$out" | grep -E "FAIL|TIMEDEP DECAY"
  out=$(KEFF_TEST_DATA="$DATA71" xvfb-run -a -s "-screen 0 1700x1000x24" "$BUILD_DIR/ui_decay" 2>&1) || status=1
  echo "$out" | grep -E "FAIL|TIMEDEP UI"
else
  out=$("$BUILD_DIR/decay_test" 2>&1) || status=1
  echo "$out" | grep -E "FAIL|TIMEDEP DECAY"
fi
exit $status
