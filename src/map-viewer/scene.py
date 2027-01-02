"""Turns cooked map packages into placed static meshes, materials and textures. Reads only."""
import math, pathlib, struct
import numpy as np
from upk import Package, blocks

ACTOR = {"Location": "pos", "Rotation": "rot", "DrawScale": "scale", "DrawScale3D": "scale3", "PrePivot": "pivot"}
PART = {"Translation": "pos", "Rotation": "rot", "Scale": "scale", "Scale3D": "scale3"}


def matrix(v):
    """Row-vector transform, in the engine's order: scale, rotate, translate."""
    p, y, r = (a * math.tau / 65536 for a in v.get("rot", (0, 0, 0)))
    sp, sy, sr, cp, cy, cr = *map(math.sin, (p, y, r)), *map(math.cos, (p, y, r))
    m = np.identity(4)
    m[:3, :3] = [[cp * cy, cp * sy, sp],
                 [sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp],
                 [-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp]]
    m[:3, :3] *= (np.array(v.get("scale3", (1, 1, 1))) * v.get("scale", 1))[:, None]
    m[3, :3] = np.array(v.get("pos", (0, 0, 0))) - np.array(v.get("pivot", (0, 0, 0))) @ m[:3, :3]
    return m


class Library:
    """Opens packages on demand and follows references between them."""

    def __init__(self, cooked, decode):
        self.cooked, self.decode = pathlib.Path(cooked), decode
        self.files = {f.stem.lower(): f for f in self.cooked.glob("*.upk")}
        self.open, self.cache, self.missing = {}, {}, set()

    def package(self, name):
        name = name.lower()
        if name not in self.open:
            f = self.files.get(name) or self.files.get(name + "_sf")
            self.open[name] = Package(f, self.decode) if f else None
        return self.open[name]

    def resolve(self, p, r):
        """Return (package, export) for any reference, or None when its package is not on disk."""
        if r > 0:
            return p, r
        if r == 0:
            return None
        root, _, rest = p.full(r).partition(".")
        q = self.package(root)
        hit = q.find(rest) if q and rest else []
        if not hit:  # maps carry their own copies, so another open package may hold it
            full = p.full(r)
            q, hit = next(((o, o.find(full)) for o in list(self.open.values()) if o and o.find(full)), (None, []))
        if not hit:
            self.missing.add(f"{p.cls(r)} {p.full(r)}")
            return None
        return q, hit[0]

    def key(self, p, r):
        """One name per object, whichever map it was cooked into."""
        full, root = p.full(r), r
        while p.exports[root].outer:
            root = p.exports[root].outer
        shared = p.cls(root) == "Package"
        return (full if shared else f"{p.path.stem}.{full}").lower()

    def parent(self, p, r):
        """The object that supplies defaults: the archetype, or the class default object."""
        e = p.exports[r]
        if e.archetype:
            return self.resolve(p, e.archetype)
        cls = self.resolve(p, e.cls) if e.cls else None
        if e.name.startswith("Default__") and cls:
            q, c = cls
            cls = self.resolve(q, q.exports[c].sup)
        if not cls:
            return None
        q, c = cls
        hit = q.find("Default__" + q.name(c))
        return (q, hit[0]) if hit and (q, hit[0]) != (p, r) else None

    def values(self, p, r):
        """Merged properties as {name: (package, tag)}, defaults first."""
        k = (p.path, r)
        if k not in self.cache:
            up = self.parent(p, r)
            out = dict(self.values(*up)) if up else {}
            out.update((t.name, (p, t)) for t in p.start(r)[1] if t.index == 0)
            self.cache[k] = out
        return self.cache[k]

    def ref(self, v, name):
        if name not in v:
            return None
        p, t = v[name]
        r = p.i32(t)
        return (p, r) if r else None

    @staticmethod
    def flag(v, name):
        return name in v and v[name][0].b[v[name][1].data[0]] != 0

    @staticmethod
    def place(v, table):
        out = {}
        for name, k in table.items():
            if name in v:
                p, t = v[name]
                out[k] = p.ints(t, 3) if k == "rot" else p.f32(t, 1 if k == "scale" else 3)
        return matrix(out)


def structs(p, t):
    """Read an array of tagged structs."""
    at, out = t.data[0] + 4, []
    for _ in range(p.i32(t)):
        tags, at = p.tags(at)
        out.append({x.name: x for x in tags})
    return out


