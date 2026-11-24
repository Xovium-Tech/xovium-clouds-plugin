"""Run an isolated gz sim process and verify both RGB feeds over Gazebo Transport."""
import os
from pathlib import Path
import signal
import subprocess
import sys
import time
import numpy as np

release = sys.argv[1]
os.environ.update(GZ_IP="127.0.0.1", GZ_PARTITION=f"clouds_{os.getpid()}")
if release == "harmonic":
    from gz.transport13 import Node
    from gz.msgs10.image_pb2 import Image
elif release == "jetty":
    from gz.transport import Node
    from gz.msgs.image_pb2 import Image
else:
    raise ValueError(release)

root = Path(__file__).resolve().parents[1]
build = root / ("build-" + release)
cmd = [root / "tools/demo.sh", release, "-v", "3"]
gui = "--gui" in sys.argv
if not gui:
    cmd.append("-s")
node = Node()
data = {"front": [], "down": []}
first = {}


def receive(topic, msg):
    if topic not in first:
        first[topic] = np.frombuffer(msg.data, np.uint8).reshape((msg.height,msg.width,3)).copy()
    data[topic].append(time.monotonic())


for key in data:
    node.subscribe(Image, "/clouds/"+key, lambda msg, key=key: receive(key, msg))
log = build / ("gui.log" if gui else "server.log")
with log.open("w") as stream:
    proc = subprocess.Popen(cmd, start_new_session=True, stdout=stream, stderr=stream)
    try:
        until = time.monotonic()+30
        while min(map(len,data.values())) < 160 and proc.poll() is None and time.monotonic()<until:
            time.sleep(.1)
        if proc.poll() is not None:
            raise RuntimeError(f"Exited with {proc.returncode}, see {log}")
    finally:
        if proc.poll() is None:
            os.killpg(proc.pid,signal.SIGINT)
            try:
                proc.wait(timeout=12)
            except subprocess.TimeoutExpired:
                os.killpg(proc.pid,signal.SIGKILL)
                proc.wait()
                raise
for key, times in data.items():
    if len(times)<160:
        raise RuntimeError(f"Got {len(times)} {key} frames. See {log}")
    rate = (len(times)-31)/(times[-1]-times[30])
    print(release, key, len(times), "frames", round(rate,2), "Hz", "range",np.ptp(first[key]))
    assert rate>20
    assert np.ptp(first[key])>40
assert first["front"].mean() > first["down"].mean() + 10
text = log.read_text()
assert text.count("[XoviumClouds] Rendering") >= (2 if gui else 1), log
assert "Segmentation fault" not in text and "Disabled:" not in text
