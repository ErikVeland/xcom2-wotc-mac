"""Builds one Gatecrasher map from the installed game's files and writes it as a single pack file.

usage: pack.py GAME_FOLDER DECODER OUTPUT [--texture-limit 4096]

The pack contains game art. Keep it on your own machine.
"""
import argparse, collections, json, pathlib, re, struct
import numpy as np
import figures
from recipes import SKIP, recipe
from rules import rules
from scene import ACTOR, Library, instances, matrix, material, mesh, texture
from upk import Decoder

PLOT = "plot_cty_gatecrasher_plaza"
# One legal choice per building slot. The game picks these at random.
# The turn makes the building's front face a side that the slot allows. A slot's own turn does not count.
PARCELS = {"XComParcel_9": ("md_monument_01", 32768), "XComParcel_10": ("md_clothingstore_01", 32768),
           "XComParcel_11": ("md_restaurant_01", 32768), "XComParcel_4": ("md_fastfood_01", 16384),
           "XComParcel_1": ("sm_coffeeshop_01", 32768)}
START = (-3072, -3072, -64), (0, 3072, 768)  # the part of the plot where the squad may start
TILE = 96.0
AREA = (-3072, -3072), (72, 72)  # the plot's playable square: corner, and size in tiles
# Pixels along one side of a block, and bytes in a block.
FORMATS = {"PF_DXT1": (4, 8), "PF_DXT3": (4, 16), "PF_DXT5": (4, 16), "PF_BC4": (4, 8), "PF_BC5": (4, 16), "PF_A8R8G8B8": (1, 4)}
INSTANCE = [("world", "<f4", (4, 4)), ("material", "<u4"), ("paint", "<u4"), ("painted", "<u4"), ("object", "<u4")]


def text(v, name):
    p, t = v[name]
    return p._string(p.b, t.data[0])[0]


def edge_pieces(config):
    """Read which small map pieces the game allows in each slot type and size."""
    raw = re.sub(r"\\\\\r?\n", "", pathlib.Path(config).read_text("latin1"))
    out = collections.defaultdict(list)
    for m in re.finditer(r"^arrAllPCPDefs=\((.*)\)", raw, re.M):
        row = m[1]
        if '"CityCenter"' not in row or "ObjectiveTags" in row or "bAdventCheckpoint=true" in row:
            continue
        f = dict(re.findall(r'(MapName|strPCPType|strTurnType|iWidth|iLength)="?([^",\s)]+)', row))
        out[f["strPCPType"], f["strTurnType"], int(f["iWidth"]), int(f["iLength"])].append(f["MapName"].lower())
    return out


def layout(lib, config):
    """Return [(level, transform)] for the plot and everything placed in it."""
    p, choices, used = lib.package(PLOT), edge_pieces(config), collections.Counter()
    out = [(PLOT, np.identity(4))]
    for r in range(1, len(p.exports)):
        cls = p.cls(r)
        if cls not in ("XComParcel", "XComPlotCoverParcel") or not p.full(r).startswith("TheWorld"):
            continue
        v = lib.values(p, r)
        at = lib.place(v, {k: ACTOR[k] for k in ("Location", "Rotation")})
        if cls == "XComParcel":
            building, turn = PARCELS[p.name(r)]
            out.append((building, matrix({"rot": (0, turn, 0), "pos": at[3, :3]})))
            continue
        key = (text(v, "strPCPType"), text(v, "strTurnType"), *(v[k][0].i32(v[k][1]) for k in ("iWidth", "iLength")))
        if not choices[key]:
            raise ValueError(f"no map piece for {key}")
        out.append((choices[key][used[key] % len(choices[key])], at))
        used[key] += 1
    return out


def starts(lib, levels):
    """The places in the plot where the squad may start."""
    out = []
    for name, at in levels:
        p = lib.package(name)
        for r in range(1, len(p.exports)):
            if p.cls(r) == "XComGroupSpawn" and not p.name(r).startswith("Default__"):
                spot = (lib.place(lib.values(p, r), {"Location": "pos"}) @ at)[3, :3]
                if (spot >= START[0]).all() and (spot <= START[1]).all():
                    out.append(spot.round(2).tolist())
    return out


