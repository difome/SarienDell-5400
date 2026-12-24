#!/usr/bin/env python3
"""Linux-only comparison. Read sysfs and run a bounded CPU workload."""
import os
import shutil
import subprocess
import sys
from pathlib import Path

def load(cpu):
    import time
    os.sched_setaffinity(0, {cpu})
    end = time.monotonic() + 9
    while time.monotonic() < end:
        sum(range(2000))

def main():
    if not sys.platform.startswith("linux"):
        sys.exit("Run under native Linux on the laptop.")
    root = Path("/sys/devices/system/cpu")
    for key in ("intel_pstate/status", "intel_pstate/no_turbo",
                "cpu0/cpufreq/scaling_driver", "cpu0/cpufreq/scaling_governor",
                "cpu0/cpufreq/energy_performance_preference",
                "cpu0/cpufreq/scaling_max_freq"):
        p = root / key
        print(key, p.read_text().strip() if p.exists() else "unavailable", flush=True)
    if "--load" not in sys.argv:
        return
    tool = shutil.which("turbostat")
    if not tool or os.geteuid():
        sys.exit("Load measurement requires turbostat and root permissions.")
    subprocess.run([tool, "--quiet", "--interval", "1", "--show",
                    "CPU,Busy%,Bzy_MHz,CoreTmp,PkgTmp,PkgWatt",
                    sys.executable, str(Path(__file__).resolve()), "--workers"], check=True)

if __name__ == "__main__":
    if sys.argv[1:] == ["--workers"] and sys.platform.startswith("linux"):
        from multiprocessing import Process
        workers = [Process(target=load, args=(i,)) for i in sorted(os.sched_getaffinity(0))[:8]]
        for w in workers:
            w.start()
        for w in workers:
            w.join()
        sys.exit(int(any(w.exitcode for w in workers)))
    main()
