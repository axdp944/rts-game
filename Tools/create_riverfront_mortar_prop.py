"""Export Riverfront's exterior M224 light mortar prop and modular deploy/carry sub-assemblies."""

from create_riverfront_squad_models import Model, OUTPUT, paint


def _palette():
    return (
        paint("626650", 0.69),  # olive
        paint("454a49", 0.46),  # steel
        paint("73766a", 0.45),  # edges
        paint("202523", 0.77),  # dark
    )


def _add_baseplate(prop: Model, dx: float = 0.0, dy: float = 0.0, dz: float = 0.0) -> None:
    olive, steel, _, _ = _palette()
    prop.loft([
        (0.0 + dz, -0.09 + dx, 0.20, 0.24),
        (0.025 + dz, -0.09 + dx, 0.26, 0.29),
        (0.077 + dz, -0.07 + dx, 0.24, 0.26),
        (0.094 + dz, -0.045 + dx, 0.20, 0.22),
    ], olive, 12)
    prop.box((-0.08 + dx, dy, 0.10 + dz), (0.24, 0.17, 0.063), 0.012, steel)


def _add_bipod(prop: Model) -> None:
    olive, steel, _, _ = _palette()
    for side in (-1, 1):
        foot = (0.65, side * 0.30, 0.040)
        prop.box(foot, (0.145, 0.112, 0.071), 0.012, olive, 6)
        prop.beam(foot, (0.38, side * 0.093, 0.60), 0.055, steel, 10)
        prop.beam((0.61, side * 0.27, 0.11), (0.45, side * 0.15, 0.45), 0.075, olive, 10)
        prop.box((0.40, side * 0.10, 0.59), (0.14, 0.10, 0.10), 0.017, olive, -10)
    prop.beam((0.39, -0.11, 0.61), (0.39, 0.11, 0.61), 0.067, steel)
    prop.box((0.33, -0.105, 0.70), (0.098, 0.092, 0.085), 0.016, olive, -12)


def _add_tube(prop: Model) -> None:
    olive, steel, edges, dark = _palette()
    prop.beam((-0.04, 0.0, 0.13), (0.57, 0.0, 1.11), 0.115, steel, 24)
    prop.beam((0.25, 0.0, 0.59), (0.36, 0.0, 0.77), 0.134, olive, 18)
    prop.beam((0.53, 0.0, 1.045), (0.57, 0.0, 1.11), 0.135, edges, 24)
    prop.beam((0.57, 0.0, 1.11), (0.571, 0.0, 1.112), 0.095, dark, 24)


def _add_ammo_box(prop: Model, dx: float = 0.0, dy: float = 0.0, dz: float = 0.0) -> None:
    olive, steel, _, _ = _palette()
    prop.box((-0.37 + dx, 0.21 + dy, 0.125 + dz), (0.43, 0.23, 0.24), 0.022, olive)
    for x in (-0.50, -0.25):
        prop.box((x + dx, 0.21 + dy, 0.237 + dz), (0.038, 0.235, 0.025), 0.006, steel)


def build() -> Model:
    prop = Model()
    _add_baseplate(prop)
    _add_bipod(prop)
    _add_tube(prop)
    _add_ammo_box(prop)
    return prop


def build_carry_tube() -> Model:
    """Origin-centered 60mm mortar cannon tube along +X for shoulder carry."""
    olive, steel, edges, dark = _palette()
    prop = Model()
    prop.beam((-0.56, 0.0, 0.0), (0.58, 0.0, 0.0), 0.110, steel, 24)
    prop.beam((-0.08, 0.0, 0.0), (0.14, 0.0, 0.0), 0.132, olive, 18)
    prop.beam((0.50, 0.0, 0.0), (0.58, 0.0, 0.0), 0.130, edges, 24)
    prop.beam((0.58, 0.0, 0.0), (0.583, 0.0, 0.0), 0.090, dark, 24)
    prop.box((-0.57, 0.0, 0.0), (0.12, 0.13, 0.13), 0.015, olive)
    return prop


def build_carry_bipod() -> Model:
    """Folded origin-centered M224 bipod legs & traversing yoke for crew carry."""
    olive, steel, _, _ = _palette()
    prop = Model()
    for side in (-1, 1):
        prop.beam((-0.36, side * 0.06, 0.0), (0.34, side * 0.04, 0.0), 0.052, steel, 10)
        prop.beam((-0.26, side * 0.06, 0.0), (0.14, side * 0.05, 0.0), 0.072, olive, 10)
        prop.box((-0.37, side * 0.06, 0.0), (0.11, 0.09, 0.07), 0.012, olive)
    prop.beam((0.30, -0.10, 0.0), (0.30, 0.10, 0.0), 0.065, steel)
    prop.box((0.25, 0.0, 0.05), (0.13, 0.11, 0.09), 0.015, olive)
    return prop


def build_carry_baseplate() -> Model:
    """Origin-centered M224 baseplate for back/side pack carry."""
    prop = Model()
    _add_baseplate(prop, dx=0.08, dy=0.0, dz=-0.05)
    return prop


def build_carry_ammo_box() -> Model:
    """Origin-centered 60mm HE ammunition box with steel latches for side hand carry."""
    prop = Model()
    _add_ammo_box(prop, dx=0.37, dy=-0.21, dz=-0.125)
    return prop


def export_all() -> None:
    OUTPUT.mkdir(parents=True, exist_ok=True)
    m_base = Model()
    _add_baseplate(m_base)
    m_bipod = Model()
    _add_bipod(m_bipod)
    m_tube = Model()
    _add_tube(m_tube)
    m_ammo = Model()
    _add_ammo_box(m_ammo)

    assets = [
        ("SM_LightMortar", build()),
        ("SM_MortarBaseplate", m_base),
        ("SM_MortarBipod", m_bipod),
        ("SM_MortarTube", m_tube),
        ("SM_MortarAmmoBox", m_ammo),
        ("SM_MortarCarryTube", build_carry_tube()),
        ("SM_MortarCarryBipod", build_carry_bipod()),
        ("SM_MortarCarryBaseplate", build_carry_baseplate()),
        ("SM_MortarCarryAmmoBox", build_carry_ammo_box()),
    ]
    for name, mesh in assets:
        mesh.export(name, OUTPUT, include_tangents=True)
        print(f"MORTAR_PROP_EXPORTED {name}", flush=True)


if __name__ == "__main__":
    export_all()
