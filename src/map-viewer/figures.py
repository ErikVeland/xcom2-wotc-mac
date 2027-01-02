"""Assembles the soldiers from the game's parts and bakes their animations into bone matrices."""
import collections
import numpy as np
import skeletal
from scene import matrix, mesh, structs

CLIPS = ("idle", "run", "fire", "fall", "climb")
HIDDEN = "HumanShared.Materials.Hidden"  # the game's own material for parts that are not drawn
HANG = -5000  # how far the cape swings down from the shape it was modelled in, in the engine's angle units
ANIMS = ("GameUnit_XComSoldier", "Soldier_ANIM.Anims.")
VERTEX = [("pos", "<f4", 3), ("tx", "u1", 4), ("tz", "u1", 4), ("uv", "<f4", 2), ("bones", "u1", 4), ("weights", "u1", 4), ("material", "<u4")]
Look = collections.namedtuple("Look", "body rifle fire swap cape")
KEVLAR, RIFLE = "SldCnvMed_Std.MeshesSkeletal.SM_SldCnvMed_Std_", "ConvAssaultRifle.Meshes.SM_ConvAssaultRifle_"

# These names come from the game's pawn, body part, armour and weapon archetypes. Each is (package, object).
LOOKS = {
    "Soldier": Look(
        [("SldCnvMed_Std_GD", KEVLAR + x + "_A_M") for x in ("Torso", "Arms", "Legs")]
        + [("GameUnit_XComSoldier", "BaseHead.Meshes.SM_Head"), ("Hair_MaleHairShortA", "Hair.SkeletalMeshes.SM_MaleHairShortA")],
        [("WP_AssaultRifle_CV", RIFLE + "Base", None)]
        + [("ConvAssaultRifle_SF", RIFLE + x + "A", x) for x in ("Mag", "Optic", "Reargrip", "Stock", "Trigger")]
        + [("ConvAttachments_SF", "ConvAttachments.Meshes.SM_ConvFlashLight", "Light")],
        "FF_FireConvA", {("SM_Head", 0): ("Head_CaucMale_A", "CaucMaleA.Materials.CaucMaleA")}, None),
    "AdvTrooperM1": Look([("GameUnit_AdvTrooper", "Advent_ANIM.Meshes.SM_AdvTrooper_M")],
                         [("WP_AssaultRifle_MG", "AdvAssaultRifle.Meshes.SM_AdvAssaultRifle", None)], "FF_FireMagA", {}, None),
    "AdvCaptainM1": Look([("GameUnit_AdvCaptain", "Advent_ANIM.Meshes.SM_AdvCaptain_M")],
                         [("WP_AssaultRifle_MG", "AdvAssaultRifle.Meshes.SM_AdvAssaultRifle", None)], "FF_FireMagA", {},
                         ("GameUnit_AdvCaptain", "Advent_ANIM.Meshes.SM_AdvCaptainsCape")),
}


def find(lib, package, name):
    p = lib.package(package)
    hit = p and p.find(name)
    if not hit:
        raise ValueError(f"no {name} in {package}")
    return p, hit[0]


def sockets(lib, p, s):
    """Name -> (bone, place relative to the bone)."""
    out = {}
    for r in s.sockets:
        v = lib.values(p, r)
        q, t = v["SocketName"]
        out[q.fname(t.data[0])] = (v["BoneName"][0].fname(v["BoneName"][1].data[0]),
                                   lib.place(v, {"RelativeLocation": "pos", "RelativeRotation": "rot"}))
    return out


def stay(turns, moves):
    """Take the travel out of a clip, and return its speed in units for each frame."""
    gone = moves[:, 0].copy()
    moves[:, 0] = gone[0]
    return np.linalg.norm(gone[-1] - gone[0]) / max(len(moves) - 1, 1)


class Palette:
    """One list of bone matrices for a whole figure. Equal entries are stored once."""

    def __init__(self):
        self.rows, self.at = [], {}

    def add(self, m):
        """`m` holds one 4 x 4 matrix for each frame."""
        key = m.round(4).tobytes()
        if key not in self.at:
            self.at[key] = len(self.rows)
            self.rows.append(m)
        if len(self.rows) > 256:
            raise ValueError("more bones than a byte can count")
        return self.at[key]

    def bake(self):
        """frames x bones x 3 x 4, ready for column vectors."""
        return np.stack(self.rows, 1).transpose(0, 1, 3, 2)[:, :, :3].astype("<f4")


