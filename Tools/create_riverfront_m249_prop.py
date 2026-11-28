"""Build the exterior-only M249 prop used by Riverfront's automatic riflemen."""

from create_riverfront_m4_variants import axial, plate, rail
from create_riverfront_squad_models import Model, OUTPUT, paint


STEEL = paint("454b4e", .46)
UPPER = paint("363c3e", .48)
EDGE = paint("656862", .39)
POLYMER = paint("313433", .74)
RUBBER = paint("262827", .84)
RECESS = paint("181c1c", .72)
OLIVE = paint("62624a", .79)
BINDING = paint("444735", .84)
BRASS = paint("846b47", .39)


def housing(prop):
    plate(prop, [(-.222,.050),(-.194,.071),(.094,.070),(.138,.029),
                 (.117,-.056),(-.196,-.065),(-.224,-.030)], .070, STEEL, .08)
    plate(prop, [(-.220,.065),(-.202,.088),(.065,.090),(.107,.075),(.120,.048),
                 (-.201,.050)], .077, UPPER, .08)
    plate(prop, [(-.200,-.047),(.093,-.045),(.069,-.077),(-.162,-.083),(-.197,-.070)],
          .058, UPPER, .08)
    rail(prop, -.182,.051,.094)
    for side in (-1, 1):
        prop.box((-.047,side*.035,.019),(.304,.012,.019),.003,UPPER)
        prop.box((-.047,side*.041,.024),(.285,.004,.005),.001,EDGE)
        for x,z in [(-.191,-.033),(-.11,.009),(-.036,.009),(.047,.009),(.102,-.028)]:
            prop.beam((x,side*.034,z),(x,side*.044,z),.010,EDGE,10)
        prop.box((-.162,side*.018,.100),(.047,.013,.024),.005,UPPER)
    prop.box((.047,.036,-.016),(.085,.026,.044),.007,UPPER)
    prop.box((.005,-.035,.021),(.119,.020,.028),.004,RECESS)
    prop.box((-.013,-.046,.010),(.079,.006,.009),.002,EDGE)


def furniture(prop):
    # Lofts give the stock a narrow neck, a dipped cheek line, and a broad pad.
    stock = [(-.391,-.020,.031,.064),(-.378,-.020,.035,.066),(-.346,-.024,.035,.058),
             (-.322,-.023,.031,.043),(-.302,-.016,.027,.030),(-.274,-.013,.026,.028),
             (-.247,-.009,.028,.033),(-.211,.001,.031,.045)]
    first_vertex = len(prop.positions)
    first_index = len(prop.indices)
    prop.loft([(x,z,rz,ry) for x,z,ry,rz in stock], POLYMER)
    for i in range(first_vertex, len(prop.positions)):
        z,y,x = prop.positions[i]
        nz,ny,nx = prop.normals[i]
        prop.positions[i] = (x,y,z)
        prop.normals[i] = (nx,ny,nz)
    # Exchanging axes flips the winding already calculated by Model.tri.
    for i in range(first_index, len(prop.indices), 3):
        prop.indices[i+1], prop.indices[i+2] = prop.indices[i+2], prop.indices[i+1]
    prop.box((-.394,0,-.021),(.020,.072,.135),.008,RUBBER,-5)
    for z in (-.069,-.053,-.037,-.021,-.005,.011,.027):
        prop.box((-.402+z*.08,0,z),(.006,.062,.006),.002,POLYMER)
    prop.loft([(-.162,-.160,.023,.018),(-.153,-.159,.024,.020),(-.127,-.144,.021,.018),
               (-.103,-.134,.020,.017),(-.082,-.123,.021,.018),(-.061,-.119,.023,.021)], POLYMER)
    for z in (-.148,-.140,-.132,-.124,-.116,-.108):
        prop.box((-.134+(z+.103)*.56,0,z),(.033,.039,.003),.001,RUBBER,14)
    plate(prop,[(-.123,-.068),(-.043,-.067),(-.046,-.108),(-.106,-.115)],
          .016,UPPER,.04,opening=[(-.112,-.073),(-.051,-.074),(-.055,-.101),(-.100,-.107)])


def front(prop):
    axial(prop, [(.22,.016),(.320,.016),(.350,.014),(.485,.013),
                 (.491,.016),(.505,.016),(.509,.019),(.532,.019)], UPPER, z=.009)
    axial(prop, [(.532,.013),(.533,.013)], RECESS, z=.009)
    axial(prop, [(.205,.019),(.332,.018),(.348,.021),(.377,.019)], STEEL, z=-.029)
    plate(prop,[(.299,.020),(.344,.018),(.339,.065),(.334,.082),(.319,.082),(.309,.053)],
          .025,UPPER,.09,opening=[(.316,.054),(.332,.054),(.334,.066),(.331,.077),(.322,.077),(.317,.067)])
    prop.box((.187,0,-.030),(.211,.076,.078),.016,POLYMER)
    axial(prop,[(.108,.035),(.121,.038),(.267,.038),(.285,.034)], UPPER,z=.021)
    # Dark marks on the solid shroud read as vents at the game camera distance.
    for i in range(8):
        x = .13 + i*.019
        for side in (-1,1):
            prop.ellipsoid((x,side*.023,.050),(.013,.011,.011), RECESS, 5, 10)
            prop.box((x,side*.038,-.039),(.010,.005,.024),.002,UPPER)
    for side in (-1,1):
        prop.beam((.131,side*.037,-.069),(.310,side*.033,-.058),.011,STEEL,8)
        prop.box((.14,side*.037,-.067),(.020,.013,.014),.003,EDGE)
    prop.box((.306,0,-.051),(.037,.050,.038),.006,UPPER)
    prop.beam((.115,.014,.062),(.223,.017,.076),.010,STEEL,10)
    prop.beam((.223,.017,.076),(.232,.018,.121),.010,STEEL,10)
    prop.beam((.168,.018,.143),(.231,.018,.122),.022,POLYMER,14)
    for i in range(4):
        prop.ellipsoid((.176+.014*i,.018,.140-.005*i),(.015,.023,.023),POLYMER,6,12)


def pouch(prop):
    prop.box((.023,.005,-.079),(.140,.105,.030),.009,UPPER)
    prop.loft([(-.193,.027,.057,.038),(-.186,.028,.067,.049),(-.153,.023,.073,.053),
               (-.111,.022,.071,.054),(-.089,.022,.066,.050)], OLIVE)
    prop.box((.024,0,-.092),(.153,.106,.016),.006,BINDING)
    for side in (-1,1):
        prop.beam((-.017,side*.049,-.178),(-.02,side*.053,-.104),.006,BINDING,8)
        prop.beam((.065,side*.044,-.179),(.067,side*.049,-.103),.006,BINDING,8)
    # Color accents suggest a short exposed belt without modeling the feed.
    for i in range(5):
        y = -.056 + .001 * i
        z = -.068 + .014 * i
        prop.box((.055,y,z),(.037,.013,.012),.004,BRASS)
        prop.box((.054,y-.003,z),(.011,.009,.013),.004,UPPER)


if __name__ == "__main__":
    mesh = Model()
    housing(mesh)
    furniture(mesh)
    front(mesh)
    pouch(mesh)
    OUTPUT.mkdir(parents=True, exist_ok=True)
    mesh.export("SM_M249_Art", OUTPUT, include_tangents=True)