def mesh(p, r):
    """Read the most detailed level of a static mesh: vertices, indices, sections. A section that can break lists its pieces."""
    b, at = p.b, p.start(r)[2] + 56

    def bulk(width=None):
        nonlocal at
        w, n = struct.unpack_from("<II", b, at)
        at += 8
        if (width and w != width) or at + n * w > p.exports[r].offset + p.exports[r].size:
            raise ValueError(f"unexpected array in {p.full(r)}: {w} x {n}")
        at += n * w
        return at - n * w, n

    bulk(6), bulk(8)
    version, *_, count = struct.unpack_from("<10i", b, at)
    at += 40
    if version != 18 or not 0 < count <= 64:
        raise ValueError(f"unexpected mesh header in {p.full(r)}")
    sections = []
    for _ in range(count):
        material, _, _, _, first, tris, _, _, slot, parts = struct.unpack_from("<10i", b, at)
        pieces = [struct.unpack_from("<2i", b, at + 44 + 8 * k) for k in range(parts)]
        at += 44 + 8 * parts + 1
        sections.append((material, first, tris, slot, pieces))
    at += 8
    pos, n = bulk(12)
    _, stride, _, full = struct.unpack_from("<4I", b, at)
    at += 16
    attr, _ = bulk(stride)
    _, colours = struct.unpack_from("<2I", b, at)
    at += 8
    colour = bulk(4)[0] if colours else None
    at += 4
    idx, ni = bulk()
    v = np.zeros(n, [("pos", "<f4", 3), ("tx", "u1", 4), ("tz", "u1", 4), ("uv", "<f4", 2), ("colour", "u1", 4)])
    v["pos"] = np.frombuffer(b, "<f4", 3 * n, pos).reshape(n, 3)
    raw = np.frombuffer(b, "u1", stride * n, attr).reshape(n, stride)
    v["tx"], v["tz"] = raw[:, :4], raw[:, 4:8]
    v["uv"] = raw[:, 8:16].copy().view("<f4") if full else raw[:, 8:12].copy().view("<f2")
    v["colour"] = np.frombuffer(b, "u1", 4 * n, colour).reshape(n, 4)[:, [2, 1, 0, 3]] if colour else 255  # stored blue first
    width = struct.unpack_from("<I", b, idx - 8)[0]
    i = np.frombuffer(b, {2: "<u2", 4: "<u4"}[width], ni, idx)
    if ni and i.max() >= n:
        raise ValueError(f"index out of range in {p.full(r)}")
    return v, i, sections


def texture(lib, p, r, limit):
    """Return (format, srgb, [(width, height, bytes)]) with no side above the limit."""
    v = lib.values(p, r)
    fmt = v["Format"][0].fname(v["Format"][1].data[0]) if "Format" in v else ""
    cache = v.get("TextureFileCacheName")
    srgb = "SRGB" not in v or lib.flag(v, "SRGB")
    b, at, out = p.b, p.start(r)[2] + 16, []
    count, = struct.unpack_from("<I", b, at)
    at += 4
    for _ in range(count):
        flags, raw, packed, off = struct.unpack_from("<4i", b, at)
        at += 16
        if not flags & 1:
            inline, at = b[at:at + packed], at + packed
        elif flags & 32 or packed <= 0:
            inline = None
        else:
            inline = (off, packed)
        w, h = struct.unpack_from("<2i", b, at)
        at += 8
        if inline is None or max(w, h) > limit:
            continue
        if isinstance(inline, tuple):
            name = cache[0].fname(cache[1].data[0])
            with open(lib.cooked / f"{name.lower()}.tfc", "rb") as f:
                f.seek(off)
                inline = f.read(packed)
        out.append((w, h, blocks(inline, 0, lib.decode)[0] if flags & ~33 else inline[:raw]))
    return fmt, srgb, out


def switches(p, r, known):
    """Read the static switches that an instance keeps after its tagged properties."""
    at, out = p.start(r)[2], {}
    end = p.exports[r].offset + p.exports[r].size - 32
    while at <= end:  # records are: name, value, overridden, 16-byte id
        name, number, value, own = struct.unpack_from("<4i", p.b, at)
        if 0 < name < len(p.names) and p.names[name] in known and number == 0 and value in (0, 1) and own in (0, 1):
            out[p.names[name]] = value
            at += 32
        else:
            at += 1
    return out


