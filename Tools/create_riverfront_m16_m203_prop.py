"""Build the exterior M16A1 + M203 display mesh for Riverfront."""

from create_riverfront_m4_variants import axial, magazine, plate
from create_riverfront_squad_models import Model, OUTPUT, paint


PARKERIZED = paint("4d5356", .46)
ANODIZED = paint("3e4446", .49)
EDGE = paint("626869", .40)
POLYMER = paint("353939", .74)
RUBBER = paint("292d2c", .84)
SHADOW = paint("191d1e", .78)
GUARD = paint("404544", .71)


def stock_and_receiver(prop):
    plate(prop, [(-.398,.036),(-.340,.038),(-.199,.027),(-.166,.016),(-.168,-.020),
                 (-.383,-.093),(-.402,-.091)], .061, POLYMER, .11)
    prop.box((-.401,0,-.027),(.017,.065,.125),.006,RUBBER,-3)
    for z in (-.077,-.060,-.043,-.026,-.009,.008,.025):
        prop.box((-.405+z*.05,0,z),(.006,.057,.005),.0019,POLYMER,-3)
    axial(prop,[(-.183,.020),(-.169,.021),(-.155,.021)],ANODIZED,z=.008)
    plate(prop,[(-.169,.020),(-.151,.039),(.052,.039),(.070,.022),(.067,-.017),
                (-.145,-.021),(-.167,-.002)], .045, PARKERIZED, .09)
    plate(prop,[(-.163,-.012),(.052,-.012),(.055,-.060),(.002,-.072),(-.046,-.071),
                (-.080,-.040),(-.133,-.041),(-.158,-.033)], .041, ANODIZED, .08)
    prop.box((.015,0,-.042),(.072,.049,.047),.004,ANODIZED,-7)
    for side in (-1,1):
        for x,z in ((-.148,-.024),(-.098,-.025),(-.062,-.033),(.044,-.023)):
            prop.beam((x,side*.019,z),(x,side*.024,z),.008,EDGE,10)
    prop.box((-.026,.023,.010),(.095,.006,.024),.003,SHADOW)
    prop.box((-.026,.027,.010),(.085,.005,.017),.002,ANODIZED)
    prop.box((-.010,.030,.016),(.025,.004,.006),.0015,EDGE)
    prop.beam((-.072,.028,-.002),(.021,.028,-.002),.004,PARKERIZED,8)
    prop.loft([(-.145,-.153,.021,.017),(-.139,-.154,.022,.018),(-.113,-.142,.020,.016),
               (-.083,-.128,.018,.016),(-.062,-.119,.021,.018),(-.038,-.117,.025,.020)],POLYMER)
    plate(prop,[(-.112,-.043),(-.023,-.045),(-.024,-.083),(-.097,-.086)],
          .015,ANODIZED,.05,opening=[(-.100,-.049),(-.034,-.051),(-.035,-.076),(-.091,-.080)])
    magazine(prop, polymer=False)


def handle_and_front(prop):
    plate(prop,[(-.163,.040),(.055,.041),(.037,.089),(.015,.108),(-.147,.108),(-.165,.080)],
          .036,ANODIZED,.06,opening=[(-.143,.053),(.037,.053),(.024,.080),(.006,.093),(-.130,.093),(-.143,.080)])
    prop.box((-.144,0,.107),(.032,.039,.016),.003,ANODIZED)
    prop.beam((-.144,-.023,.103),(-.144,.023,.103),.013,PARKERIZED,12)
    axial(prop,[(.050,.022),(.070,.024),(.076,.023)], ANODIZED,z=.008)
    axial(prop,[(.072,.017),(.315,.014),(.459,.011),(.463,.014),(.490,.014)], PARKERIZED,z=.011)
    axial(prop,[(.490,.008),(.4905,.008)],SHADOW,z=.011)
    plate(prop,[(.293,.021),(.335,.021),(.330,.081),(.320,.095),(.310,.083)],
          .023,ANODIZED,.07,opening=[(.303,.034),(.326,.034),(.323,.069),(.320,.077),(.314,.070)])
    prop.box((.318,0,.085),(.008,.015,.010),.002,ANODIZED)

    # Vents are dark, rounded surface inlays on the solid handguard shell.
    plate(prop,[(.062,.035),(.077,.054),(.279,.044),(.303,.031),(.302,-.027),(.066,-.031)],
          .065,GUARD,.10)
    for side in (-1,1):
        prop.box((.180,side*.031,-.024),(.217,.008,.009),.002,POLYMER)
        for z,start in ((.024,.089),(.005,.101)):
            for step in range(8):
                x = start + step * .024
                prop.ellipsoid((x,side*.032,z),(.013,.005,.011),SHADOW,5,10)
    # The folded sight is decorative and sits low against the handguard.
    prop.box((.242,0,.047),(.074,.025,.014),.003,ANODIZED)
    for side in (-1,1):
        prop.box((.241,side*.013,.056),(.064,.006,.008),.002,PARKERIZED)
    prop.box((.268,0,.056),(.010,.030,.009),.002,ANODIZED)


def launcher(prop):
    plate(prop,[(.057,-.026),(.158,-.027),(.165,-.074),(.142,-.111),(.075,-.109),(.052,-.085)],
          .066,ANODIZED,.08)
    prop.box((.190,0,-.032),(.245,.053,.017),.004,ANODIZED)
    axial(prop,[(.117,.033),(.135,.038),(.283,.035),(.343,.035),(.345,.033)],PARKERIZED,z=-.088)
    axial(prop,[(.345,.025),(.3455,.025)],SHADOW,z=-.088)
    axial(prop,[(.126,.035),(.130,.041),(.251,.039),(.259,.036)],POLYMER,z=-.088)
    for i in range(11):
        x = .133 + i*.011
        radius = .044 - i*.00022
        axial(prop,[(x,radius-.005),(x+.002,radius),(x+.005,radius),(x+.008,radius-.005)],
              POLYMER,z=-.088,sides=20)
    plate(prop,[(.064,-.093),(.129,-.099),(.120,-.138),(.079,-.147),(.066,-.135)],
          .015,ANODIZED,.05,opening=[(.072,-.102),(.121,-.106),(.113,-.131),(.084,-.139),(.074,-.132)])
    for side in (-1,1):
        for x,z in ((.067,-.059),(.112,-.092)):
            prop.beam((x,side*.03,z),(x,side*.035,z),.008,EDGE,10)


if __name__ == "__main__":
    mesh = Model()
    stock_and_receiver(mesh)
    handle_and_front(mesh)
    launcher(mesh)
    OUTPUT.mkdir(parents=True, exist_ok=True)
    mesh.export("SM_M16A1_M203_Art", OUTPUT, include_tangents=True)