def ladders(lib, levels):
    """The foot and the head of every ladder and drainpipe in the playable square. Its head is one tile on, as high as its mesh."""
    out = []
    for name, at in levels:
        p = lib.package(name)
        level, *_ = p.find("TheWorld.PersistentLevel")
        parts = {p.exports[r].outer: lib.ref(lib.values(p, r), "StaticMesh") for r in range(1, len(p.exports)) if p.cls(r) == "StaticMeshComponent"}
        for r in range(1, len(p.exports)):
            if p.cls(r) != "XComLadder" or p.exports[r].outer != level:
                continue
            ref = parts.get(r)
            if not (ref and (hit := lib.resolve(*ref))):
                raise ValueError(f"no mesh for {p.full(r)} in {name}")
            z = mesh(*hit)[0]["pos"][:, 2]
            m = lib.place(lib.values(p, r), {k: ACTOR[k] for k in ("Location", "Rotation")}) @ at
            ends = np.array([[0, 0, 0, 1], [TILE, 0, z.max() - z.min(), 1]]) @ m
            if ((ends[:, :2] >= AREA[0]) & (ends[:, :2] <= np.array(AREA[0]) + np.array(AREA[1]) * TILE)).all():
                out.append(ends[:, :3].round(2).ravel().tolist())
    return out


class Writer:
    def __init__(self, path):
        self.f, self.at = open(path, "wb"), 0

    def add(self, data, align=256):
        pad = -self.at % align
        self.f.write(b"\0" * pad + data)
        start, self.at = self.at + pad, self.at + pad + len(data)
        return start


def door(cls, mesh):
    """Doors that soldiers open. They are drawn closed but do not block the way."""
    return cls == "XComInteractiveLevelActor" and mesh.startswith("doors.")


def inside(corners):
    """Keep the triangles that touch the playable square."""
    t, lo = corners.reshape(-1, 3, 3), np.array(AREA[0])
    hi = lo + np.array(AREA[1]) * TILE
    return t[((t[:, :, :2].max(1) >= lo) & (t[:, :, :2].min(1) <= hi)).all(1)]


