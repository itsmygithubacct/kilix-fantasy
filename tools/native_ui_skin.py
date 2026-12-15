"""Engraved brass and sea-glass UI tiles. Each line is a final 8-pixel scanline."""

from PIL import Image

# Strokes match the field dialogue frame. Use the same outer ink as the
# glyphs, then bronze, yellow, and a single ivory glint at the leading edge.
INK = {".": (0, 0, 0, 0), "k": (11, 20, 30, 255),
       "s": (18, 47, 50, 255), "t": (28, 67, 68, 255),
       "j": (47, 106, 102, 255), "b": (167, 101, 46, 255),
       "g": (246, 191, 100, 255), "w": (255, 243, 178, 255)}

# Row order matches the public cinematic cell vocabulary. No generated
# rotation: the light always falls from the top left of the panel.
CELLS = (
    ("frame-nw", "kkkkkkkk kggggggg kgwwgggg kgwkkkkk kggkjtjt kggktttt kggkjttt kggktttt"),
    ("frame-n", "kkkkkkkk gggggggg gggggggg kkkkkkkk jtjtjtjt tttttttt tttttttt tttttttt"),
    ("frame-ne", "kkkkkkkk ggggggbk ggggggbk kkkkkgbk jtjtjkbk tttttkbk tttttkbk tttttkbk"),
    ("frame-w", "kggkjttt kggktttt kggkjttt kggktttt kggkjttt kggktttt kggkjttt kggktttt"),
    ("frame-e", "ttttskbk ttttskbk ttttskbk ttttskbk ttttskbk ttttskbk ttttskbk ttttskbk"),
    ("frame-sw", "kggkjttt kggktttt kggkjttt kggkssss kggkkkkk kggggggg kbbbbbbb kkkkkkkk"),
    ("frame-s", "tttttttt tttttttt tttttttt ssssssss kkkkkkkk gggggggg bbbbbbbb kkkkkkkk"),
    ("frame-se", "ttttskbk ttttskbk ttttskbk ssssskbk kkkkkgbk ggggggbk bbbbbbbk kkkkkkkk"),
    ("lit", "jjjjjjjj jtjtjtjt tttttttt tttttttt tttttttt tttttttt tttttttt tttttttt"),
    ("body", "tttttttt tttttttt tttttttt tttttttt tttttttt tttttttt tttttttt tttttttt"),
    ("shadow", "tttttttt tttttttt tttttttt tttttttt tttttttt tttttttt stststst ssssssss"),
    ("rule-left", "........ ........ ..kk.... .kwgk... .kgbkbbb ..kkkkkk ........ ........"),
    ("rule", "........ ........ ........ ........ bbbbbbbb kkkkkkkk ........ ........"),
    ("rule-right", "........ ........ ....kk.. ...kwgk. bbbkgbk. kkkkkk.. ........ ........"),
    ("tab-left", "..kkkkkk .kgggggg kgwkkkkk kgkttttt kgkttttt kgktstst .kbsssss ..kkkkkk"),
    ("tab-right", "kkkkkk.. gggggbk. kkkkkgbk tttttkbk tttttkbk ststskbk sssssbk. kkkkkk.."),
    ("cursor", ".kk..... .kwkk... .kwwgkk. .kwgggbk .kgggbbk .kgbbkk. .kbkk... .kk....."),
    ("drop", "........ kkkkkkkk kwwgggbk .kwggbk. .kgggbk. ..kgbk.. ...kk... ........"),
    ("focus", "kkkkkkkk jjjjjjjj jjjjjjjj jjjjjjjj jjjjjjjj jjjjjjjj tttttttt kkkkkkkk"),
    ("focus-left", ".kkkkkkk kgkjjjjj kgkjjjjj kwkjjjjj kgkjjjjj kbkjjjjj kbkttttt .kkkkkkk"),
    ("focus-right", "kkkkkkk. jjjjjjbk jjjjjjbk jjjjjjbk jjjjjjbk jjjjjjbk ttttttbk kkkkkkk."),
    ("disabled", "ttssttss ttssttss ssttsstt ssttsstt ttssttss ttssttss ssttsstt ssttsstt"),
    ("track", "..kssk.. ..kssk.. ..kssk.. ..kssk.. ..kssk.. ..kssk.. ..kssk.. ..kssk.."),
    ("thumb", "..kkkk.. ..kwgk.. ..kggk.. ..kbbk.. ..kggk.. ..kbbk.. ..kgbk.. ..kkkk.."),
    ("advance", "...kk... ..kwgk.. .kwggbk. kwggggbk kggggbbk .kggbbk. ..kbbk.. ...kk..."),
    ("next-page", "........ kwk..kwk kggkkggk .kggggk. ..kggk.. ...kk... ........ ........"),
    ("yes", "......kk .....kwk ....kwgk kk.kggk. kwkggk.. kgggk... .kgk.... ..k....."),
    ("no", ".kk..kk. kwgkkwgk .kgwwgk. ..kggk.. .kggggk. kgbkkgbk .kk..kk. ........"),
    ("bullet", "........ ...kk... ..kwgk.. .kgggbk. .kggbbk. ..kbbk.. ...kk... ........"),
    ("lock", "..kkkk.. .kgkkgk. .kg..bk. kkkkkkkk kwggggbk kggkkgbk kgbbbbbk kkkkkkkk"),
    ("gauge-left", ".kkkkkkk kggggggg kgkkkkkk kgkttttt kgksssss kbkkkkkk kbbbbbbb .kkkkkkk"),
    ("gauge-right", "kkkkkkk. ggggggbk kkkkkgbk tttttkbk ssssskbk kkkkkkbk bbbbbbbk kkkkkkk."),
)


def interface_cells():
    cells = []
    for name, design in CELLS:
        rows = design.split()
        if len(rows) != 8 or any(len(row) != 8 for row in rows):
            raise ValueError(f"invalid 8x8 interface drawing: {name}")
        cell = Image.new("RGBA", (8, 8))
        cell.putdata([INK[ink] for row in rows for ink in row])
        cells.append((name, cell))
    return tuple(cells)
