"""Turns a material's parameters and switches into the numbers that Shaders.metal needs.

The rules follow the game's own materials. README.md says which parts are still a guess.
"""
FAMILIES = ("props", "layers", "alien", "plant", "glass", "unlit", "soldier")
FLAGS = {name: 1 << i for i, name in enumerate((
    "three_layers", "solid_top", "mid_only", "mask_reflects_bottom", "mask_reflects_mid",  # painted layers
    "glow_square", "glow_ramp", "glow_mask", "glow_paint", "glow_colour",                  # where a surface glows
    "metal", "metal_middle", "reflect_map", "dirt",                                        # props
    "cut_mask", "cut_blue", "cut_colour", "blended", "led", "select",
    "second_tint", "skin", "hair", "eyes", "cut_green"))}                                  # soldiers
WHITE, FLAT, MASKS = -1, -2, -3  # built-in 1x1 textures: white, a flat normal, and masks that change nothing
SKIN_SHINE = 0.25  # a guess: the skin masks read 0.16, and real skin reflects about 0.04
SKIP = ("M_DecalLight", "M_Master_Lightbeam")  # additive light cards, not surfaces


def recipe(m, add):
    """Return the shader's view of a material, and what it had to do without.

    `add` turns a texture reference into an index in the pack, or -1 when the file has no such texture.
    """
    base, on, scalars, vectors = m["base"].split(".")[-1], m["on"], m["scalars"], m["vectors"]
    lacking, flags = [], set()

    def tex(name, other=WHITE):
        i = add(m["textures"].get(name))
        if i < 0:
            lacking.append(name)
        return i if i >= 0 else other

    def num(name, other=1.0):
        return scalars.get(name, other)

    def vec(name, other=(0, 0, 0, 0)):
        return list(vectors.get(name, other))

    o = {"family": "props", "colour": [WHITE] * 3, "normal": [FLAT] * 3, "masks": MASKS, "extra": WHITE,
         "tint": [1, 1, 1, 0], "glow": [0, 0, 0], "reflect": [1, 1, 1], "metal": [0, 0, 0, 0],
         "tile": [1, 1], "sharp": [1, 1], "rough": num("RoughnessScale")}

    def glow(colour, scale):
        o["glow"] = [c * scale for c in colour[:3]]

    if base.startswith("Props_SD") or base in ("Alien_Props_Opaque", "Vhehicles_TC"):
        o["colour"][0] = tex("Diffuse")
        if "NoNormalMap" not in on:
            o["normal"][0] = tex("Normal", FLAT)
        if "NoMasksMap" not in on:
            o["masks"] = tex("Masks", MASKS)
        o["tint"], o["reflect"] = vec("TintColor", (1, 1, 1, 0)), [num("SpecularScale")] * 3
        if "TileUV" in on:
            o["tile"] = [num("TileU"), num("TileV")]
        if "MetalMask_Alpha" in on or "MetalMask_Alpha128" in on:
            o["metal"] = vec("MetalColor")
            flags |= {"metal", "metal_middle"} if "MetalMask_Alpha128" in on else {"metal"}
        kind = ("glow_ramp" if "Emissive_Alpha255" in on else "glow_mask" if "Emissive_AuxMask" in on else
                "glow_square" if on & {"Emissive_Alpha", "Emissive"} else None)
        if kind and "NoMasksMap" not in on:
            flags.add(kind)
            glow(vec("EmissiveColor", (1, 1, 1, 1)), num("EmissiveScale") * (num("EmissToDScale") if "UseToDEmissive" in on else 1))
            if kind == "glow_mask":
                o["extra"] = tex("Emissive_Mask")
        if "OpacityMask" in on and m.get("blend") == "BLEND_Masked":
            flags.add("cut_mask")
        if base == "Alien_Props_Opaque":
            o["family"] = "alien"
            if "Specular_Map" in on:
                o["extra"] = tex("SpecularMap")
                flags.add("reflect_map")
            if not flags & {"metal", "glow_square", "glow_ramp"}:  # otherwise the same channel has another job
                flags.add("dirt")
    elif base in ("AlienUnit_TC", "Alien_SD_SSS", "WeaponCustomizable_TC", "Skin_SD"):  # these use the masks as props do
        o["colour"][0], o["normal"][0], o["masks"] = tex("Diffuse"), tex("Normal", FLAT), tex("Masks", MASKS)
        o["reflect"] = [num("SpecularScale", num("SpecMultiplier"))] * 3
        if base == "AlienUnit_TC":
            o["tint"] = vec("TintColor", (1, 1, 1, 0))
        elif "Use Tint" in on:
            o["tint"] = [*vec("Primary Color", (1, 1, 1))[:3], 1]
        if "MetalMask_Alpha" in on:
            o["metal"] = vec("MetalColor")
            flags.add("metal")
        if on & {"Emissive_Alpha", "Emissive_Alpha255"}:
            flags.add("glow_ramp" if "Emissive_Alpha255" in on else "glow_square")
            glow(vec("EmissiveColor", (1, 1, 1, 1)), num("EmissiveScale"))
    elif base == "SoldierArmorCustomizable_TC":  # metal holds the second colour
        o.update(family="soldier", masks=tex("Masks", MASKS), reflect=[num("SpecularScale")] * 3)
        o["colour"][0], o["normal"][0] = tex("Diffuse"), tex("Normal", FLAT)
        o["tint"], o["metal"] = [*vec("Primary Color", (1, 1, 1))[:3], 1], [*vec("Secondary Color", (1, 1, 1))[:3], 1]
        flags.add("second_tint")
    elif base in ("SkinCustomizable_TC", "HeadCustomizable_Scars_TC"):
        o.update(family="soldier", masks=tex("Masks", MASKS), reflect=[SKIN_SHINE * num("SpecularScale")] * 3)
        o["colour"][0], o["normal"][0] = tex("Diffuse"), tex("Normal", FLAT)
        o["tint"] = [*vec("SkinColor", (1, 1, 1))[:3], 1]
        flags.add("skin")
    elif base == "TC_Flags":
        o.update(reflect=[num("SPC", 0.05)] * 3, rough=num("Roughness"))
        o["colour"][0] = tex("Flag_DIF")
    elif base == "EyesCustomizable_TC":
        o.update(family="soldier", masks=tex("DepthAndIrisMask", MASKS), reflect=[0.04] * 3)
        o["colour"][0] = tex("Diffuse")
        o["tint"] = [*vec("EyeColor", (1, 1, 1))[:3], 1]
        flags.add("eyes")
    elif base == "M_HairCustomizable":
        o.update(family="soldier", masks=tex("DiffuseMask", MASKS), rough=num("Roughness"), reflect=[num("Specularity", 0.02)] * 3,
                 metal=[num("DarkenRootColor", 0.2), 0, 0, 0])
        o["normal"][0], o["tint"] = tex("Normal", FLAT), [*vec("HairColor", (1, 1, 1))[:3], 1]
        flags |= {"hair", "cut_green"}
    elif base in ("Terrains_VP", "Buildings_VP"):
        layers = ["Mid"] if "NoBlending" in on else ["Bottom", "Mid", "Top"] if "ThreeTexBlend" in on else ["Bottom", "Mid"]
        o["family"], o["reflect"] = "layers", [0, 0, 0]
        for name in layers:
            i = ("Bottom", "Mid", "Top").index(name)
            o["colour"][i], o["normal"][i] = tex(name + "_Diffuse"), tex(name + "_Normal", FLAT)
            o["reflect"][i] = num(name + "_Specular")
        if "NoBlending" in on:
            o["rough"] = 1
            flags.add("mid_only")
        else:
            o["masks"] = tex("BlendMask", MASKS)
        o["sharp"] = [num("RedChannelSharpness"), num("GreenChannelSharpness")]
        flags |= {f for f, s in (("three_layers", "ThreeTexBlend"), ("solid_top", "TopSolidBlend"),
                                 ("mask_reflects_bottom", "Bottom_SPCMask_BCh"), ("mask_reflects_mid", "Mid_SPCMask_BCh")) if s in on}
        if base == "Terrains_VP":
            o["tile"] = [num("TileUV")] * 2
            if "UseEmissive" in on:
                flags.add("glow_paint")
                glow(vec("EmissiveColor"), num("EmissiveScale") * num("EmissToDScale"))
        else:
            o["tile"] = [num("TileX") * num("TileXY"), num("TileY") * num("TileXY")]
    elif base == "Vegetations_VO":
        o.update(family="plant", masks=tex("Masks", MASKS), reflect=[num("SpecularScale")] * 3,
                 metal=[num("TransmissionScale", 0.5), 0, 0, 0], tile=[num("TileU"), num("TileV")])
        o["colour"][0], o["normal"][0] = tex("Diffuse"), tex("Normal", FLAT)
        if "NoOpacityMask" not in on:
            flags.add("cut_blue")
    elif base == "M_Glass":  # metal holds how much of the texture's alpha to use, then a fixed opacity
        o.update(family="glass", reflect=vec("SpecularColor")[:3], rough=0.1, metal=[1, 0, 0, 0])
        o["colour"][0], o["normal"][0] = tex("Diffuse"), tex("Normal", FLAT)
        flags.add("blended")
    elif base == "Master_Prop_GlassSignage":
        o.update(family="glass", reflect=[0.04] * 3, rough=num("GlassRoughness"), metal=[0, num("GlassOpacity"), 0, 0])
        o["colour"][0] = tex("TextureSign")
        flags.add("blended")
    elif base == "M_Water_Standing_Top":
        o.update(family="glass", tint=[0, 0, 0, 1], reflect=[1, 1, 1], rough=0.05, metal=[0, 0.15, num("NML_Strength"), 0],
                 tile=[num("Tling_Scale")] * 2)
        o["normal"][0] = tex("Wave_NML", FLAT)
        flags.add("blended")
    elif base == "M_Water_Standing_Bottom":
        o.update(tint=[*vec("Murk_Color")[:3], num("Murkiness")], reflect=[0.04] * 3, rough=0.3)
        o["colour"][0] = tex("Floor_Texture")
    elif base == "M_OpaqueGlass":
        o.update(tint=[*vec("DiffuseRGB")[:3], 1], reflect=vec("SpecRGB")[:3], rough=1 - num("Gloss"))
    elif base == "Master_Prop_SimpleMetal":
        o.update(tint=[*vec("DiffuseColor")[:3], 1], reflect=vec("SpecularColor")[:3], rough=num("Roughness"))
    elif base == "DEV_Sign":
        o.update(tint=[0, 0, 0, 1], reflect=[0.04] * 3, rough=num("Roughness"))
        flags.add("glow_colour")
        glow(vec("Emissive"), vec("Emissive")[3])
    elif base == "M_DecoCylingerLight":
        o.update(family="unlit", tint=[*vec("EmissiveColor")[:3], vec("EmissiveColor")[3] * num("EmissToDScale")])
    elif base == "PROP_DifEms_Nrm":
        o.update(reflect=[0.04] * 3, rough=0.5, glow=[num("EmsValue")] * 3)
        o["colour"][0], o["normal"][0] = tex("Diffuse"), tex("Normal", FLAT)
        o["masks"] = o["colour"][0]  # its alpha is the glow area
        flags.add("glow_colour")
    elif base in ("DESTRUCTION_DECO", "DESTRUCTION_INTERIORFACE"):
        o.update(reflect=[0.001] * 3, rough=0.9)
        o["colour"][0] = tex("Damage_Diffuse" if base.endswith("DECO") else "Diffuse_Damage")
        o["normal"][0] = tex("Damage_Normal", FLAT)
    elif base in ("Master_Prop_Signage_Switch", "M_Billboard_Master", "Hologram_Translucent"):
        sign = {"M_Billboard_Master": "Texture_Array", "Hologram_Translucent": "Diffuse"}.get(base, "TextureSign")
        o.update(family="unlit", tint=[1, 1, 1, num("Brightness")])
        o["colour"][0] = tex(sign)
        if "LED" in on:
            o["metal"] = [num("LED_Matrix_X"), num("LED_Matrix_Y"), 0, 0]
            flags.add("led")
        if "Opacity_Masked" in on:
            flags.add("cut_colour")
    elif base == "M_RoadSignLight":
        o.update(family="unlit", tint=[*vec("LEDColor")[:3], 1], metal=vec("LEDSelect"), tile=vec("TileXY")[:2])
        o["colour"][0] = tex("LEDMasks")
        flags |= {"blended", "select"}
    else:
        lacking.append("a recipe")
        name = next((n for n in m["textures"] if "iff" in n), None)
        if name:
            o["colour"][0] = tex(name)
    o.update(family=FAMILIES.index(o["family"]), flags=sum(FLAGS[f] for f in flags),
             cut=any(f.startswith("cut") for f in flags), blended="blended" in flags)
    return o, lacking
