"""Kit test extension. Move a temporary camera through the cloud layer."""
import os
from pathlib import Path
import omni.ext
import omni.kit.app
from omni.kit.viewport.utility import get_active_viewport, capture_viewport_to_file
import omni.usd
from pxr import UsdGeom, Gf, Usd


class Main(omni.ext.IExt):
    def on_startup(self, ext_id):
        self.counter = 0
        self.captures = []
        stream = omni.kit.app.get_app().get_update_event_stream()
        self.sub = stream.create_subscription_to_pop(self.on_update, name="Cloud check")

    def on_update(self, event):
        stage = omni.usd.get_context().get_stage()
        vp = get_active_viewport()
        if not stage or not vp or not stage.GetPrimAtPath("/World/XoviumClouds/Volume"):
            return
        self.counter += 1
        cameras = {320: (-780,-850,150), 380: (-90,0,410), 450: (-850,500,1300)}
        if self.counter in cameras:
            with Usd.EditContext(stage, stage.GetSessionLayer()):
                prim = UsdGeom.Camera.Define(stage, "/World/CheckCam")
                prim.CreateFocalLengthAttr(13)
                prim.CreateClippingRangeAttr(Gf.Vec2f(.1,14000.))
                matrix = Gf.Matrix4d()
                matrix.SetLookAt(Gf.Vec3d(*cameras[self.counter]), Gf.Vec3d(0,0,430), Gf.Vec3d(0,0,1))
                UsdGeom.Xformable(prim).MakeMatrixXform().Set(matrix.GetInverse())
                vp.camera_path = "/World/CheckCam"
        names = {370: "below", 430: "inside", 515: "above"}
        if self.counter in names:
            path = Path(os.environ["XC_OUTPUT"]) / (names[self.counter]+".png")
            self.captures.append(capture_viewport_to_file(vp, str(path)))

    def on_shutdown(self):
        self.sub = None
        self.captures.clear()