def material(lib, p, r):
    """Collect a material's parameters and switches: nearest instance first, then the base material's defaults."""
    out = {"textures": {}, "scalars": {}, "vectors": {}, "base": None}
    at, chain = lib.resolve(p, r), []
    while at:
        q, e = at
        chain.append(at)
        v = {t.name: t for t in q.start(e)[1]}
        for field, k in (("TextureParameterValues", "textures"), ("ScalarParameterValues", "scalars"),
                         ("VectorParameterValues", "vectors")):
            for row in structs(q, v[field]) if field in v else ():
                name, x = q.fname(row["ParameterName"].data[0]), row.get("ParameterValue")
                if x and name not in out[k] and (k != "textures" or q.i32(x)):
                    out[k][name] = (q, q.i32(x)) if k == "textures" else q.f32(x, 1 if k == "scalars" else 4)
        if "BlendMode" in v:
            out.setdefault("blend", q.fname(v["BlendMode"].data[0]))
        out["base"] = q.full(e)
        at = lib.resolve(q, q.i32(v["Parent"])) if "Parent" in v else None
    known = {}
    for x in range(1, len(q.exports)) if chain else ():
        if q.exports[x].outer != e or "ParameterName" not in (v := lib.values(q, x)):
            continue
        name, cls = v["ParameterName"][0].fname(v["ParameterName"][1].data[0]), q.cls(x)
        value = v.get("DefaultValue")
        if "StaticSwitch" in cls or "StaticBool" in cls:
            known[name] = lib.flag(v, "DefaultValue")
        elif "Texture" in v:
            out["textures"].setdefault(name, lib.ref(v, "Texture"))
        elif "Scalar" in cls:
            out["scalars"].setdefault(name, value[0].f32(value[1], 1) if value else 0.0)
        elif "Vector" in cls:
            out["vectors"].setdefault(name, value[0].f32(value[1], 4) if value else (0.0,) * 4)
    own = next((s for s in (switches(*c, known) for c in chain[:-1]) if s), {})
    out["on"] = {name for name, value in {**known, **own}.items() if value}
    return out


def painted(p, r):
    """Read the vertex colours that one placed component has in place of its mesh's own, or None."""
    at = p.start(r)[2]
    if at + 33 > p.exports[r].offset + p.exports[r].size:
        return None
    # one level, no shadow maps, shadow buffers or light map, then a colour buffer
    *head, has = struct.unpack_from("<4iB", p.b, at)
    stride, n, width, again = struct.unpack_from("<4I", p.b, at + 17)
    if head != [1, 0, 0, 0] or has != 1 or stride != 4 or width != 4 or n != again:
        return None
    return np.frombuffer(p.b, "u1", 4 * n, at + 33).reshape(n, 4)[:, [2, 1, 0, 3]]


def toughness(lib, actor):
    """The least damage in one blow that destroys an actor, or 0 if nothing does."""
    hard = lib.ref(actor, "Toughness")
    hard = hard and lib.resolve(*hard)
    if not hard:
        return 0
    v = lib.values(*hard)
    return 0 if lib.flag(v, "bInvincible") or "Health" not in v else v["Health"][0].i32(v["Health"][1])


def instances(lib, p, stats):
    """Yield (mesh reference, overriding materials, world matrix, actor, own vertex colours) for visible actors in a level.

    The actor is its number in the level, its class and its toughness."""
    level = p.find("TheWorld.PersistentLevel")[0]
    parts = {}
    for r in range(1, len(p.exports)):
        if p.cls(r).endswith("Component") and p.exports[r].outer > 0:
            parts.setdefault(p.exports[r].outer, []).append(r)
    for r, mine in parts.items():
        if p.exports[r].outer != level:
            continue
        cls = p.cls(r)
        actor = lib.values(p, r)
        world, who = None, (r, cls, toughness(lib, actor))
        for c in mine:
            kind = p.cls(c)
            part = lib.values(p, c)
            if "Mesh" not in kind and "StaticMesh" not in part:
                continue
            m = lib.ref(part, "StaticMesh")
            why = ("not static" if kind not in ("StaticMeshComponent", "InstancedStaticMeshComponent", "XComTileFracMeshComponent",
                                                 "FracturedStaticMeshComponent") else
                   "no mesh" if not m else "hidden" if lib.flag(actor, "bHidden") or lib.flag(part, "HiddenGame") else None)
            stats[(cls, kind, why or "drawn")] += 1
            if why:
                continue
            if world is None:
                world = lib.place(actor, ACTOR)
            over = []
            if "Materials" in part:
                q, t = part["Materials"]
                over = [(q, x) if x else None for x in q.refs(t)]
            yield m, over, lib.place(part, PART) @ world, who, painted(p, c)
