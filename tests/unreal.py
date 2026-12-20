"""Start the paired UE and PX4 processes offscreen and capture the views below and above the layer."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import numpy as np
from PIL import Image

prefix = Path(sys.argv[1]).resolve()
out = Path(__file__).resolve().parents[1] / "out"
out.mkdir(exist_ok=True)
folder = Path(tempfile.mkdtemp(prefix="unreal-",dir=out))
print("Captures",folder,flush=True)
# UE runs one DEFER per frame. Allow terrain and aircraft to spawn before
# capturing the viewport and quit after the screenshot has been saved.
commands = ",".join("DEFER "*frame+cmd for frame,cmd in [
    (0, "r.LockView 0 0 7000 30 55 0"),
    (330, f"Shot filename={folder/'below.png'} -nosuffix"),
    (350, "r.LockView 0 0 98000 -25 55 0"),
    (400, f"Shot filename={folder/'above.png'} -nosuffix"),
    (430, "quit")])

env = dict(os.environ, PX4_INSTANCE="8", XOVIUM_CLOUD_BASE="320",
           XOVIUM_CLOUD_HEIGHT="360", XOVIUM_CLOUD_QUALITY="balanced")
with (folder/"run.log").open("w") as log:
    status = subprocess.run(["timeout","--signal=INT","--kill-after=16","90",
                             prefix/"scripts/run-clouds.sh", "unreal-engine", "--model", "cessna",
                             "--no-qgc", "--no-router", "--output", "files","--","--offscreen",
                             "--","-ResX=960","-ResY=540","-NoSplash","-NoTelemetry","-NoAnalytics",
                             "-ExecCmds="+commands],env=env,stdout=log,stderr=log)
if status.returncode:
    raise RuntimeError(f"Unreal exited {status.returncode}. See {folder/'run.log'}")
run = (folder/"run.log").read_text()
logs = Path(next(line[6:] for line in run.splitlines() if line.startswith("Logs: ")))
print("Session",logs)
assert "[XoviumClouds] Volumetric cloud layer registered" in (logs/"unreal-engine.log").read_text()
assert "Startup script returned successfully" in (logs/"unreal-px4.log").read_text()
for view in ("below", "above"):
    assert (folder/(view+".png")).stat().st_size>10000, "Check offscreen render"
# A clear sky has a vertical gradient but very little horizontal contrast.
sky = np.array(Image.open(folder/"below.png"))[:300,:,0]
contrast = np.median(sky.std(axis=1))
print("Median sky row contrast",round(contrast,2))
assert contrast > 12, "No distinct clouds in the sky"
