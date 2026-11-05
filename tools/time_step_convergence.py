import math
import os
import subprocess
import sys

CASE = os.environ.get("KEFF_MOTION_CASE", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "motion_case"))
DATA = os.environ.get("KEFF_TEST_DATA", "/tmp/nd/v71/h5_files")


def run(steps, particles, batches, inactive, start, delta, t_end):
    out = subprocess.run([CASE, DATA, str(particles), str(batches), str(inactive), "7", str(steps), str(start), str(delta), str(t_end), "1"], capture_output=True, text=True)
    if out.returncode != 0:
        print(out.stdout, out.stderr)
        sys.exit(1)
    return [(float(p[2]), float(p[3]), float(p[4])) for p in (l.split() for l in out.stdout.splitlines()) if p[0] == "kstep"]


def main():
    particles = int(sys.argv[1]) if len(sys.argv) > 1 else 5000
    batches = int(sys.argv[2]) if len(sys.argv) > 2 else 50
    inactive = int(sys.argv[3]) if len(sys.argv) > 3 else 15
    start, delta, t_end = 44.0, -28.0, 8.0
    previous = None
    for steps in (2, 4, 8, 16):
        rows = run(steps, particles, batches, inactive, start, delta, t_end)
        mean = sum(k for _, k, _ in rows) / steps
        err = math.sqrt(sum(e * e for _, _, e in rows)) / steps
        last = rows[-1]
        print(f"steps {steps:2d}: time-averaged k {mean:.5f} +- {err:.5f}   last step (t = {last[0]:.3f} s) k {last[1]:.5f} +- {last[2]:.5f}")
        if previous:
            d = mean - previous[0]
            print(f"          change from {previous[2]} steps: {d * 1e5:+.0f} pcm ({d / math.hypot(err, previous[1]):+.2f} sigma)")
        previous = (mean, err, steps)


main()
