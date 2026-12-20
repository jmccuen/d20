"""
gen_sprites.py — build the 1-bit familiar sprites from the ASCII art below.

Writes resources/familiar/<name>.png as 2-colour palettised PNGs
(index 0 transparent, index 1 black). The watch recolours index 1 at
runtime, so a familiar always matches the active theme's ink — keep
these two-colour.

'#' = ink, anything else = transparent. Every row of a sprite must be
the same width.

Run: `python tools/gen_sprites.py` from the repo root.
"""

import os
from PIL import Image

FAMILIARS = {
    "raven": """
        ..............
        ........###...
        .......#####..
        .......##.####
        ......######..
        ....########..
        ..##########..
        .##########...
        ###.#######...
        #....#####....
        .....#..#.....
        ....##.##.....
    """,
    "owl": """
        ..#........#..
        ..##......##..
        ..##########..
        .###..##..###.
        .##.#.##.#.##.
        .###..##..###.
        .#####..#####.
        .############.
        .###.####.###.
        ..##########..
        ...########...
        ...#.#..#.#...
    """,
    "cat": """
        .#...#........
        .##.##........
        .#####........
        .#.#.#........
        .#####........
        ..###.........
        ..#####.......
        .#######......
        .########...#.
        .########..##.
        .#########.#..
        .###########..
    """,
    "bat": """
        .....#..#.....
        .....####.....
        #....#..#....#
        ##...####...##
        ###.######.###
        ##############
        ##############
        #.###.##.###.#
        ...#..##..#...
        ......##......
        ..............
        ..............
    """,
    "fox": """
        ..#..#........
        ..##.##.......
        ..#####.......
        ..##.##.......
        ########......
        ....###.......
        ....####......
        ...######.....
        ...#######..##
        ...#######.###
        ...########.#.
        ...#########..
    """,
    "frog": """
        ..............
        ..............
        ..##......##..
        .#.##....##.#.
        .####....####.
        .############.
        ##############
        #.##########.#
        ..##########..
        .##.######.##.
        ##..........##
        ..............
    """,
}


def build(name: str, art: str, out_dir: str) -> None:
    rows = [r.strip() for r in art.strip().splitlines()]
    w = len(rows[0])
    assert all(len(r) == w for r in rows), f"{name}: ragged rows"
    im = Image.new("P", (w, len(rows)), 0)
    im.putpalette([0, 0, 0, 0, 0, 0] + [0, 0, 0] * 254)
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            if ch == "#":
                im.putpixel((x, y), 1)
    path = os.path.join(out_dir, f"{name}.png")
    im.save(path, transparency=0, bits=1)
    print(f"  {path}  {w}x{len(rows)}")


def main() -> None:
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
    out_dir = os.path.join(root, "resources", "familiar")
    os.makedirs(out_dir, exist_ok=True)
    for name, art in FAMILIARS.items():
        build(name, art, out_dir)


if __name__ == "__main__":
    main()
