"""Exploratory OPFOR clothing geometry based on the Riverfront infantry mesh tools."""
from pathlib import Path
from create_riverfront_squad_models import Model, paint
OUT = Path(__file__).resolve().parents[1] / "SourceAssets/Riverfront/TalibanInfantry"
CLOTH = paint("a69a80", .92)
DARK_CLOTH = paint("554c42", .94)
SKIN = paint("9c7258", .85)
HAIR = paint("302b27", .96)
VEST = paint("5a6046", .9)

def head():
    m = Model()
    m.ellipsoid((.005, 0, .042), (.155, .146, .205), SKIN, 16, 24)
    m.ellipsoid((.058, 0, -.005), (.111, .125, .11), HAIR, 12, 22)
    m.ellipsoid((.078, 0, .021), (.045, .034, .041), SKIN, 8, 12)
    m.loft([(.12,-.012,.083,.080),(.145,-.012,.092,.088),(.172,-.018,.091,.088),(.197,-.023,.073,.077),(.205,-.023,.040,.045)], CLOTH, 32)
    for z in (.132,.145,.158,.171,.184):
        m.loft([(z,-.012,.091,.088),(z+.006,-.012,.094,.090),(z+.010,-.012,.091,.088)], DARK_CLOTH, 32)
    return m

def torso():
    m = Model()
    m.loft([(-.20,0,.14,.19),(-.08,0,.15,.20),(.12,0,.14,.19),(.28,0,.13,.21),(.43,0,.10,.16),(.48,0,.07,.08)], CLOTH, 28)
    m.loft([(.02,0,.15,.19),(.06,0,.16,.20),(.32,0,.14,.20),(.39,0,.11,.16)], VEST, 24)
    for y in (-.11,-.04,.04,.11):
        m.box((.145,y,.16),(.065,.061,.13),.009,DARK_CLOTH)
    return m

if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    head().export("TalibanHeadStudy", OUT)
    torso().export("TalibanTunicStudy", OUT)
