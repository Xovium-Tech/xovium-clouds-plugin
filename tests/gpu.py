"""Log per-process VRAM during cloud_flight on an NVIDIA Linux host."""
import ctypes as c
from pathlib import Path
import subprocess
import sys
import time


class Process(c.Structure):
    _fields_ = [("pid", c.c_uint), ("memory", c.c_ulonglong),
                ("gpu", c.c_uint), ("compute", c.c_uint)]


nv = c.CDLL("libnvidia-ml.so.1")
device = c.c_void_p()
if nv.nvmlInit_v2() or nv.nvmlDeviceGetHandleByIndex_v2(0, c.byref(device)):
    raise RuntimeError("NVML device 0 unavailable")
processes = (Process * 128)()
start = time.monotonic()
with Path("flight.log").open("w") as log, Path("gpu.csv").open("w") as trace:
    print("seconds,MiB",file=trace)
    with subprocess.Popen(["./cloud_flight", *sys.argv[1:]],stdout=log,stderr=log) as proc:
        while proc.poll() is None:
            count = c.c_uint(len(processes))
            if nv.nvmlDeviceGetGraphicsRunningProcesses_v3(device,c.byref(count),processes) == 0:
                for p in processes[:count.value]:
                    if p.pid == proc.pid:
                        print(f"{time.monotonic()-start:.3f},{p.memory/1048576:.2f}",file=trace,flush=True)
            time.sleep(.25)
nv.nvmlShutdown()
sys.exit(proc.returncode)
