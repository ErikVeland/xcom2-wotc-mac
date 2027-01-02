"""Reads the rules of the battle from the game's settings: people, weapons, chances, and how the enemy thinks."""
import re

import figures

DIFFICULTY = 1  # Veteran, which the settings call Normal
MISSION = "SabotageCC"  # Gatecrasher
DANGER = 1  # of the first mission, before the campaign's difficulty adds to it
SQUAD = ["Soldier"] * 4
LABELS = {"Soldier": "Rookie", "AdvTrooperM1": "Trooper", "AdvCaptainM1": "Officer"}
# Which weapon settings each one's gear uses, and which decision tree. The game says this in its scripts, not its settings.
GEAR = {"Soldier": ("AssaultRifle_Conventional", "AssaultRifle_Conventional", "MEDIUM_CONVENTIONAL_RANGE", "FragGrenade", None),
        "AdvTrooperM1": ("AdvTrooperM1_Wpn", "AssaultRifle_Magnetic", None, None, "AdventTrooper"),
        "AdvCaptainM1": ("AdvCaptainM1_Wpn", "AssaultRifle_Magnetic", None, None, "AdventCaptain")}
ROOTS = ["GenericAIRoot", "GenericScamperRoot"]

# Our name for each number: the settings file, the section, and the game's name for it.
AIM, STATE, MIND = ("gamecore", "XComGame.X2AbilityToHitCalc_StandardAim"), ("gamecore", "XComGame.X2StatusEffects"), ("ai", "XComGame.XGAIBehavior")
NUMBERS = {
    "halfCover": (*AIM, "LOW_COVER_BONUS"), "fullCover": (*AIM, "HIGH_COVER_BONUS"),
    "angleNear": (*AIM, "MIN_ANGLE_TO_COVER"), "angleFar": (*AIM, "MAX_ANGLE_TO_COVER"),
    "angleTiles": (*AIM, "MAX_TILE_DISTANCE_TO_COVER"), "angleBonus": (*AIM, "MAX_ANGLE_BONUS_MOD"),
    "reaction": (*AIM, "REACTION_FINALMOD"), "reactionDash": (*AIM, "REACTION_DASHING_FINALMOD"),
    "fullSquad": (*AIM, "NormalSquadSize"), "assistFrom": (*AIM, "ReasonableShotMinimumToEnableAimAssist"),
    "assistMost": (*AIM, "MaxAimAssistScore"), "assist": (*AIM, "BaseXComHitChanceModifier"),
    "missStreak": (*AIM, "MissStreakChanceAdjustment"), "hitStreak": (*AIM, "HitStreakChanceAdjustment"),
    "lostOurs": (*AIM, "SoldiersLostXComHitChanceAdjustment"), "lostTheirs": (*AIM, "SoldiersLostAlienHitChanceAdjustment"),
    "height": ("gamecore", None, "UnitHeightAdvantage"), "heightBonus": ("gamecore", None, "UnitHeightAdvantageBonus"),
    "hunkerDefence": ("gamecore", None, "HUNKERDOWN_DEFENSE"), "hunkerDodge": ("gamecore", None, "HUNKERDOWN_DODGE"),
    "graze": ("gamecore", None, "GRAZE_DMG_MULT"),
    "markAim": ("gamecore", "XComGame.X2Effect_Marked", "ACCURACY_CHANCE_BONUS"),
    "markCritical": ("gamecore", "XComGame.X2Effect_Marked", "CRIT_CHANCE_BONUS"),
    "markCooldown": ("gamedata_soldierskills", None, "MARK_TARGET_LOCAL_COOLDOWN"),
    "fall": ("gamecore", None, "MinimumFallingDamage"), "bleedTurns": (*STATE, "BLEEDINGOUT_TURNS"), "bleedHarder": (*STATE, "BLEEDOUT_BASE"),
    "forgetAfter": ("ai", None, "RemoveAlertDataOlderThanAge"),
    "noCover": (*MIND, "CALC_NO_COVER_FACTOR"), "midCover": (*MIND, "CALC_MID_COVER_FACTOR"),
    "goodCover": (*MIND, "CALC_FULL_COVER_FACTOR"), "leaderCover": (*MIND, "CALC_FULL_COVER_FACTOR_POD_LEADER"),
    "distanceScale": (*MIND, "CALC_RANGE_LINEAR_DENOM"), "linger": (*MIND, "CURR_TILE_LINGER_PENALTY"),
    "spread": (*MIND, "DEFAULT_AI_MIN_SPREAD_DISTANCE"), "spreadLeast": (*MIND, "DEFAULT_AI_SPREAD_WEIGHT_MULTIPLIER"),
}
TASTES = {"cover": "fCoverWeight", "distance": "fDistanceWeight", "flank": "fFlankingWeight", "sight": "fEnemyVisWeight",
          "fewInSight": "fEnemyVisWeightPeak1", "friends": "fAllyVisWeight", "near": "fCloseModifier", "far": "fFarModifier"}


