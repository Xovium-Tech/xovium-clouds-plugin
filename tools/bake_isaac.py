"""Bake the same density field for real-time USD viewers as a single textured mesh."""
import sys
from pathlib import Path
import numpy as np
from PIL import Image
from weather import field, lighting, N, Z, HEIGHT, TILE


def patches(alpha):
    """Leave empty air out of the ray tracing acceleration structure."""
    h,w = alpha.shape
    step = 32 if h == N else 16
    for y in range(0,h,step):
        y1 = min(h, y+step)
        for x in range(0,w,step):
            x1 = min(w, x+step)
            if alpha[max(0,y-1):y1+1,max(0,x-1):x1+1].max() > .012:
                yield ((x,y), (x1,y), (x1,y1), (x,y1))


# Horizontal and vertical cross-sections share a single texture. Sample three
# orientations so the cloud has depth even when looking straight up or down.
def bake(folder):
    folder.mkdir(exist_ok=True, parents=True)
    raw = np.roll(field(), N//2, axis=(1, 2))
    density = np.clip((raw-.29)*1.6, 0, 1)
    fade = np.clip((1-np.abs(np.linspace(-1,1,N)))*9, 0, 1)
    density *= fade[None,:,None]*fade[None,None,:]
    sun = lighting(density)**1.35
    altitude = np.arange(Z)[:,None,None]/Z
    rgb = np.stack((.11+.17*altitude+.72*sun, .15+.21*altitude+.64*sun,
                    .23+.27*altitude+.50*sun),axis=-1)

    pad = 2
    width, height = 4*(N+pad*2), 4*(N+pad*2)+20*(Z+pad*2)
    atlas = np.zeros((height,width,4), np.uint8)
    vertices, uv = [], []
    sizes = np.array([TILE,TILE,HEIGHT])
    for axis, count in [(2,16), (0,40), (1,40)]:
        a,b = [k for k in range(3) if k!=axis]
        for i in range(count):
            frac = (i+.5)/count
            idx = int(frac*density.shape[2-axis])
            rho = density.take(idx, axis=2-axis)
            # Weight the horizontal slices most strongly. Taper the vertical
            # slices at the edges of the layer so they vanish at cloud top.
            if axis == 2:
                optical = .013 * rho
            else:
                optical = .0019 * rho * np.sin(np.pi*altitude[:,:,0])
            alpha = 1-np.exp(-optical*sizes[axis]/count)
            light = rgb.take(idx,axis=2-axis)
            h,w = alpha.shape
            x = i%4*(N+2*pad)+pad
            row = i//4 + (10 if axis==1 else 0)
            y = row*(h+2*pad)+pad + (4*(N+2*pad) if axis!=2 else 0)
            atlas[y:y+h,x:x+w,:3] = np.round(light*255)
            atlas[y:y+h,x:x+w,3] = np.round(alpha*255)
            for quad in patches(alpha):
                for u,v in quad:
                    p = np.zeros(3)
                    p[a], p[b], p[axis] = u/w,v/h,frac
                    vertices.append(tuple((p*sizes-[TILE/2,TILE/2,0]).round(3).tolist()))
                    uv.append((round((x+u)/width,7),round((y+v)/height,7)))
    print("Cloud mesh quads",len(vertices)//4)
    Image.fromarray(atlas[::-1,:,:3]).save(folder/"cumulus.png")
    Image.fromarray(atlas[::-1,:,3]).convert("RGB").save(folder/"mask.png")
    (folder/"slices.usda").write_text(f"""#usda 1.0
over "World" {{
    over "XoviumClouds" {{
        def Mesh "Volume" (prepend apiSchemas = ["MaterialBindingAPI"]) {{
            uniform token subdivisionScheme = "none"
            uniform bool doubleSided = true
            rel material:binding = </World/XoviumClouds/Cumulus>
            point3f[] points = {vertices}
            int[] faceVertexCounts = {[4]*(len(vertices)//4)}
            int[] faceVertexIndices = {list(range(len(vertices)))}
            texCoord2f[] primvars:st = {uv} (interpolation = "vertex")
        }}
    }}
}}
""")


if __name__ == "__main__":
    bake(Path(sys.argv[1]))
