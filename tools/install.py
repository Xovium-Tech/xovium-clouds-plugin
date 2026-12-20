#!/usr/bin/env python3
"""Install the private add-on in an existing Xovium runtime."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
HOOK = '''    if env.get("XOVIUM_CLOUDS") == "1":
        from xovium_clouds import configure
        configure(prefix, name, command, user, env)
'''
EXEC = "    os.execvpe(command[0], [*command, *user], env)"


def patch(path, remove=False):
    src = path.read_text()
    if src.count(EXEC) != 1:
        raise ValueError(f"Unrecognized Xovium launcher {path}")
    new = src.replace(HOOK, "")
    if not remove:
        new = new.replace(EXEC, HOOK+EXEC)
    if src == new:
        return
    compile(new, str(path), "exec")
    with tempfile.NamedTemporaryFile("w", dir=path.parent, delete=False) as out:
        out.write(new)
    shutil.copymode(path, out.name)
    os.replace(out.name, path)


def install(args):
    prefix = args.prefix.resolve(strict=True)
    lib = prefix / "scripts/lib"
    target = prefix / "tools/clouds"
    session = lib / "session-model.py"
    if not (prefix/"state.json").exists() or not session.is_file():
        raise ValueError("Expected an installed Xovium prefix")
    if args.remove_hook:
        patch(session, remove=True)
        return
    target.mkdir(parents=True,exist_ok=True)
    for distro in args.gazebo:
        build = ROOT / ("build-"+distro)
        subprocess.run(["cmake","-S",ROOT,"-B",build,"-DGZ_DISTRO="+distro,
                        "-DCMAKE_BUILD_TYPE=Release"], check=True)
        subprocess.run(["cmake","--build",build,"-j4"], check=True)
        subprocess.run(["cmake","--install",build,"--prefix",target], check=True)
    if args.isaac:
        subprocess.run([sys.executable,ROOT/"tools/bake_isaac.py",target/"isaac"], check=True)
        shutil.copy2(ROOT/"isaac/clouds.usda",target/"isaac")
        shutil.copy2(ROOT/"isaac/XoviumCumulus.mdl",target/"isaac")
    if args.unreal:
        subprocess.run([ROOT/"tools/unreal.sh",prefix], check=True)
    shutil.copy2(ROOT/"tools/xovium_clouds.py", lib)
    patch(session)
    shutil.copy2(ROOT/"tools/run-clouds.sh",prefix/"scripts")
    print("Cloud launcher installed at",prefix/"scripts/run-clouds.sh")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefix", type=Path)
    parser.add_argument("--gazebo", nargs="+", choices=("harmonic","jetty"), default=[])
    parser.add_argument("--isaac", action="store_true")
    parser.add_argument("--unreal", action="store_true")
    parser.add_argument("--remove-hook", action="store_true")
    install(parser.parse_args())
