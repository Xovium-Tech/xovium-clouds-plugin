"""Per-session Xovium adapters. No persistent world or model edits."""
import os
from pathlib import Path
import shutil
import xml.etree.ElementTree as ET

GZ_SHARE = Path("/usr/share/gz")


def parameters(env):
    base = float(env.get("XOVIUM_CLOUD_BASE", "320"))
    height = float(env.get("XOVIUM_CLOUD_HEIGHT", "360"))
    quality = env.get("XOVIUM_CLOUD_QUALITY", "balanced")
    if not (1 <= base <= 30000 and 20 <= height <= 5000):
        raise ValueError("Cloud base must be 1..30000 m and height 20..5000 m")
    if quality not in ("lite", "balanced"):
        raise ValueError("Cloud quality must be lite or balanced")
    return base, height, quality == "lite"


def add_gazebo(world_file, destination, server, release, options):
    tree = ET.parse(world_file)
    world = tree.find("world")
    if world is None:
        raise ValueError(f"No world in {world_file}")
    # Adding a first SDF system suppresses Harmonic's default server config.
    # Preserve the actual installed PX4 systems when the world relies on it.
    if world.find("plugin") is None:
        for plugin in ET.parse(server).findall("./plugins/plugin"):
            if plugin.get("entity_type") != "world" or plugin.get("entity_name") not in ("*",world.get("name")):
                continue
            plugin.attrib.pop("entity_type")
            plugin.attrib.pop("entity_name")
            world.append(plugin)
    gui = world.find("gui")
    if gui is None:
        gui = ET.SubElement(world, "gui")
    if gui.find("plugin") is None:
        folder = "gz-sim8" if release == "harmonic" else "gz-sim"
        config = GZ_SHARE / folder / "gui/gui.config"
        contents = config.read_text().split("?>", 1)[-1]
        gui.extend(ET.fromstring("<root>"+contents+"</root>").findall("plugin"))
    for parent, filename, name in [(world, "libXoviumClouds.so", "xovium::Clouds"),
                                   (gui, "XoviumCloudsGui", "Clouds")]:
        if parent.find(f"./plugin[@filename='{filename}']") is not None:
            continue
        plugin = ET.SubElement(parent, "plugin", filename=filename, name=name)
        if parent is gui:
            props = ET.SubElement(plugin, "gz-gui")
            for key, kind, value in [("state","string","floating"),("width","double","1"),
                                     ("height","double","1"),("showTitleBar","bool","false")]:
                ET.SubElement(props, "property", key=key, type=kind).text = value
        for key, value in options.items():
            ET.SubElement(plugin, key).text = str(value)
    tree.write(destination, encoding="utf-8", xml_declaration=True)


def usd_path(path):
    value = str(Path(path).resolve(strict=True))
    if any(c in value for c in "@\n\r"):
        raise ValueError("Unsupported USD asset path")
    return value


def compose_usd(world, volume, target, base, height):
    target.write_text(f"""#usda 1.0
(
    defaultPrim = "World"
    upAxis = "Z"
    metersPerUnit = 1
    subLayers = [@{usd_path(volume)}@, @{usd_path(world)}@]
)
over "World" {{
    over "XoviumClouds" {{
        double3 xformOp:translate = (0, 0, {base})
        double3 xformOp:scale = (1, 1, {height / 360.})
    }}
}}
""")


