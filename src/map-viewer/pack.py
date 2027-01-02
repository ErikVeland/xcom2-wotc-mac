"""Builds one Gatecrasher map from the installed game's files and writes it as a single pack file.

usage: pack.py GAME_FOLDER DECODER OUTPUT [--texture-limit 1024]

The pack contains game art. Keep it on your own machine.
"""
import argparse, collections, json, pathlib, re, struct
import numpy as np
import tiles
from scene import ACTOR, Library, instances, matrix, material, mesh, texture
from upk import Decoder

PLOT = "plot_cty_gatecrasher_plaza"
# One legal choice per building slot. The game picks these at random.
PARCELS = {"XComParcel_9": "md_monument_01", "XComParcel_10": "md_clothingstore_01",
           "XComParcel_11": "md_restaurant_01", "XComParcel_4": "md_fastfood_01",
           "XComParcel_1": "sm_coffeeshop_01"}
AREA = (-3072, -3072), (72, 72)  # the plot's playable square: corner, and size in tiles
FORMATS = {"PF_DXT1": 8, "PF_DXT3": 16, "PF_DXT5": 16, "PF_BC5": 16}
COLOUR = ("Diffuse", "Mid_Diffuse", "Top_Diffuse", "Bottom_Diffuse", "DiffuseMap", "Texture", "TextureSign", "Texture_Array",
          "DONOTCHANGE")
NORMAL = ("Normal", "Mid_Normal", "Top_Normal", "Bottom_Normal", "NormalMap")
SKIP = ("M_DecalLight", "M_Master_Lightbeam")  # additive light cards, not surfaces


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


# (template, weapon, name on screen, how many)
SQUAD = [("Soldier", "ASSAULTRIFLE_CONVENTIONAL", "Rookie", 4)]
ENEMIES = [("AdvTrooperM1", "ADVTROOPERM1", "Trooper", 2), ("AdvCaptainM1", "ADVCAPTAINM1", "Officer", 1)]


def rules(config):
    """Read the units' real numbers from the game's settings."""
    stats = (config / "defaultgamedata_characterstats.ini").read_text("latin1")
    weapons = (config / "defaultgamedata_weapondata.ini").read_text("latin1")

    def weapon(name):
        m = re.search(rf"^[+.]?{name}\s*=\s*(.+)$", weapons, re.M | re.I)
        if not m:
            raise ValueError(f"no weapon setting {name}")
        return m[1]

    def kind(template, gun, label):
        part = re.search(rf"^\[{template} X2CharacterTemplate\](.*?)(?=^\[|\Z)", stats, re.M | re.S | re.I)
        if not part:
            raise ValueError(f"no character {template}")
        s = {k.lower(): float(v) for k, v in re.findall(r"CharacterBaseStats\[eStat_(\w+)\]\s*=\s*(-?[\d.]+)", part[1], re.I)}
        hurt = weapon(f"{gun}_BASEDAMAGE" if "_" in gun else f"{gun}_WPN_BASEDAMAGE")
        d = {k.lower(): int(v) for k, v in re.findall(r"(Damage|Spread|Crit)\s*=\s*(\d+)", hurt)}
        soldier = "_" in gun
        reach = sorted((int(i), int(v)) for i, v in re.findall(r"^MIDSHORT_CONVENTIONAL_RANGE\[(\d+)\]\s*=\s*(-?\d+)", weapons, re.M)) if soldier else []
        return {"name": label, "health": int(s["hp"]), "aim": int(s["offense"]), "defence": int(s.get("defense", 0)),
                "mobility": int(s["mobility"]), "damage": [d["damage"] - d.get("spread", 0), d["damage"] + d.get("spread", 0)],
                "critical": d.get("crit", 0), "clip": int(weapon(f"{gun}_ICLIPSIZE")) if soldier else 3, "range": [v for _, v in reach]}

    def group(rows):
        return [kind(t, g, f"{label} {i + 1}" if n > 1 else label) for t, g, label, n in rows for i in range(n)]
    return {"squad": group(SQUAD), "enemies": group(ENEMIES)}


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
            # These maps face north and every slot in this plot allows south, so turn them round.
            out.append((PARCELS[p.name(r)], matrix({"rot": (0, 32768, 0)}) @ at))
            continue
        key = (text(v, "strPCPType"), text(v, "strTurnType"), *(v[k][0].i32(v[k][1]) for k in ("iWidth", "iLength")))
        if not choices[key]:
            raise ValueError(f"no map piece for {key}")
        out.append((choices[key][used[key] % len(choices[key])], at))
        used[key] += 1
    return out


class Writer:
    def __init__(self, path):
        self.f, self.at = open(path, "wb"), 0

    def add(self, data, align=256):
        pad = -self.at % align
        self.f.write(b"\0" * pad + data)
        start, self.at = self.at + pad, self.at + pad + len(data)
        return start


def first(d, names):
    return next((d[n] for n in names if n in d), None)


def door(cls, mesh):
    """Doors that soldiers open. They are drawn closed but do not block the way."""
    return cls == "XComInteractiveLevelActor" and mesh.startswith("doors.")


