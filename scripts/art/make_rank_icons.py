"""
Draws the icons of players' ranks (FPlayerRank) as SVG files in src/SweepSnipe/Content/SweepSnipe/UI. Run it again after
changing anything here:

    python scripts/art/make_rank_icons.py

They follow military insignia: diamonds, chevrons, plates, stars, wings and a wreath. The drawings are our own: halves lit
from the left, chevrons split like an iron sight, and a scope's reticle for generals. Marks underneath count the grades
after the first, and an officer's turn gold at the fourth. They have to read at about 25 pixels.
"""
import math
from pathlib import Path

OUT = Path(__file__).resolve().parents[2] / "src/SweepSnipe/Content/SweepSnipe/UI"

# Lit and shaded.
BRONZE = ("#e09a55", "#a3602a")
GOLD = ("#ffcb52", "#c98a1e")
STEEL = ("#eef4f8", "#a3b5c2")
HOLE = "#0d151c"


def poly(points, fill):
    return f'<path fill="{fill}" d="M' + " L".join(f"{x:.1f},{y:.1f}" for x, y in points) + 'Z"/>'


def mirrored(points, metal):
    """A left half, and its mirror image in shade."""
    return poly(points, metal[0]) + poly([(128 - x, y) for x, y in points], metal[1])


def diamond(radius, metal, cy=52.0):
    return mirrored([(64, cy - radius), (64 - radius, cy), (64, cy + radius)], metal)


def hollow_diamond(metal):
    return mirrored([(64, 4), (16, 52), (64, 100), (64, 76), (40, 52), (64, 28)], metal)


def chevrons(count, metal):
    thick, step, rise = 24.0 if count == 1 else 16.0, 22.0, 20.0
    top = 52 - (rise + thick + step * (count - 1)) / 2
    return "".join(
        mirrored([(60, y + 1.5), (18, y + rise), (18, y + rise + thick), (60, y + thick + 1.5)], metal)
        for y in (top + step * index for index in range(count)))


def plate(cx, metal, width=38.0):
    left, right = cx - width / 2, cx + width / 2
    return (poly([(left, 12), (left + 8, 4), (cx, 4), (cx, 100), (left + 8, 100), (left, 92)], metal[0])
            + poly([(right, 12), (right - 8, 4), (cx, 4), (cx, 100), (right - 8, 100), (right, 92)], metal[1])
            + f'<circle cx="{cx:.1f}" cy="52" r="9" fill="{HOLE}"/>')


def star(cx, cy, radius, metal):
    points = [(cx + r * math.sin(math.pi * i / 5), cy - r * math.cos(math.pi * i / 5))
              for i, r in ((i, radius if i % 2 == 0 else radius * 0.42) for i in range(10))]
    # Every point has a lit and a shaded side.
    return "".join(poly([(cx, cy), points[i], points[(i + 1) % 10]], metal[1 if i % 2 == 0 else 0]) for i in range(10))


def wings(metal):
    feathers = [
        [(54, 40), (4, 10), (12, 36), (54, 58)],
        [(54, 60), (15, 43), (24, 62), (54, 75)],
        [(54, 77), (29, 68), (37, 84), (54, 92)],
    ]
    body = [(64, 14), (57, 26), (57, 86), (64, 102)]
    return "".join(mirrored(feather, metal) for feather in feathers) + mirrored(body, metal)


def wreath(metal):
    leaves = []
    for index in range(5):
        angle = math.radians(200 + index * 29)  # Clockwise from the top: from the bottom up the left side.
        cx, cy = 64 + 47 * math.sin(angle), 54 - 47 * math.cos(angle)
        for turn in (-0.45, 0.5):
            along = angle + math.pi / 2 + turn
            dx, dy = math.sin(along), -math.cos(along)
            leaves.append(mirrored([(cx, cy), (cx + 11 * dx - 5 * dy, cy + 11 * dy + 5 * dx), (cx + 23 * dx, cy + 23 * dy),
                                    (cx + 11 * dx + 5 * dy, cy + 11 * dy - 5 * dx)], metal))
    return "".join(leaves)


def reticle(metal):
    ticks = "".join(poly([(64 + a * x - 4 * y, 54 + a * y + 4 * x), (64 + b * x - 4 * y, 54 + b * y + 4 * x),
                          (64 + b * x + 4 * y, 54 + b * y - 4 * x), (64 + a * x + 4 * y, 54 + a * y - 4 * x)], metal[0])
                    for a, b in ((13, 31),) for x, y in ((0, -1), (1, 0), (0, 1), (-1, 0)))
    return f'<circle cx="64" cy="54" r="20" fill="none" stroke="{metal[0]}" stroke-width="7"/>' + ticks + f'<circle cx="64" cy="54" r="5" fill="{GOLD[0]}"/>'


def marks(count, metal):
    width, gap = 24.0, 8.0
    left = 64 - (count * width + (count - 1) * gap) / 2
    return "".join(
        poly([(x, 111), (x + width, 111), (x + width, 124), (x, 124)], metal[0]) for x in (left + i * (width + gap) for i in range(count)))


# Name in the file, grades, the metal of the marks, and the drawing.
RANKS = [
    ("Recruit", 1, BRONZE, hollow_diamond(BRONZE)),
    ("Apprentice", 2, BRONZE, hollow_diamond(BRONZE) + diamond(14, BRONZE)),
    ("Private", 2, GOLD, chevrons(1, GOLD)),
    ("Corporal", 2, GOLD, chevrons(2, GOLD)),
    ("Sergeant", 3, GOLD, chevrons(3, GOLD)),
    ("GunnerySergeant", 4, GOLD, chevrons(4, GOLD)),
    ("Lieutenant", 4, STEEL, plate(64, STEEL, 44)),
    ("Captain", 4, STEEL, plate(41, STEEL) + plate(87, STEEL)),
    ("Major", 4, STEEL, star(64, 56, 54, STEEL)),
    ("Commander", 4, STEEL, star(33, 54, 33, STEEL) + star(95, 54, 33, STEEL)),
    ("Colonel", 4, STEEL, star(64, 29, 29, STEEL) + star(33, 77, 29, STEEL) + star(95, 77, 29, STEEL)),
    ("Brigadier", 4, STEEL, wings(STEEL)),
    ("General", 4, STEEL, wreath(GOLD) + reticle(STEEL)),
]

for name, grades, metal, drawing in RANKS:
    for grade in range(1, grades + 1):
        # Without marks it's in the middle.
        body = f'<g transform="translate(0,12)">{drawing}</g>' if grade == 1 else drawing + marks(grade - 1, GOLD if grade == 4 else metal)
        svg = f'<svg xmlns="http://www.w3.org/2000/svg" width="128" height="128" viewBox="0 0 128 128">\n{body}\n</svg>\n'
        (OUT / f"Rank{name}{grade}.svg").write_text(svg, encoding="utf-8", newline="\n")