def figure(lib, look, add_material):
    """Return the vertices, indices, draws, matrices and timing of one kind of soldier."""
    clips = {"idle": (*ANIMS, "AS_Soldier", "NO_IdleGunUpA"), "run": (*ANIMS, "AS_Soldier", "MV_RunFwdA"),
             "fire": (look.rifle[0][0], ANIMS[1], "AS_AssaultRifle", look.fire), "fall": (*ANIMS, "AS_Death", "HL_DeathFiringA"),
             "climb": (*ANIMS, "AS_Soldier", "MV_ClimbLadderUp_LoopA")}
    clips = [clips[c] for c in CLIPS]
    spans, speed = [], {}

    def poses(bones):
        """Every frame of every clip, in the mesh's own space."""
        out, at = [], 0
        spans.clear()
        for name, (package, group, anims, clip) in zip(CLIPS, clips):
            turns, moves, seconds = skeletal.clip(lib, *find(lib, package, group + anims), clip, bones)
            if name in ("run", "climb"):
                speed[name] = stay(turns, moves) * (len(moves) - 1) / seconds
            out.append(skeletal.pose(bones, turns, moves))
            spans.append([at, len(turns), round(seconds, 4)])
            at += len(turns)
        return np.concatenate(out)

    palette, vertices, indices, draws, count, lows = Palette(), [], [], [], 0, 0

    def add(p, v, i, sections, materials, name):
        """`v` already has its final bone numbers. Each part of a mesh gets its own vertices, which carry its material."""
        nonlocal count, lows
        for k, (slot, lo, tris) in enumerate(sections):
            ref = look.swap.get((name, k))
            ref = find(lib, *ref) if ref else (p, materials[slot])
            hit = ref[1] and lib.resolve(*ref)
            if not tris or not hit or hit[0].full(hit[1]) == HIDDEN:
                continue
            m = add_material(ref)
            if m < 0:
                continue
            used, where = np.unique(i[lo:lo + tris * 3], return_inverse=True)
            part = np.zeros(len(used), VERTEX)
            for f in part.dtype.names[:-1]:
                part[f] = v[f][used]
            part["material"] = m
            vertices.append(part), indices.append((where.reshape(-1) + count).astype("<u4"))
            draws.append([m, lows, tris * 3])
            count, lows = count + len(part), lows + tris * 3

    def held(p, v, i, sections, materials, name, place, slot):
        """Add a rigid part that follows one bone matrix."""
        out = np.zeros(len(v), VERTEX)
        out["pos"], out["uv"] = v["pos"] @ place[:3, :3] + place[3, :3], v["uv"]
        for f in ("tx", "tz"):
            d = (v[f][:, :3] / 127.5 - 1) @ place[:3, :3]
            d /= np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-6)
            out[f][:, :3], out[f][:, 3] = np.round((d + 1) * 127.5), v[f][:, 3]
        out["bones"][:, 0], out["weights"][:, 0] = slot, 255
        add(p, out, i, sections, materials, name)

    hand = body = None
    for package, name in look.body:
        p, r = find(lib, package, name)
        s = skeletal.skin(p, r)
        move = poses(s.bones)
        back = np.linalg.inv(skeletal.pose(s.bones, *skeletal.rest(s.bones))[0])
        at = {b.name: i for i, b in enumerate(s.bones)}
        if body is None:
            body, hand = (p, s, move, at), move[:, at["Inven_R_Hand"]]
        elif len(s.bones) != len(body[1].bones):  # hair has only a few bones, and hangs on the body's
            move = np.stack([body[2][:, body[3][b.name]] if b.name in body[3] else move[:, i] for i, b in enumerate(s.bones)], 1)
        table = np.zeros(len(s.bones), "u1")
        for b in np.unique(s.vertices["bones"][s.vertices["weights"] > 0]):
            table[b] = palette.add(back[b] @ move[:, b])
        v = np.zeros(len(s.vertices), VERTEX)
        for f in ("pos", "tx", "tz", "uv", "weights"):
            v[f] = s.vertices[f]
        v["bones"] = np.where(s.vertices["weights"] > 0, table[s.vertices["bones"]], 0)
        add(p, v, s.indices, s.sections, s.materials, name.split(".")[-1])

    grip, muzzle = palette.add(hand), None
    for package, name, socket in look.rifle:
        p, r = find(lib, package, name)
        place = np.identity(4)
        if p.cls(r) == "SkeletalMesh":
            s = skeletal.skin(p, r)
            part = (s.vertices, s.indices, s.sections, s.materials)
        else:
            v, i, sections = mesh(p, r)
            part = (v, i, [(k, lo, tris) for k, (_, lo, tris, _) in enumerate(sections)], [m for m, *_ in sections])
        if socket is None:
            rest = {b.name: m for b, m in zip(s.bones, skeletal.pose(s.bones, *skeletal.rest(s.bones))[0])}
            points = {k: at @ rest[bone] for k, (bone, at) in sockets(lib, p, s).items()}
            muzzle = points["gun_fire"][3]
        else:
            place = points[socket]
        held(p, *part, name.split(".")[-1], place, grip)

    if look.cape:  # the game moves it as cloth. Here it hangs from its collar at a fixed angle and follows the back
        p, r = find(lib, *look.cape)
        s, b = skeletal.skin(p, r), body[3][sockets(lib, body[0], body[1])["AttachCape"][0]]
        collar = matrix({"pos": s.bones[0].move})
        hang = np.linalg.inv(collar) @ matrix({"rot": (-HANG, 0, 0)}) @ collar
        back = np.linalg.inv(skeletal.pose(body[1].bones, *skeletal.rest(body[1].bones))[0])
        held(p, s.vertices, s.indices, s.sections, s.materials, "cape", hang, palette.add(back[b] @ body[2][:, b]))

    times = shots(lib, *clips[CLIPS.index("fire")])
    frame = spans[CLIPS.index("fire")][0] + round(times[0] * 30)
    return np.concatenate(vertices), np.concatenate(indices), palette.bake(), {
        "clips": spans, "speed": round(float(speed["run"]), 2), "climb": round(float(speed["climb"]), 2), "shots": times, "muzzle": (muzzle @ hand[frame])[:3].round(2).tolist(), "draws": draws}


def shots(lib, package, group, anims, clip):
    """The moments when the weapon goes off in a fire clip."""
    p, r = find(lib, package, group + anims)
    for x in p.refs(lib.values(p, r)["Sequences"][1]):
        v = lib.values(p, x)
        if p.fname(v["SequenceName"][1].data[0]) == clip:
            notes = [(round(p.f32(n["Time"]), 3), p.cls(p.i32(n["Notify"]))) for n in structs(p, v["Notifies"][1]) if "Time" in n and "Notify" in n]
            return [t for t, c in notes if c == "AnimNotify_FireWeaponVolley"]
    raise ValueError(f"no sequence {clip}")
