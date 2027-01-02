"""Works out standing places, cover and steps from a map's triangles.

The game stores this in native code. This is an independent estimate from the drawn meshes,
so treat it as something to compare with the game, not as the game's answer.
"""
import numpy as np

TILE = 96.0
STEP = 40.0              # tallest rise a soldier walks up without climbing
BOTTOM = -64.0           # the ground is near 0; backdrop sheets lie further down
HEADROOM = 130.0         # clear height needed above a floor
LOW, HIGH = 44.0, 108.0  # heights above the floor at which an obstacle gives half or full cover
SIDES = ((1, 0), (0, 1), (-1, 0), (0, -1))


def heights(tris, lo, shape):
    """Where a vertical line through each tile centre meets the map: (tile x, tile y, z, upward slope)."""
    p = (tris[:, :, :2] - lo) / TILE - 0.5
    first = np.maximum(np.ceil(p.min(1)), 0).astype(int)
    last = np.minimum(np.floor(p.max(1)), np.array(shape) - 1).astype(int)
    keep = (first <= last).all(1)
    p, z, first, last, tris = p[keep], tris[keep][:, :, 2], first[keep], last[keep], tris[keep]
    size = last - first + 1
    n = size.prod(1)
    t = np.repeat(np.arange(len(n)), n)
    k = np.arange(n.sum()) - np.repeat(np.cumsum(n) - n, n)
    at = first[t] + np.stack([k // size[t, 1], k % size[t, 1]], 1)
    a, b, c = p[t, 0], p[t, 1] - p[t, 0], p[t, 2] - p[t, 0]
    d = at - a
    area = b[:, 0] * c[:, 1] - b[:, 1] * c[:, 0]
    with np.errstate(divide="ignore", invalid="ignore"):
        v = (d[:, 0] * c[:, 1] - d[:, 1] * c[:, 0]) / area
        w = (b[:, 0] * d[:, 1] - b[:, 1] * d[:, 0]) / area
    ok = (np.abs(area) > 1e-9) & (v >= -1e-6) & (w >= -1e-6) & (v + w <= 1 + 1e-6)
    t, v, w = t[ok], v[ok], w[ok]
    normal = np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0])
    slope = np.abs(normal[:, 2]) / (np.linalg.norm(normal, axis=1) + 1e-9)
    return at[ok], z[t, 0] * (1 - v - w) + z[t, 1] * v + z[t, 2] * w, slope[t]


def floors(tris, lo, shape):
    """Return sorted standing places as (tile x, tile y) and z."""
    at, z, slope = heights(tris, lo, shape)
    order = np.lexsort((z, at[:, 1], at[:, 0]))
    at, z, slope = at[order], z[order], slope[order]
    same = np.append((at[1:] == at[:-1]).all(1), False)
    gap = np.where(same, np.append(z[1:], np.inf) - z, np.inf)
    # Thin layers such as rugs and road paint sit on the floor: only the top one counts.
    good = (slope > 0.7) & (gap >= HEADROOM) & (z > BOTTOM)
    return at[good], z[good]


def blocked(tris, start, end):
    """Whether each level, axis-aligned segment crosses any triangle."""
    hit = np.zeros(len(start), bool)
    for axis in (0, 1):  # the axis the segments run along
        other = 1 - axis
        mine = np.flatnonzero(np.abs(end - start)[:, axis] > 1e-6)
        for row in np.unique(start[mine, other]):
            q = mine[start[mine, other] == row]
            side = tris[:, :, other] - row
            t = tris[(side.min(1) <= 0) & (side.max(1) > 0)]
            if not len(t):
                continue
            s = t[:, :, other] - row
            ends = []  # the plane cuts each triangle in one line, between two of its edges
            crossing = np.stack([(s[:, i] <= 0) != (s[:, (i + 1) % 3] <= 0) for i in range(3)], 1)
            for pick in (crossing.argmax(1), 2 - crossing[:, ::-1].argmax(1)):
                r = np.arange(len(t))
                a, b = t[r, pick], t[r, (pick + 1) % 3]
                f = s[r, pick] / (s[r, pick] - s[r, (pick + 1) % 3])
                ends.append(a + (b - a) * f[:, None])
            (ax, az), (bx, bz) = ((e[:, axis], e[:, 2]) for e in ends)
            z = start[q, 2][:, None]
            lo, hi = np.minimum(start[q, axis], end[q, axis])[:, None], np.maximum(start[q, axis], end[q, axis])[:, None]
            with np.errstate(divide="ignore", invalid="ignore"):
                x = ax + (bx - ax) * (z - az) / (bz - az)
            hit[q] = ((np.minimum(az, bz) <= z) & (np.maximum(az, bz) > z) & (x >= lo) & (x <= hi)).any(1)
    return hit


def build(tris, lo, shape):
    """Return places: tile, z, cover per side (0 none, 1 half, 2 full) and neighbour per side (-1 none)."""
    lo = np.asarray(lo, float)
    at, z = floors(tris, lo, shape)
    centre = np.c_[lo + (at + 0.5) * TILE, z]
    cover = np.zeros((len(at), 4), "u1")
    step = np.full((len(at), 4), -1, "i4")
    where = {}
    for i, (x, y) in enumerate(at.tolist()):
        where.setdefault((x, y), []).append(i)
    for side, (dx, dy) in enumerate(SIDES):
        reach = np.array([dx, dy, 0]) * TILE
        low = blocked(tris, centre + [0, 0, LOW], centre + [0, 0, LOW] + reach)
        high = blocked(tris, centre + [0, 0, HIGH], centre + [0, 0, HIGH] + reach)
        cover[:, side] = np.where(low & high, 2, low)
        for i, (x, y) in enumerate(at.tolist()):
            near = [j for j in where.get((x + dx, y + dy), ()) if abs(z[j] - z[i]) <= STEP]
            if near and not low[i] and not high[i]:
                step[i, side] = min(near, key=lambda j: abs(z[j] - z[i]))
    return at, z, cover, step