def inside(corners):
    """Keep the triangles that touch the playable square."""
    t, lo = corners.reshape(-1, 3, 3), np.array(AREA[0])
    hi = lo + np.array(AREA[1]) * tiles.TILE
    return t[((t[:, :, :2].max(1) >= lo) & (t[:, :, :2].min(1) <= hi)).all(1)]


def main():
    a = argparse.ArgumentParser(description=__doc__)
    a.add_argument("game", type=pathlib.Path), a.add_argument("decoder"), a.add_argument("output")
    a.add_argument("--texture-limit", type=int, default=1024)
    a = a.parse_args()
    lib = Library(a.game / "cookedpcconsole", Decoder(a.decoder))
    stats, problems = collections.Counter(), collections.Counter()
    levels = layout(lib, a.game / "config" / "defaultpcps.ini")
    for name in sorted({n for n, _ in levels}):  # open everything first, so shared objects can be found
        if not lib.package(name):
            raise FileNotFoundError(name)

    out = Writer(a.output)
    out.add(b"\0" * 32)
    textures, materials, meshes = [], [], {}
    texture_at, material_at, draws = {}, {}, collections.defaultdict(list)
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
            size = FORMATS.get(fmt)
            if not size or not mips:
                problems[f"texture format {fmt or 'unset'}"] += 1
                return -1
            rows = []
            for w, h, data in mips:
                n = (w + 3) // 4 * ((h + 3) // 4) * size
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
            tile = m["scalars"].get("TileUV", 1)
            material_at[key] = -1
            if not any(s in m["base"] for s in SKIP):
                material_at[key] = len(materials)
                materials.append({
                    "name": key, "base": m["base"], "blend": m.get("blend", "BLEND_Opaque"), "twosided": m["twosided"],
                    "diffuse": add_texture(first(m["textures"], COLOUR)),
                    "normal": add_texture(first(m["textures"], NORMAL)),
                    "masks": add_texture(m["textures"].get("Masks")),
                    "specular": add_texture(m["textures"].get("SpecularMap")),
                    "tile": [m["scalars"].get("TileU", 1) * tile, m["scalars"].get("TileV", 1) * tile],
                    "scalars": m["scalars"], "vectors": m["vectors"]})
        return material_at[key]

    placed, solid = 0, []
    for name, at in levels:
        for ref, over, world, cls in instances(lib, lib.package(name), stats):
            t = lib.resolve(*ref)
            if not t:
                problems["mesh not found"] += 1
                continue
            key = lib.key(*t)
            if key not in meshes:
                v, i, sections = mesh(*t)
                meshes[key] = (nv, ni, sections, t[0], v["pos"][i].reshape(-1, 3))
                vertices.append(v.tobytes()), indices.append(i.astype("<u4").tobytes())
                nv, ni = nv + len(v), ni + len(i)
            base, start, sections, owner, corners = meshes[key]
            placed += 1
            m = (world @ at).astype("<f4")
            for s, (mat, lo, tris, _) in enumerate(sections):
                k = add_material(over[s] if s < len(over) and over[s] else (owner, mat))
                if k >= 0 and tris:
                    draws[k, start + lo, tris * 3, base].append(m)
                    if "Vegetations" not in materials[k]["base"] and not door(cls, key):  # soldiers walk through plants
                        solid.append(inside(corners[lo:lo + tris * 3] @ m[:3, :3] + m[3, :3]))

    solid = np.concatenate(solid)
    at, z, cover, step = tiles.build(solid.astype(float), *AREA)
    places = np.zeros(len(at), [("pos", "<f4", 3), ("step", "<i4", 4), ("cover", "u1", 4)])
    places["pos"] = np.c_[np.array(AREA[0]) + (at + 0.5) * tiles.TILE, z]
    places["step"], places["cover"] = step, cover

    rows, blob, n = [], [], 0
    for (k, lo, count, base), ms in sorted(draws.items(), key=lambda d: d[0]):
        rows.append([k, lo, count, base, n, len(ms)])
        blob += [m.tobytes() for m in ms]
        n += len(ms)
    head = {"levels": [[name, at.round(4).tolist()] for name, at in levels],
            "vertices": [out.add(b"".join(vertices)), nv], "indices": [out.add(b"".join(indices)), ni],
            "instances": [out.add(b"".join(blob)), n], "places": [out.add(places.tobytes()), len(places)],
            "triangles": [out.add(solid.astype("<f4").tobytes()), len(solid)], "rules": rules(a.game / "config"),
            "textures": textures, "materials": materials, "draws": rows}
    text_at = out.add(json.dumps(head).encode())
    length = out.at - text_at
    out.f.seek(0)
    out.f.write(struct.pack("<8sQQ", b"GCPACK1\0", text_at, length))
    out.f.close()
    print(f"{len(levels)} levels, {placed} placed meshes, {len(meshes)} unique, "
          f"{sum(r[2] * r[5] for r in rows) // 3:,} triangles, {len(materials)} materials, {len(textures)} textures, {out.at / 1e6:.0f} MB")
    print(f"{len(places):,} standing places, {(cover.max(1) == 1).sum():,} with half cover at best, {(cover == 2).any(1).sum():,} with full cover")
    print("left out:", {" / ".join(k): v for k, v in stats.most_common() if k[2] != "drawn"})
    print("problems:", dict(problems), sorted(lib.missing)[:20])


if __name__ == "__main__":
    main()
