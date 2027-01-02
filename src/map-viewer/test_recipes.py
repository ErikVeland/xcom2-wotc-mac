"""Checks the material rules. Needs no game files."""
import pathlib, re, struct, types, unittest
from recipes import FAMILIES, FLAGS, FLAT, MASKS, WHITE, recipe
from scene import painted, switches


def made(base, on=(), textures=(), blend=None, **numbers):
    """Resolve a made-up material whose textures are numbered from 0 in the order given."""
    names = list(textures)
    m = {"base": "X." + base, "on": set(on), "textures": {n: n for n in names}, "blend": blend,
         "scalars": {k: v for k, v in numbers.items() if not isinstance(v, tuple)},
         "vectors": {k: v for k, v in numbers.items() if isinstance(v, tuple)}}
    return recipe(m, lambda name: names.index(name) if name in names else -1)


def flags(o):
    return {k for k, v in FLAGS.items() if o["flags"] & v}


class RecipeTest(unittest.TestCase):
    def test_shader_lists_match(self):
        text = (pathlib.Path(__file__).parent / "Shaders.metal").read_text()
        self.assertEqual([x.strip().lower() for x in re.search(r"enum \{ (Props.*?) \}", text)[1].split(",")],
                         list(FAMILIES))
        values = [int(x) for x in re.findall(r"= (\d+)", re.search(r"enum \{ ThreeLayers.*?\}", text, re.S)[0])]
        self.assertEqual(values, list(FLAGS.values())[:len(values)])

    def test_prop_keeps_its_tint_strength_and_glows_only_when_switched_on(self):
        o, lacking = made("Props_SD_Opaque", textures=["Diffuse", "Normal", "Masks"], TintColor=(.1, .2, .3, .5), EmissiveScale=4.0)
        self.assertEqual((o["tint"], flags(o), lacking), ([.1, .2, .3, .5], set(), []))
        o, _ = made("Props_SD_Opaque", ["Emissive_Alpha"], ["Diffuse", "Normal", "Masks"], EmissiveColor=(1, .5, 0, 1), EmissiveScale=4.0)
        self.assertEqual((o["glow"], flags(o)), ([4, 2, 0], {"glow_square"}))

    def test_prop_without_masks_lacks_nothing(self):
        o, lacking = made("Props_SD_Opaque", ["NoMasksMap", "NoNormalMap", "Emissive_Alpha"], ["Diffuse"])
        self.assertEqual((o["masks"], o["normal"][0], flags(o), lacking), (MASKS, FLAT, set(), []))

    def test_tiling_needs_its_switch(self):
        self.assertEqual(made("Props_SD_Opaque", TileU=3.0)[0]["tile"], [1, 1])
        self.assertEqual(made("Props_SD_Opaque", ["TileUV"], TileU=3.0)[0]["tile"], [3, 1])

    def test_only_masked_materials_are_cut(self):
        self.assertFalse(made("Props_SD", ["OpacityMask"], blend="BLEND_Opaque")[0]["cut"])
        self.assertTrue(made("Props_SD", ["OpacityMask"], blend="BLEND_Masked")[0]["cut"])

    def test_ground_layers(self):
        names = [a + b for a in ("Bottom", "Mid", "Top") for b in ("_Diffuse", "_Normal")] + ["BlendMask"]
        o, lacking = made("Terrains_VP", ["ThreeTexBlend"], names, Top_Specular=.2)
        self.assertEqual((o["colour"], o["normal"], o["masks"], o["reflect"][2], lacking), ([0, 2, 4], [1, 3, 5], 6, .2, []))
        o, lacking = made("Terrains_VP", ["NoBlending"], names)
        self.assertEqual((o["colour"], flags(o), lacking), ([WHITE, 2, WHITE], {"mid_only"}, []))

    def test_soldiers(self):
        o, lacking = made("SoldierArmorCustomizable_TC", ["Use Two Color Tint"], ["Diffuse", "Normal", "Masks"], **{"Primary Color": (.1, .2, .3, 1), "Secondary Color": (.4, .5, .6, 1)})
        self.assertEqual((o["tint"], o["metal"], flags(o), lacking), ([.1, .2, .3, 1], [.4, .5, .6, 1], {"second_tint"}, []))
        o, lacking = made("M_HairCustomizable", textures=["DiffuseMask", "Normal"], blend="BLEND_Masked")
        self.assertEqual((o["cut"], flags(o), lacking), (True, {"hair", "cut_green"}, []))
        o, _ = made("WeaponCustomizable_TC", ["MetalMask_Alpha"], ["Diffuse", "Normal", "Masks"], **{"Primary Color": (1, 0, 0, 1)})
        self.assertEqual((o["tint"][3], flags(o)), (0, {"metal"}))  # the tint has its own switch

    def test_missing_texture_and_unknown_material_are_reported(self):
        self.assertEqual(made("Vegetations_VO", textures=["Diffuse", "Normal"])[1], ["Masks"])
        self.assertEqual(made("Never_Seen")[1], ["a recipe"])


class NativeTest(unittest.TestCase):
    def package(self, data, names=()):
        return types.SimpleNamespace(b=data, names=names, start=lambda r: (0, [], 0),
                                     exports={1: types.SimpleNamespace(offset=0, size=len(data))})

    def test_switches_are_found_between_other_data(self):
        row = lambda name, value: struct.pack("<4i", name, 0, value, 1) + bytes(16)
        p = self.package(b"\xff" * 7 + row(1, 1) + row(2, 0) + b"\xff" * 5, ["None", "TileUV", "Emissive"])
        self.assertEqual(switches(p, 1, {"TileUV", "Emissive"}), {"TileUV": 1, "Emissive": 0})

    def test_placed_paint_is_stored_blue_first(self):
        data = struct.pack("<4iB4I", 1, 0, 0, 0, 1, 4, 2, 4, 2) + bytes([1, 2, 3, 4, 5, 6, 7, 8])
        self.assertEqual(painted(self.package(data), 1).tolist(), [[3, 2, 1, 4], [7, 6, 5, 8]])
        self.assertIsNone(painted(self.package(bytes(60)), 1))


if __name__ == "__main__":
    unittest.main()
