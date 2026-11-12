"""Bake a periodic, lit cumulus field. No runtime noise generation or network I/O."""
import sys
import zlib
from pathlib import Path
import numpy as np

N, Z, TILE, HEIGHT = 256, 40, 4800, 360
DETAIL = 64


def noise(rng, shape, cells):
    """Tricubic-smoothed value noise on a torus, stored in ZYX order."""
    a = rng.uniform(-1, 1, cells).astype(np.float32)
    for axis, (count, samples) in enumerate(zip(cells, shape)):
        t = np.arange(samples, dtype=np.float32) * (count / samples)
        i = t.astype(int)
        f = (t - i).astype(np.float32)
        f = (f*f*(3-2*f)).reshape([-1 if k == axis else 1 for k in range(3)])
        a = np.take(a, i, axis) * (1-f) + np.take(a, (i+1) % count, axis) * f
    return a


def field():
    rng = np.random.default_rng(42)
    # Large cloud streets with smaller rising towers and broad flat bases.
    y, x = np.mgrid[:N, :N].astype(np.float32) * (TILE / N)
    z = ((np.arange(Z, dtype=np.float32) + .5) / Z)[:, None, None]
    shape = np.full((Z, N, N), -1, np.float32)
    clusters = [(0., 0., 1.), (1200., 0., .7)]
    for _ in range(49):
        clusters.append((*rng.uniform(0, TILE, 2), rng.uniform(.38, 1.24)))
    for cx, cy, scale in clusters:
        # Accumulate only in a local footprint, also across the tile seam.
        for k in range(12):
            dx, dy = rng.normal(0, [196, 128]) * scale if k else (0., 0.)
            radius = (rng.uniform(85, 230) if k else 270) * scale
            height = min(.94, (.12 + radius / 490 + rng.uniform(-.1, .2)) * scale**.33)
            xx = (x[0] - cx - dx + TILE/2) % TILE - TILE/2
            yy = (y[:, 0] - cy - dy + TILE/2) % TILE - TILE/2
            ix, iy = np.flatnonzero(abs(xx) < 2*radius), np.flatnonzero(abs(yy) < 2*radius)
            r2 = (xx[ix]/(1.23*radius))**2 + (yy[iy, None]/radius)**2
            puff = 1 - np.sqrt(r2 + ((z/height - .32)/.68)**2)
            index = np.ix_(np.arange(Z), iy, ix)
            shape[index] = np.maximum(shape[index], puff)
    for cells, weight in [(22, .24), (45, .15), (88, .10), (168, .06)]:
        shape += weight * noise(rng, shape.shape, (max(2, cells//12), cells, cells))
    shape = np.minimum(shape, (z-.07)*4 + .12*noise(rng, shape.shape, (2, 20, 20)))
    shape = np.minimum(shape, (.98-z)*3)
    # Pack a narrow band outside the surface as well, for fine-scale erosion.
    return np.clip(.36 + 1.9*shape, 0, 1)


def lighting(density):
    # Transmittance towards the sun. The sun vector matches Xovium's ENU day sky.
    tau = np.zeros_like(density)
    for i in range(1, Z):
        offset = i * (HEIGHT / Z) * (N / TILE) / .9
        tau[:-i] += np.roll(density[i:], (round(.2*offset), -round(.5*offset)), axis=(1, 2))
    return np.exp(-.145 * tau)


def bake(path):
    raw = field()
    sun = lighting(np.clip((raw-.35)*1.6, 0, 1))
    volume = np.stack((raw, sun), axis=-1)
    rng = np.random.default_rng(143)
    detail = sum(w*noise(rng, (DETAIL,)*3, (f,)*3)
                 for f, w in [(5, .52), (11, .26), (23, .14), (47, .08)])
    data = (volume*255).round().astype('u1').tobytes()
    data += ((detail+.999)*127.5).round().astype('u1').tobytes()
    path.write_bytes(zlib.compress(data, 6))


if __name__ == '__main__':
    bake(Path(sys.argv[1]))
