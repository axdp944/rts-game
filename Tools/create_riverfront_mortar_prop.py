"""Export Riverfront's stylized exterior mortar prop."""

from create_riverfront_squad_models import Model, OUTPUT, paint


def build():
    prop = Model()
    olive = paint("626650", .69)
    steel = paint("454a49", .46)
    edges = paint("73766a", .45)
    dark = paint("202523", .77)
    # An oversized base and visible support silhouette read at RTS zoom.
    prop.loft([(0.0, -.09, .20, .24), (.025, -.09, .26, .29), (.077, -.07, .24, .26),
               (.094, -.045, .20, .22)], olive, 12)
    prop.box((-.08, 0, .10), (.24, .17, .063), .012, steel)
    for side in (-1, 1):
        foot = (.65, side * .30, .040)
        prop.box(foot, (.145, .112, .071), .012, olive, 6)
        prop.beam(foot, (.38, side * .093, .60), .055, steel, 10)
        prop.beam((.61, side * .27, .11), (.45, side * .15, .45), .075, olive, 10)
        prop.box((.40, side * .10, .59), (.14, .10, .10), .017, olive, -10)
    prop.beam((.39, -.11, .61), (.39, .11, .61), .067, steel)
    prop.beam((-.04, 0, .13), (.57, 0, 1.11), .115, steel, 24)
    prop.beam((.25, 0, .59), (.36, 0, .77), .134, olive, 18)
    prop.beam((.53, 0, 1.045), (.57, 0, 1.11), .135, edges, 24)
    prop.beam((.57, 0, 1.11), (.571, 0, 1.112), .095, dark, 24)
    prop.box((.33, -.105, .70), (.098, .092, .085), .016, olive, -12)
    prop.box((-.37, .21, .125), (.43, .23, .24), .022, olive)
    for x in (-.50, -.25):
        prop.box((x, .21, .237), (.038, .235, .025), .006, steel)
    return prop


if __name__ == "__main__":
    OUTPUT.mkdir(parents=True, exist_ok=True)
    build().export("SM_LightMortar", OUTPUT, include_tangents=True)
