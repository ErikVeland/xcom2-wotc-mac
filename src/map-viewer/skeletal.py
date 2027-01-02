"""Reads skeletal meshes and animations from cooked packages. Reads only."""
import collections, struct
import numpy as np

Bone = collections.namedtuple("Bone", "name parent turn move")  # turn is a quaternion x y z w, both are relative to the parent
Skin = collections.namedtuple("Skin", "bones materials vertices indices sections sockets")
VERTEX = [("pos", "<f4", 3), ("tx", "u1", 4), ("tz", "u1", 4), ("uv", "<f4", 2), ("colour", "u1", 4), ("bones", "<u2", 4), ("weights", "u1", 4)]


class Reader:
    """Walks through native data, and refuses to leave it."""

    def __init__(self, b, at, end):
        self.b, self.at, self.end = b, at, end

    def take(self, fmt):
        v = struct.unpack_from("<" + fmt, self.b, self.at)
        self.skip(struct.calcsize("<" + fmt))
        return v if len(v) > 1 else v[0]

    def skip(self, n):
        self.at += n
        if n < 0 or self.at > self.end:
            raise ValueError("ran past the end of an object")
        return self.at - n

    def array(self, width):
        """A count, then that many items."""
        n = self.take("I")
        return self.skip(n * width), n

    def bulk(self, width=None):
        """An item size, a count, then the items."""
        w, n = self.take("II")
        if width and w != width:
            raise ValueError(f"items of {w} bytes where {width} were expected")
        return self.skip(w * n), n, w


def skin(p, r):
    """Read the most detailed level of a skeletal mesh."""
    e = p.exports[r]
    _, tags, at = p.start(r)
    tags = {t.name: t for t in tags}
    f = Reader(p.b, at, e.offset + e.size)
    f.skip(28)  # bounds
    materials = [f.take("i") for _ in range(f.take("I"))]
    f.skip(24)  # origin and its rotation, which change nothing here
    bones = []
    for i in range(f.take("I")):
        name = p.fname(f.skip(8))
        _, *turn = f.take("I4f")
        *move, _, parent, _ = f.take("3f3i")
        if not 0 <= parent <= max(i - 1, 0):
            raise ValueError("bones are out of order")
        bones.append(Bone(name, parent if i else -1, turn, move))
    f.skip(4)  # depth of the tree
    if f.take("I") < 1:
        raise ValueError("no levels")
    sections = [f.take("2H2IB") for _ in range(f.take("I"))]
    f.skip(5)  # a flag and the width of an index, which the array repeats
    first, count, width = f.bulk()
    indices = np.frombuffer(p.b, {2: "<u2", 4: "<u4"}[width], count, first).astype("<u4")
    f.array(2)  # bones in use
    chunks = []
    for _ in range(f.take("I")):
        base = f.take("I")
        if f.array(1)[1] or f.array(1)[1]:
            raise ValueError("vertices outside the vertex buffer")
        table = np.frombuffer(p.b, "<u2", *reversed(f.array(2)))
        rigid, soft, _ = f.take("3I")
        chunks.append((base, rigid + soft, table))
    _, n = f.take("2I")
    f.array(1)  # bones that animation must supply
    _, _, size, _ = f.take("4i")
    f.skip(size)
    f.skip(4)
    uvs, full, _ = f.take("3I")  # the third says packed positions, but the file always holds whole ones
    f.skip(24)
    first, count, stride = f.bulk(28 + uvs * (8 if full else 4))
    if count != n:
        raise ValueError("vertex counts disagree")
    raw = np.frombuffer(p.b, "u1", n * stride, first).reshape(n, stride)
    v = np.zeros(n, VERTEX)
    v["tx"], v["tz"], v["weights"] = raw[:, :4], raw[:, 4:8], raw[:, 12:16]
    v["pos"] = raw[:, 16:28].copy().view("<f4")
    v["uv"] = raw[:, 28:36].copy().view("<f4") if full else raw[:, 28:32].copy().view("<f2")
    v["colour"] = 255
    if "bHasVertexColors" in tags and p.b[tags["bHasVertexColors"].data[0]]:
        first, count, _ = f.bulk(4)
        if count == n:
            v["colour"] = np.frombuffer(p.b, "u1", 4 * n, first).reshape(n, 4)[:, [2, 1, 0, 3]]
    for base, count, table in chunks:  # each chunk has its own short list of bones
        v["bones"][base:base + count] = table[np.minimum(raw[base:base + count, 8:12], len(table) - 1)]
    if indices.size and indices.max() >= n or v["bones"].max() >= len(bones):
        raise ValueError("index out of range")
    sockets = [x for x in p.refs(tags["Sockets"]) if x > 0] if "Sockets" in tags else []
    return Skin(bones, materials, v, indices, [(m, first, tris) for m, _, first, tris, _ in sections], sockets)


