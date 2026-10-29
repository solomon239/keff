#!/usr/bin/env bash
root="$(cd "$(dirname "$0")/../.." && pwd)"
data="${DATA71:-/tmp/nd/v71/h5_files}"
if [ ! -d "$data" ]; then
  echo "VERIFICATION skipped: no data in $data"
  exit 0
fi
log="$BUILD_DIR/verification_test.log"
"$BUILD_DIR/verification_test" "$data" "$root/tests/reference" > "$log" 2>&1
status=$?
grep -E "FAIL|^ok|VERIFICATION " "$log"
if [ $status -ne 0 ]; then echo "FAIL verification_test (see $log)"; fi
exit $status