class Settings:
    """The game's settings files, with comments dropped and continued lines joined."""

    def __init__(self, folder):
        self.folder, self.files = folder, {}

    def text(self, name):
        if name not in self.files:
            raw = (self.folder / f"default{name}.ini").read_text("latin1")
            self.files[name] = re.sub(r"\\\\[ \t\r]*\n", "", re.sub(r";[^\n]*", "", raw))
        return self.files[name]

    def section(self, name, title):
        m = re.search(rf"^\[{re.escape(title)}\](.*?)(?=^\[|\Z)", self.text(name), re.M | re.S | re.I)
        return m[1] if m else ""

    def value(self, name, key, title=None):
        """A single value. Where there is one for each difficulty, in a list or numbered, it picks ours."""
        rows = re.findall(rf"^[ \t+.]*{key}(?:\[(\d+)\])?[ \t]*=[ \t]*(.+?)[ \t\r]*$", self.section(name, title) if title else self.text(name), re.M | re.I)
        if not rows:
            raise ValueError(f"no setting {key} in {name}")
        return dict(rows).get(str(DIFFICULTY)) or rows[DIFFICULTY if len(rows) == 4 else 0][1]

    def rows(self, name, key, title=None):
        return re.findall(rf"^[ \t+.]*{key}[ \t]*=[ \t]*\((.*)\)[ \t\r]*$", self.section(name, title) if title else self.text(name), re.M | re.I)


def fields(row):
    return {k.lower(): v.strip().strip('"') for k, v in re.findall(r'(\w+(?:\[\d+\])?)[ \t]*=[ \t]*("[^"]*"|[^,()]*)', row)}


def listed(row, name):
    """The values of name[0], name[1] and so on, in order."""
    found = re.findall(rf'\b{name}\[(\d+)\][ \t]*=[ \t]*("[^"]*"|[^,()]+)', row, re.I)
    return [v.strip().strip('"') for _, v in sorted(found, key=lambda f: int(f[0]))]


def number(text):
    v = float(text.strip().rstrip("fF"))
    return int(v) if v == int(v) else v


def harm(s, name):
    d = fields(s.value("gamedata_weapondata", name + "_BaseDamage"))
    return {"damage": int(d["damage"]), "spread": int(d["spread"]), "plusOne": int(d["plusone"]), "critical": int(d["crit"])}


def kind(s, template, label):
    def stats(title):
        rows = re.findall(r"^CharacterBaseStats\[eStat_(\w+)\]\s*=\s*(-?[\d.]+)", s.section("gamedata_characterstats", f"{title} X2CharacterTemplate"), re.M | re.I)
        return {k.lower(): float(v) for k, v in rows}
    c = stats(template) | stats(f"{template}_Diff_{DIFFICULTY}")
    if not c:
        raise ValueError(f"no character {template}")
    arms, base, table, grenade, mind = GEAR[template]

    def weapon(name):
        return number(s.value("gamedata_weapondata", name))
    steps = re.findall(rf"^{table}\[(\d+)\]\s*=\s*(-?\d+)", s.text("gamedata_weapondata"), re.M) if table else []
    if table and not steps:
        raise ValueError(f"no range table {table}")
    chance = [fields(r) for r in s.rows("gamedata_characterstats", "RandomizedBaseStats", f"{template} X2CharacterTemplate")]
    will = next((r for r in chance if r["stattype"] == "eStat_Will"), {"statamount": c["will"], "randstatamount": 0})
    return {"name": label, "template": template, "will": int(will["statamount"]), "willSpread": int(will["randstatamount"]),
            "health": int(c["hp"]), "aim": int(c["offense"]), "defence": int(c.get("defense", 0)),
            "dodge": int(c.get("dodge", 0)), "critical": int(c.get("critchance", 0)), "flank": int(c["flankingcritchance"]),
            "mobility": c["mobility"], "sight": c["sightradius"], "detection": c["detectionradius"],
            "noise": weapon(base + "_iSoundRange"), "ideal": weapon(template + "_idealRange") if mind else 0,
            "harm": harm(s, arms), "clip": weapon(base + "_iClipSize"), "breaks": weapon(base + "_iEnvironmentDamage"), "range": [int(v) for _, v in sorted(steps, key=lambda p: int(p[0]))],
            "figure": list(figures.LOOKS).index(template), "mind": mind, "marks": template == "AdvCaptainM1",
            "grenade": grenade and {"harm": harm(s, grenade), "range": weapon(grenade + "_Range"), "radius": weapon(grenade + "_Radius"),
                                    "noise": weapon(grenade + "_iSoundRange"), "breaks": weapon(grenade + "_iEnvironmentDamage")}}