def turned(q):
    """Rotation matrices for row vectors, from quaternions in the last axis."""
    x, y, z, w = np.moveaxis(np.asarray(q, float), -1, 0)
    return np.stack([1 - 2 * (y * y + z * z), 2 * (x * y + w * z), 2 * (x * z - w * y),
                     2 * (x * y - w * z), 1 - 2 * (x * x + z * z), 2 * (y * z + w * x),
                     2 * (x * z + w * y), 2 * (y * z - w * x), 1 - 2 * (x * x + y * y)], -1).reshape(*x.shape, 3, 3)


def pose(bones, turns, moves):
    """Place every bone in the mesh's space. `turns` and `moves` are frames x bones x 4 or 3, relative to the parent."""
    out = np.zeros((*np.shape(turns)[:2], 4, 4))
    out[..., :3, :3], out[..., 3, :3], out[..., 3, 3] = turned(turns), moves, 1
    for i, b in enumerate(bones):
        if b.parent >= 0:
            out[:, i] = out[:, i] @ out[:, b.parent]
    return out


def rest(bones, frames=1):
    return tuple(np.repeat([[x[k] for x in bones]], frames, 0).astype(float) for k in (2, 3))


def clip(lib, p, anims, name, bones):
    """Read one sequence of an animation set for these bones: turns, moves, seconds. Bones without a track stay at rest."""
    v = lib.values(p, anims)
    q, t = v["TrackBoneNames"]
    tracks = [q.fname(t.data[0] + 4 + 8 * i) for i in range(q.i32(t))]
    for x in p.refs(v["Sequences"][1]):
        s = lib.values(p, x)
        if p.fname(s["SequenceName"][1].data[0]) == name:
            break
    else:
        raise ValueError(f"no sequence {name}")
    kind = p.fname(s["RotationCompressionFormat"][1].data[0]) if "RotationCompressionFormat" in s else "ACF_None"
    if kind != "ACF_Float96NoW" or "TranslationCompressionFormat" in s or "KeyEncodingFormat" in s:
        raise ValueError(f"{name} is packed in a way this reader does not know")
    frames = p.i32(s["NumFrames"][1])
    t = s["CompressedTrackOffsets"][1]
    table = np.frombuffer(p.b, "<i4", p.i32(t), t.data[0] + 4).reshape(-1, 4)
    e = p.exports[x]
    f = Reader(p.b, p.start(x)[2], e.offset + e.size)
    f.array(1)  # uncompressed copy, which cooking removes
    first, size = f.array(1)
    turns, moves = rest(bones, frames)
    at = {b.name: i for i, b in enumerate(bones)}
    for track, (move, nm, turn, nt) in zip(tracks, table):
        if track not in at:
            continue
        for out, lo, n in ((moves, move, nm), (turns, turn, nt)):
            if n not in (1, frames) or lo < 0 or lo + 12 * n > size:
                raise ValueError(f"{name} has {n} keys for {frames} frames")
            out[:, at[track], :3] = np.frombuffer(p.b, "<f4", 3 * n, first + lo).reshape(n, 3)
        xyz = turns[:, at[track], :3]  # the fourth part is not stored, and is never positive in this layout
        turns[:, at[track], 3] = -np.sqrt(np.maximum(1 - (xyz * xyz).sum(-1), 0))
        if at[track] == 0:  # the engine reads the first bone's turn the other way round
            turns[:, 0, 3] *= -1
    length, rate = ((s[k][0].f32(s[k][1]) if k in s else 1) for k in ("SequenceLength", "RateScale"))
    return turns, moves, length / rate