def main():
    a = argparse.ArgumentParser(description=__doc__)
    a.add_argument("game", type=pathlib.Path), a.add_argument("decoder"), a.add_argument("output")
    a.add_argument("--texture-limit", type=int, default=4096)
    a = a.parse_args()
    lib = Library(a.game / "cookedpcconsole", Decoder(a.decoder))
    stats, problems = collections.Counter(), collections.Counter()
    levels = layout(lib, a.game / "config" / "defaultpcps.ini")
    for name in sorted({n for n, _ in levels}):  # open everything first, so shared objects can be found
        if not lib.package(name):
            raise FileNotFoundError(name)

    out = Writer(a.output)
    out.add(b"\0" * 32)
    textures, materials, meshes, counts = [], [], {}, {}
    texture_at, material_at, draws, lacking = {}, {}, collections.defaultdict(list), collections.Counter()
    vertices, indices, nv, ni = [], [], 0, 0

    def add_texture(ref):
        t = ref and lib.resolve(*ref)
        if not t:
            return -1
        key = lib.key(*t)
        if key not in texture_at:
            texture_at[key] = -1
            if t[0].cls(t[1]) != "Texture2D":
                problems[f"{t[0].cls(t[1])} used as a texture"] += 1
                return -1
            fmt, srgb, mips = texture(lib, *t, a.texture_limit)
            side, size = FORMATS.get(fmt, (0, 0))
            if not size or not mips:
                problems[f"texture format {fmt or 'unset'}"] += 1
                return -1
            rows = []
            for w, h, data in mips:
                n = -(-w // side) * -(-h // side) * size
                if len(data) < n:
                    raise ValueError(f"short texture level in {key}")
                rows.append([w, h, out.add(data[:n]), n])
            texture_at[key] = len(textures)
            textures.append({"name": key, "format": fmt, "srgb": srgb, "mips": rows})
        return texture_at[key]

    def add_material(ref):
        t = ref and ref[1] and lib.resolve(*ref)
        if not t:
            problems["section without a material"] += 1
            return -1
        key = lib.key(*t)
        if key not in material_at:
            m = material(lib, *t)
            material_at[key] = -1
            if not any(x in m["base"] for x in SKIP):
                values, without = recipe(m, add_texture)
                base = m["base"].split(".")[-1]
                lacking.update((base, x) for x in without)
                material_at[key] = len(materials)
                materials.append({"name": key, "base": base, **values})
        return material_at[key]

    placed, objects, object_at, solid, owner, paints, painted = 0, [], {}, [], [], [], 0  # an object is what breaks as one
    def add_object(name, health, *key):
        if key not in object_at:
            object_at[key] = len(objects)
            objects.append({"name": name, "health": health})
        return object_at[key]

    for number, (name, at) in enumerate(levels):
        for ref, over, world, (actor, cls, health), paint in instances(lib, lib.package(name), stats):
            t = lib.resolve(*ref)
            if not t:
                problems["mesh not found"] += 1
                continue
            key = lib.key(*t)
            if key not in meshes:
                v, i, sections = mesh(*t)
                meshes[key] = (nv, ni, sections, t[0], v["pos"][i].reshape(-1, 3))
                vertices.append(v.tobytes()), indices.append(i.astype("<u4").tobytes())
                nv, ni, counts[key] = nv + len(v), ni + len(i), len(v)
            base, start, sections, home, corners = meshes[key]
            placed += 1
            one = np.zeros(1, INSTANCE)
            one["world"] = m = (world @ at).astype("<f4")
            if paint is not None and len(paint) != counts[key]:
                problems["painted colours that do not fit the mesh"] += 1
            elif paint is not None:  # the shader adds the vertex number, which already includes `base`
                one["paint"], one["painted"] = (painted - base) % 2 ** 32, 1
                paints.append(paint.tobytes())
                painted += len(paint)
            for s, (mat, lo, tris, _, pieces) in enumerate(sections):
                k = add_material(over[s] if s < len(over) and over[s] else (home, mat))
                if k >= 0 and tris:
                    one["material"] = k
                    for piece, (lo, tris) in enumerate(pieces if pieces and health else [(lo, tris)]):
                        if not tris:
                            continue
                        one["object"] = thing = add_object(key, health, number, actor, piece if pieces else -1)
                        draws[k, start + lo, tris * 3, base].append(one.tobytes())
                        if materials[k]["base"] != "Vegetations_VO" and not door(cls, key):  # soldiers walk through plants
                            solid.append(inside(corners[lo:lo + tris * 3] @ m[:3, :3] + m[3, :3]))
                            owner.append(np.full(len(solid[-1]), thing, "<i4"))

    looks, people, corners = [], [0, 0], ([], [])
    for name, look in figures.LOOKS.items():
        v, i, bones, facts = figures.figure(lib, look, add_material)
        facts["draws"] = [[k, lo + people[1], n] for k, lo, n in facts["draws"]]
        looks.append({"name": name, "bones": [out.add(bones.tobytes()), len(bones), bones.shape[1]], **facts})
        corners[0].append(v.tobytes()), corners[1].append((i + people[0]).tobytes())
        print(f"{name}: {len(v):,} corners, {len(i) // 3:,} triangles, {bones.shape[1]} bones, {len(bones)} frames")
        people = [people[0] + len(v), people[1] + len(i)]

    solid = np.concatenate(solid)

    rows, blob, n = [], [], 0
    for (k, lo, count, base), ms in sorted(draws.items(), key=lambda d: d[0]):
        rows.append([k, lo, count, base, n, len(ms)])
        blob += ms
        n += len(ms)
    head = {"levels": [[name, at.round(4).tolist()] for name, at in levels],
            "vertices": [out.add(b"".join(vertices)), nv], "indices": [out.add(b"".join(indices)), ni],
            "instances": [out.add(b"".join(blob)), n], "area": [*AREA[0], *AREA[1]], "objects": objects, "ladders": ladders(lib, levels), "sounds": {},
            "paint": [out.add(b"".join(paints)), painted],
            "triangles": [out.add(solid.astype("<f4").tobytes()), out.add(np.concatenate(owner).tobytes()), len(solid)],
            "rules": {**rules(a.game / "config"), "spawns": starts(lib, levels), "looks": looks},
            "figures": [out.add(b"".join(corners[0])), out.add(b"".join(corners[1])), people[1]],
            "textures": textures, "materials": materials, "draws": rows}
    text_at = out.add(json.dumps(head).encode())
    length = out.at - text_at
    out.f.seek(0)
    out.f.write(struct.pack("<8sQQ", b"GCPACK5\0", text_at, length))
    out.f.close()
    print(f"{len(levels)} levels, {placed} placed meshes, {len(objects)} objects, {sum(o["health"] > 0 for o in objects)} of them breakable, {len(meshes)} unique, "
          f"{sum(r[2] * r[5] for r in rows) // 3:,} triangles, {len(materials)} materials, {len(textures)} textures, {out.at / 1e6:.0f} MB")
    bases = collections.Counter(m["base"] for m in materials)
    print(f"{len(paints)} objects with their own paint. Materials by base:", dict(bases.most_common()))
    print("materials without something they need:", {" / ".join(k): v for k, v in lacking.items()} or "none")
    print("left out:", {" / ".join(k): v for k, v in stats.most_common() if k[2] != "drawn"})
    print("problems:", dict(problems), sorted(lib.missing)[:20])


if __name__ == "__main__":
    main()
