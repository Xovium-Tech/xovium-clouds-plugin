"""Start FlightGear locally and read the cloud properties after weather initialization."""
import os
from pathlib import Path
import shlex
import socket
import subprocess
import sys
import time
import tempfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from xovium_clouds import configure

env = dict(os.environ,SIM_ALT="0",XOVIUM_CLOUD_BASE="320")
configure(Path(sys.argv[1] if len(sys.argv)>1 else ".").resolve(),"flightgear",[],[],env)
properties = ["/sim/rendering/clouds3d-enable","/sim/rendering/draw-mask/clouds",
              "/environment/clouds/layer[0]/coverage",
              "/environment/clouds/layer[0]/elevation-ft",
              "/environment/clouds/layer[0]/thickness-ft",
              "/sim/rendering/clouds3d-vis-range"]
with tempfile.TemporaryDirectory() as work:
    env.update(FG_HOME=work)
    cmd = [env.get("FG_BINARY","fgfs"), "--aircraft=ufo", "--disable-sound", "--disable-terrasync",
           "--disable-ai-traffic", "--disable-ai-models", "--disable-splash-screen",
           "--geometry=640x480", "--lat=37.6", "--lon=-122.3", "--altitude=600",
           "--telnet=socket,bi,5,127.0.0.1,19472,tcp", "--timeofday=noon",
           "--disable-clouds", "--disable-clouds3d", "--prop:/sim/rendering/draw-mask/clouds=false",
           *shlex.split(env["FG_ARGS_ADD"])]
    proc = subprocess.Popen(cmd, env=env)
    try:
        until = time.monotonic() + 45
        while proc.poll() is None and time.monotonic()<until:
            try:
                connection = socket.create_connection(("127.0.0.1",19472),timeout=2)
                break
            except OSError:
                time.sleep(.5)
        else:
            raise RuntimeError("FlightGear did not start")
        with connection:
            time.sleep(6)
            connection.settimeout(15)
            connection.sendall(("data\r\n"+"".join("get "+key+"\r\n" for key in properties)).encode())
            stream = connection.makefile("rb")
            values = [stream.readline().decode().strip() for key in properties]
            print(dict(zip(properties,values)),flush=True)
            assert values[0:2] == ["true","true"] and values[2] == "scattered"
            assert abs(float(values[3])-1050)<5 and abs(float(values[4])-1181)<5
    finally:
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=8)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
