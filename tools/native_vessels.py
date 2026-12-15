"""Two poses per vehicle, in the order of the campaign navigation table.

The hulls, feet and basket have the same contact in each pair. The furled
cloth, running lights, wings and front legs supply the movement.
"""
from native_tiles import drawing

SKIFF = """
...............kk
..............kygk
..........kkkkkgbk
.......kkkyywwksk
......kywwwypkkoik
.....kywwwypk.kbgk
....kywwwwgk..kbyk
....kywwypk...kbyyk
...kywwwygk...kywwk
...kywwyygk...kywyk
...kywyyogk...kyyyyk
....kkkogggk..kyyygk
.......kkkkkkkkkogok
...kk......sskikkkk.....kkk
..kygkkkkkkkgggkkkkkkkkywgk
..koboyyygoypygyyggoyggogk
...kbtjjjtkobobktjjjjjtok
....ksbtmmmjjjjjjmmjttbk
.....kkbbooggggoooobbsk
.......kssbbbbbbbbsskk
.........kkkkkkkkkk
"""

BARGE = """
..........kkk
..........kggkkkk
..........kbyrrcck
..........kikcckk
......kkkkkykkk...kk
.....kkgogygogkk..kyk
....kyggggggggggk.kkk
..kkgtjjjjjjjjjtgkkak
.kmmjtttttttttttjjmmk
..kkkygoygggoyoggkki....kk
...kwwokywwwykowyokb...kgyk
...kygokywwygkoygokgk.kgyk
...kbbokgggggkobboikkkgybk
.kkkoygbobbobbggooboygyok
kyyggggyyyyyyyyyyyggyoobk
kkbbbtjtjttttjtjtjtjjtbk
..kbkmmjmmjmmjmmjmmjbsk
...kbbggggoyyyogggbbsk
....kssssbbbbbbbbsssk
.....kkkkkkkkkkkkkkk
"""

STRIDER = """
.................kk....kk
................kegk..kmk
..............kkdjk.kmjk
.........kk..kmmjtkktjk
........kyykkjtjjtmjjk
.......kywwogkktttjk
....kkkgyggogogkkkkkkkk
...kmmjjgggbbbbdddjjjmmk
..kejdjjjtbbggbkdeeeeegk
.kedttttttbyyggktjkywgok
.kttsbkktskogobkstkkkkok
.ksskbggkskbbbktjjbbgbk
..k.kgyyokttttjtdkggok
....kgbbokkkkkkk.kggk
...kgok.kgok.kgbk.kobk
..kgok..kok..kok..kgok
..kbk...kbk..kbk...kbk
..kogk..kok..kogk..kogk
.kgggk.kggk.kgggk.kgggk
.kkkkk.kkkk.kkkkk.kkkkk
"""

KITE = """
...............kk
..............kyyk
...........kkkywwykkk
........kkkygggwwgggykkk
......kkyyogcgyyyygcogyykk
....kkyyggccrgoyyogrcgggyykk
..kkyyogccrrgggwwgggrrccgoyykk
.kgygocrrokklmkyyklmkkorrccgygk
kyogrrrkkk.kljkggkjlk.kkkrrrgoyk
kbbkkk.....ktjkbbkjtk.....kkkbbk
kk.........ktskookstk.........kk
...........kksggggskk
............kgywwygk
...........kkoyggygkk
..........kjkkobbbkkjk
.........kmjkkkggkkkjmk
.........ktk..kyyk..ktk
.........kk..kyggyk..kk
.............kgbbgk
.............kokkok
.............kk..kk
"""

# Replacement scanlines are explicit drawings on the same origin, never
# transforms of a reduced master. Indices start at zero in the resting pose.
POSES = (
    (SKIFF, {
        2: ".........kkkkkkgbk",
        3: "......kkkyyywwksk",
        4: ".....kywwwwypkkoik",
        5: "....kywwwyypk.kbgk",
        6: "...kywwwwygk..kbyk",
        7: "...kywwwygk...kbyyk",
        8: "..kywwwyygk...kywwyk",
        9: "..kywwyyygk...kywyyk",
        10: "...kywyyogk...kyyyyk",
        16: "...kbttjjtkobobktjmjjjtok",
        17: "....ksbtjjjmmjjjmmjjttbk",
    }),
    (BARGE, {
        1: "..........kggkkkkkk",
        2: "..........kbyccccrrk",
        3: "..........kikrrkkkk",
        9: "..kkkygoygggoyoggkki....kk",
        10: "...kywokygwwykoygokb...kgyk",
        11: "...kggokyywygkoggokgk.kgyk",
        15: "kkbbbtmmjttttjmjtjtjjtbk",
    }),
    (STRIDER, {
        0: "................kk...kk",
        1: "...............kegk.kmk",
        2: "..............kdjkkkmjk",
        3: ".........kk..kmmjttjjk",
        14: "...kgok.kgok.kgbkkobk",
        15: "..kgok...kok.kok.kgok",
        16: ".kbk.....kbkkbk....kbk",
        17: ".kogk....kogkkogk..kogk",
        18: "kgggk...kgggkgggk.kgggk",
        19: "kkkkk...kkkkkkkkk.kkkkk",
    }),
    (KITE, {
        2: ".....kk....kkkywwykkk....kk",
        3: "...kkyykkkkygggwwgggykkkkyykk",
        4: "..kyyyggyyogcgyyyygcogyyggyyyk",
        5: ".kyggggcggccrgoyyogrcggcggggyok",
        6: "kggyccrrccrrgggwwgggrrccrrccyggk",
        7: "kogrrrkkrokklmkyyklmkkorrkkrrgok",
        8: "kbbkkk.kkk.kljkggkjlk.kkk.kkkbbk",
        9: "kk.........ktjkbbkjtk.........kk",
        10: "...........ktskookstk",
        17: "........kk...kyggyk...kk",
        18: "............kggbbgk",
        19: "............kok.kok",
        20: "............kk..kk",
    }),
)


def vessel(column: int, row: int):
    idle, motion = POSES[column]
    lines = idle.strip().splitlines()
    width = max(map(len, lines + list(motion.values())))
    if row:
        for y, line in motion.items():
            lines[y] = line
    return drawing("\n".join(line.ljust(width, ".") for line in lines), 44, 34)
