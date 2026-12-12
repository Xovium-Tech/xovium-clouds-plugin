from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch as override
import xml.etree.ElementTree as ET

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"tools"))
from install import patch
from xovium_clouds import configure, parameters


class Sessions(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.env = {"XOVIUM_SESSION_LOG_DIR": str(self.root / "flight")}

    def test_patch_reversible(self):
        file = self.root / "session-model.py"
        original = "def launch():\n    os.execvpe(command[0], [*command, *user], env)\n"
        file.write_text(original)
        patch(file)
        patch(file)
        self.assertEqual(file.read_text().count("from xovium_clouds"),1)
        patch(file, remove=True)
        self.assertEqual(file.read_text(), original)

    def test_world(self):
        # A machine with either release installed can test both layouts.
        self.enterContext(override("xovium_clouds.GZ_SHARE", self.root))
        for folder in ("gz-sim","gz-sim8"):
            gui = self.root / folder / "gui/gui.config"
            gui.parent.mkdir(parents=True)
            gui.write_text('<?xml version="1.0"?><window/><plugin filename="MinimalScene"/>')
        src = self.root / "world.sdf"
        server = self.root / "server.config"
        server.write_text('<server_config><plugins><plugin name="sensors" filename="sensor" '
                          'entity_name="*" entity_type="world"/></plugins></server_config>')
        for release in ("harmonic","jetty"):
            for plugins in ("",'<plugin filename="myterrain" name="terrain"/>'):
                lib = self.root / "tools/clouds/lib" / release
                lib.mkdir(parents=True,exist_ok=True)
                for name in ("libXoviumClouds.so","libXoviumCloudsGui.so"):
                    (lib/name).touch()
                src.write_text(f'<sdf><world name="world">{plugins}<model name="existing"/></world></sdf>')
                original = src.read_bytes()
                env = dict(self.env, PX4_GZ_WORLDS=str(self.root), PX4_GZ_WORLD="world",
                           PX4_GZ_SERVER_CONFIG=str(server), XOVIUM_CLOUD_QUALITY="lite",
                           XOVIUM_SESSION_SIMULATOR="gazebo-"+release,
                           GZ_SIM_SYSTEM_PLUGIN_PATH="/previous")
                configure(self.root,"px4-gazebo",[],[],env)
                self.assertEqual(src.read_bytes(),original)
                self.assertEqual(env["GZ_SIM_SYSTEM_PLUGIN_PATH"],str(lib)+":/previous")
                dst = ET.parse(Path(env["PX4_GZ_WORLDS"]) / src.name)
                world = dst.find("world")
                self.assertIsNotNone(world.find("model"))
                self.assertEqual([x.get("name") for x in world.findall("plugin")],
                                 ["terrain" if plugins else "sensors","xovium::Clouds"])
                self.assertIsNotNone(world.find("gui/plugin[@filename='MinimalScene']"))
                for path in ("plugin[@name='xovium::Clouds']", "gui/plugin[@filename='XoviumCloudsGui']"):
                    self.assertEqual(world.findtext(path+"/samples"),"26")
                    self.assertEqual(world.findtext(path+"/divisor"),"3")

    def test_isaac(self):
        isaac = self.root / "tools/clouds/isaac"
        isaac.mkdir(parents=True)
        (isaac/"clouds.usda").touch()
        src = self.root / "test world.usda"
        src.write_text("#usda 1.0\n")
        for name, flag in [("sih-view","--world-usd"),("isaac","--world")]:
            cmd = ["bash","sim.sh",flag,"preset"]
            user = [flag,str(src),"--headless"]
            configure(self.root,name,cmd,user,self.env)
            self.assertEqual(src.read_text(),"#usda 1.0\n")
            self.assertIn("@"+str(src)+"@", Path(user[1]).read_text())
            self.assertEqual(user[2],"--headless")
            self.assertEqual("--/rtx/translucency/enabled=true" in cmd, name=="isaac")
            self.assertEqual("--/rtx/materialDb/syncLoads=true" in cmd, name=="isaac")

    def test_flightgear(self):
        env = dict(self.env, FG_ARGS_ADD="--camera=front", SIM_ALT="280")
        configure(self.root,"flightgear",[],[],env)
        self.assertIn("--camera=front",env["FG_ARGS_ADD"])
        self.assertIn("elevation-ft=1969",env["FG_ARGS_ADD"])
        self.assertIn("--enable-clouds3d",env["FG_ARGS_ADD"])
        fg = self.root / "tools/flightgear/usr/games/fgfs"
        fg.parent.mkdir(parents=True)
        fg.touch()
        env = dict(self.env, PATH="")
        configure(self.root,"flightgear",[],[],env)
        self.assertEqual(env["FG_BINARY"],str(fg))
        env = dict(self.env, FG_BINARY="/custom", PATH="")
        configure(self.root,"flightgear",[],[],env)
        self.assertEqual(env["FG_BINARY"],"/custom")

    def test_invalid(self):
        for value in ("nan","inf","0","-1","bad","90000"):
            with self.assertRaises(ValueError):
                parameters({"XOVIUM_CLOUD_BASE":value})

    def test_no_renderer(self):
        saved = self.env.copy()
        configure(self.root,"sih-px4",[],[],self.env)
        self.assertEqual(saved, self.env)
        self.assertFalse((self.root/"flight").exists())


if __name__ == "__main__":
    unittest.main()
