"""Render three views with Xovium's native Kit bridge on isolated flat ground."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import numpy as np
from PIL import Image

root = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/"tools"))
from xovium_clouds import configure, usd_path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("prefix", type=Path)
parser.add_argument("--duration", type=int, default=30)
args = parser.parse_args()
prefix = args.prefix.resolve()
base = prefix/"simulation/isaac"
(root/"out").mkdir(exist_ok=True)
output = Path(tempfile.mkdtemp(prefix="isaac-", dir=root/"out"))
print("Captures",output,flush=True)
fixture = output/"flat.usda"
fixture.write_text(f"""#usda 1.0
(
    defaultPrim = "World"
    upAxis = "Z"
    metersPerUnit = 1
    subLayers = [@{usd_path(base/"worlds/dynamic.usda")}@]
)
over "World" {{
    def Cube "Ground" (prepend apiSchemas = ["PhysicsCollisionAPI"]) {{
        double size = 1
        double3 xformOp:translate = (0,0,-0.5)
        double3 xformOp:scale = (1800,1800,1)
        uniform token[] xformOpOrder = ["xformOp:translate", "xformOp:scale"]
    }}
}}
""")
env = dict(os.environ, XC_OUTPUT=str(output), XOVIUM_SESSION_LOG_DIR=str(output),
           PX4_INSTANCE="124", NATIVE_SDK=str(base/"sdk"), XOVIUM_WORLD="baylands",
           XOVIUM_VEHICLE="rc_cessna", XOVIUM_CLOUD_BASE="320", XOVIUM_CLOUD_HEIGHT="360")
command = ["bash",str(base/"bridge/run_isaac.sh"),"--world",str(fixture)]
configure(prefix,"isaac",command,[],env)
command.extend(["--headless","--no-terrain","--no-camera","--duration",str(args.duration),
                "--ext-folder",str(root/"tests/exts"),"--enable","xc.preview",
                "--report",str(output/"report.json")])
with (output/"kit.log").open("w") as log:
    subprocess.run(command, env=env, check=True, stdout=log, stderr=log, timeout=args.duration+300)
assert not json.loads((output/"report.json").read_text())["failed"]
images = {}
for name in ("below", "inside", "above"):
    images[name] = np.asarray(Image.open(output/(name+".png")).convert("RGB"),float)
    print(name, "mean RGB",images[name].mean(axis=(0,1)).round(2),
          "contrast",round(images[name][:,:,0].std(),2))
    assert images[name].mean()>70, "Render still loading. Warm the shader cache and retry."
for name in ("below","above"):
    assert images[name][:,:,0].std()>10, "No distinct clouds"
    assert images[name][:,:,0].std()>images["inside"][:,:,0].std(), "Expected lower visibility inside"