def nerve(s):
    """What a soldier's will loses on meeting an enemy, and with a wound."""
    def event(name):
        return fields(s.rows("gamecore", name + "WillRollData", "XComGame.X2EventListener_DefaultWillEvents")[0])
    met, hurt = event("SawEnemyUnit"), event("Wounded")
    return {"willSight": number(met["willlossstatmultiplier"]), "willChance": number(met["willlosschance"]),
            "willMost": number(met["maxwillpercentagelostpermission"]), "willHurt": number(hurt["willlossstatmultiplier"])}


def trees(s, roots):
    """Every node of the decision trees that can be reached from the roots."""
    nodes = {}
    for row in s.rows("ai", "Behaviors"):
        f = fields(row)
        nodes[f["behaviorname"].lower()] = {"type": f.get("nodetype", ""), "children": listed(row, "Child"), "values": listed(row, "Param")}
    minds = {gear[4] for gear in GEAR.values() if gear[4]}
    out, todo = {}, list(roots)
    while todo:
        name = todo.pop()
        for full in [name] + [m + name for m in minds if name.startswith("::")]:
            key = full.lower()
            if key in nodes and key not in out:
                out[key] = nodes[key]
                todo += nodes[key]["children"]
    return out


def jobs(s, mission):
    title = "XComGame.X2AIJobManager"
    known = {fields(r)["jobname"]: r for r in s.rows("aijobs", "JobListings", title)}
    row = next(r for r in s.rows("aijobs", "MissionJobs", title) if fields(r)["missiontype"] == mission)
    return [{"name": n, "engaged": fields(known[n]).get("brequiresengagement", "false").lower() == "true",
             "takers": [t for t in listed(known[n], "ValidChar") if t in GEAR]} for n in listed(row, "Job")]


def tastes(s):
    """How much each kind of move cares about cover, distance and so on. What a row leaves out counts for nothing."""
    rows = [fields(r) for r in s.rows("ai", "m_arrMoveWeightProfile")]
    return {r["profile"].lower(): {ours: number(r.get(theirs.lower(), "1" if "Modifier" in theirs else "0")) for ours, theirs in TASTES.items()} for r in rows}


def groups(s):
    """The enemy groups of the mission, and where each one starts and patrols."""
    danger = DANGER + int(s.value("gamedata", "CampaignDiffModOnMissionDiff"))
    plan = next(r for r in s.rows("schedules", "MissionSchedules") if fields(r)["scheduleid"] == f"{MISSION}_D{danger}_Standard")
    depth = number(fields(plan)["encounterzonepatroldepth"])
    teams = {fields(r)["encounterid"]: listed(r, "ForceSpawnTemplateNames") for r in s.rows("encounters", "ConfigurableEncounters")}
    places = [fields(r) for r in re.findall(r"PrePlacedEncounters\[\d+\]\s*=\s*\(([^)]*)\)", plan)]
    return ([teams[p["encounterid"]] for p in places],
            [{"along": number(p["encounterzoneoffsetalonglop"]), "width": number(p["encounterzonewidth"]), "depth": depth} for p in places],
            number(fields(plan)["idealxcomspawndistance"]), number(fields(plan)["minxcomspawndistance"]))


def rules(config):
    s, count = Settings(config), {}
    pods, zones, start, least = groups(s)
    everyone = SQUAD + [t for pod in pods for t in pod]

    def person(template):
        count[template] = count.get(template, 0) + 1
        label = LABELS[template]
        return kind(s, template, f"{label} {count[template]}" if everyone.count(template) > 1 else label)
    numbers = {ours: number(s.value(name, key, title)) for ours, (name, title, key) in NUMBERS.items()}
    return {"squad": [person(t) for t in SQUAD], "pods": [[person(t) for t in pod] for pod in pods], "zones": zones, "start": start, "least": least,
            "numbers": {**numbers, **nerve(s), "difficulty": DIFFICULTY, "markTurns": 2},  # the script sets how long a mark lasts
            "minds": {"trees": trees(s, ROOTS), "tastes": tastes(s), "jobs": jobs(s, MISSION)}}