def configure(prefix, name, command, user, env):
    base, height, lite = parameters(env)
    bundle = prefix / "tools/clouds"
    if name == "flightgear":
        # Also support a user-local extraction of the Ubuntu packages when
        # Xovium only provides the bridge. Prefer a configured system fgfs.
        fg = prefix / "tools/flightgear/usr"
        if ("FG_BINARY" not in env and not shutil.which("fgfs", path=env.get("PATH"))
                and (fg/"games/fgfs").is_file()):
            env["FG_BINARY"] = str(fg/"games/fgfs")
            env.setdefault("FG_ROOT",str(fg/"share/games/flightgear"))
            env["LD_LIBRARY_PATH"] = os.pathsep.join(filter(None,(
                str(fg/"lib/x86_64-linux-gnu"), env.get("LD_LIBRARY_PATH"))))
        # Xovium's bridge appends these after its performance preset.
        layer = "--prop:/environment/clouds/layer[0]/"
        feet = round((base+float(env.get("SIM_ALT", 0)))/.3048)
        args = ["--enable-clouds", "--enable-clouds3d", "--disable-real-weather-fetch",
                "--prop:bool:/environment/params/metar-updates-environment=false",
                "--prop:/sim/rendering/draw-mask/clouds=true", "--visibility=14000",
                "--prop:/sim/rendering/clouds3d-vis-range=6500",
                layer + "coverage=scattered", layer + f"elevation-ft={feet}",
                layer + f"thickness-ft={round(height/.3048)}", layer + "transition-ft=160"]
        env["FG_ARGS_ADD"] = " ".join([env.get("FG_ARGS_ADD", ""), *args]).strip()
    if name not in ("px4-gazebo", "isaac", "sih-view"):
        return
    folder = Path(env.get("XOVIUM_SESSION_LOG_DIR", prefix / "runtime/sessions")) / "clouds"
    folder.mkdir(parents=True, exist_ok=True)
    if name == "px4-gazebo":
        release = env["XOVIUM_SESSION_SIMULATOR"].removeprefix("gazebo-")
        if release not in ("jetty", "harmonic"):
            raise ValueError("Unknown Gazebo release")
        lib = bundle / "lib" / release
        for rel in ("libXoviumClouds.so", "libXoviumCloudsGui.so"):
            if not (lib / rel).is_file():
                raise ValueError(f"Missing cloud plugin {lib / rel}")
        filename = env["PX4_GZ_WORLD"]+".sdf"
        if Path(filename).name != filename:
            raise ValueError("Expected a PX4 world name")
        src = Path(env["PX4_GZ_WORLDS"]) / filename
        options = dict(base_m=base, thickness_m=height, samples=26 if lite else 40,
                       divisor=3 if lite else 2)
        add_gazebo(src, folder / filename, env["PX4_GZ_SERVER_CONFIG"], release, options)
        env["PX4_GZ_WORLDS"] = str(folder)
        for key in ("GZ_SIM_SYSTEM_PLUGIN_PATH","GZ_GUI_PLUGIN_PATH"):
            env[key] = os.pathsep.join(filter(None,(str(lib),env.get(key))))
        # Some Xovium installs expose OpenCV's bin directory only. Keep the
        # matching PX4 optical-flow system loadable in this Gazebo process.
        opencv = Path("/opt/opencv-4.9.0")
        if (str(opencv/"bin") in env.get("PATH","").split(os.pathsep)
                and (opencv/"lib/libopencv_video.so.409").is_file()
                and (Path(env.get("PX4_GZ_PLUGINS",""))/"libOpticalFlowSystem.so").is_file()):
            paths = [p for p in env.get("LD_LIBRARY_PATH","").split(os.pathsep) if p]
            if str(opencv/"lib") not in paths:
                env["LD_LIBRARY_PATH"] = os.pathsep.join([*paths,str(opencv/"lib")])
        return
    flag = "--world" if name == "isaac" else "--world-usd"
    # Preserve any explicit world supplied after Xovium's preset arguments.
    target = user if flag in user else command
    if flag not in target:
        raise ValueError(f"Missing {flag} in Xovium launcher")
    index = len(target) - target[::-1].index(flag)
    if index >= len(target):
        raise ValueError(f"Missing filename after {flag}")
    stage = folder / "world.usda"
    compose_usd(target[index], bundle / "isaac/clouds.usda", stage, base, height)
    target[index] = str(stage)
    if name == "isaac":
        command.extend(["--/rtx/materialDb/syncLoads=true", "--/rtx/translucency/enabled=true",
                        "--/rtx/pathtracing/fractionalCutoutOpacity=true"])
