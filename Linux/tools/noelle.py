"""Cut Noelle's sprites out of The Spriters Resource sheet and add them to DeltaPet's resources.

Usage: noelle.py SHEET.png [RESOURCES_DIR [ICE.png]]

SHEET.png is "Noelle (Chapter 1-4)" from the Deltarune page on The Spriters Resource
(1320x3199). RESOURCES_DIR defaults to ~/.local/share/deltapet/Resources. ICE.png is the
game's ice block, which Snowgrave freezes the target in. The result is already bundled in the
noelle/ folder, so install.sh does not need any of this.
"""

import json
import sys
from pathlib import Path

from PIL import Image, ImageDraw

CELL = (195, 134, 255)
SHEET_SIZE = (1320, 3199)

#(top, left, height, width) of each frame on the sheet.
WALK = {
    "down": [(263, x, 48, 23) for x in (5, 33, 61, 89)],
    "up": [(316, x, 48, 23) for x in (5, 33, 61, 89)],
    "left": [(370, x, 46, 23) for x in (5, 33, 61, 89)],
    "right": [(421, x, 46, 23) for x in (5, 33, 61, 89)],
}
SIT = [(1228, 73, 46, 23)]
READY = [(1171, 47, 52, 49)]
CAST = [(1120, x, 46, 37) for x in (80, 122, 164, 206)]
FLAKE = [(1498, 334, 46, 46)]  # the snowflake
FACE = (2931, 5, 62, 54)
#Snowgrave's large snow tile, drawn tiled over the screen.
SNOW_TILES = {"noelle_snow": (1498, 265, 64, 64)}
#The portrait is cropped to the head so it lines up with the other characters' icons.
FACE_ROWS = 50

NAME_GLYPHS = {
    "N": ["#..#", "##.#", "#.##", "#..#", "#..#"],
    "O": ["####", "##.#", "##.#", "##.#", "####"],
    "E": ["####", "##..", "###.", "##..", "####"],
    "L": ["##..", "##..", "##..", "##..", "####"],
}


def cut(sheet, box):
    top, left, height, width = box
    image = sheet.crop((left, top, left + width, top + height)).convert("RGBA")
    pixels = image.load()
    for y in range(height):
        for x in range(width):
            if pixels[x, y][:3] == CELL:
                pixels[x, y] = (0, 0, 0, 0)
    return image


def feet_x(image):
    """Horizontal middle of the lowest opaque pixels, where the character stands."""
    pixels = image.load()
    for y in range(image.height - 1, -1, -1):
        xs = [x for x in range(image.width) if pixels[x, y][3]]
        if xs:
            return (min(xs) + max(xs)) / 2
    return image.width / 2


def trim_all(images):
    """Crop every frame to the same box so the frames of one animation stay aligned."""
    boxes = [image.getbbox() for image in images]
    left = min(b[0] for b in boxes)
    top = min(b[1] for b in boxes)
    right = max(b[2] for b in boxes)
    bottom = max(b[3] for b in boxes)
    return [image.crop((left, top, right, bottom)) for image in images], left, top


def write_animation(root, name, frames, anchor=None):
    frames, left, top = trim_all(frames)
    origin_x = round(anchor - left) if anchor is not None else round(frames[0].width / 2)
    origin_y = frames[0].height - 1
    directory = root / "sprites" / name
    directory.mkdir(parents=True, exist_ok=True)
    entries = []
    for index, frame in enumerate(frames):
        path = directory / f"{index:02d}.png"
        frame.save(path)
        entries.append({"file": f"sprites/{name}/{index:02d}.png", "x": origin_x, "y": origin_y})
    return entries


def pointer_in_ice(ice):
    """Replace the figure frozen in the game's ice block with a mouse pointer.

    The block holds a flat blue silhouette with a darker edge down its lower right and a foot that
    reaches into the bevel. Those are painted over, and a pointer is drawn in the same two blues.
    """
    body, edge, face = (121, 199, 237, 255), (90, 199, 237, 255), (206, 235, 255, 255)
#The figure's foot pokes into the lower left bevel in two darker blues used nowhere else.
    foot = ((54, 189, 230, 255), (40, 174, 223, 255))
    pixels = ice.load()
    for y in range(ice.height):
        for x in range(ice.width):
            if pixels[x, y] in (body, edge):
                pixels[x, y] = face
            elif pixels[x, y] in foot:
#Continue the bevel color from the nearest pixel to the left that is not part of it.
                left = x - 1
                while left >= 0 and pixels[left, y] in foot:
                    left -= 1
                pixels[x, y] = pixels[left, y] if left >= 0 else face
    shape = Image.new("L", ice.size, 0)
    outline = [(0, 0), (0, 26), (6, 20), (10, 29), (14, 27), (10, 19), (18, 19)]
    left, top = 18, 25
    ImageDraw.Draw(shape).polygon([(left + x, top + y) for x, y in outline], fill=255)
    inside = shape.load()
    for y in range(ice.height):
        for x in range(ice.width):
            if not inside[x, y]:
                continue
            lit = inside[x + 1, y] and inside[x, y + 1] if x + 1 < ice.width else False
            pixels[x, y] = body if lit else edge
    return ice


def name_image():
    text = "NOELLE"
    width = len(text) * 5 - 1
    image = Image.new("RGBA", (width, 5), (0, 0, 0, 0))
    for index, letter in enumerate(text):
        for y, row in enumerate(NAME_GLYPHS[letter]):
            for x, mark in enumerate(row):
                if mark == "#":
                    image.putpixel((index * 5 + x, y), (255, 255, 255, 255))
    return image


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    sheet = Image.open(sys.argv[1]).convert("RGB")
    if sheet.size != SHEET_SIZE:
        sys.exit(f"Expected a {SHEET_SIZE[0]}x{SHEET_SIZE[1]} sheet, got {sheet.size}")
    root = Path(sys.argv[2]) if len(sys.argv) > 2 else (
        Path.home() / ".local/share/deltapet/Resources"
    )
    manifest_path = root / "manifest.json"
    manifest = json.loads(manifest_path.read_text())
    sprites = manifest["sprites"]

    for direction, boxes in WALK.items():
        frames = [cut(sheet, box) for box in boxes]
        sprites[f"noelle_{direction}"] = write_animation(root, f"noelle_{direction}", frames)
    sprites["noelle_sit"] = write_animation(root, "noelle_sit", [cut(sheet, b) for b in SIT])

    ready = [cut(sheet, b) for b in READY]
    anchor = feet_x(ready[0])
    sprites["noelle_ready"] = write_animation(root, "noelle_ready", ready, anchor)
#Casting frames are cut narrower than the ready pose, so line them up by the feet.
    cast_frames = [cut(sheet, b) for b in CAST]
    padded = []
    for frame in cast_frames:
        shift = round(anchor - feet_x(frame))
        canvas = Image.new("RGBA", (frame.width + max(shift, 0) + 4, frame.height), (0, 0, 0, 0))
        canvas.paste(frame, (max(shift, 0), 0))
        padded.append(canvas)
    sprites["noelle_cast"] = write_animation(root, "noelle_cast", padded, anchor)

    flake = cut(sheet, FLAKE[0])
    sprites["noelle_flake"] = write_animation(root, "noelle_flake", [flake])
    sprites["noelle_flake"][0].update(x=flake.width // 2, y=flake.height // 2)

    if len(sys.argv) > 3:
#The ice block that freezes the target is not on Noelle 's sheet. It comes from the game' s
#own sprite, supplied as an extra PNG.
        ice = pointer_in_ice(Image.open(sys.argv[3]).convert("RGBA"))
        directory = root / "sprites" / "noelle_ice"
        directory.mkdir(parents=True, exist_ok=True)
        ice.save(directory / "00.png")
        sprites["noelle_ice"] = [
            {"file": "sprites/noelle_ice/00.png", "x": ice.width // 2, "y": ice.height // 2}
        ]

    face = cut(sheet, FACE).convert("RGBA").crop((0, 0, FACE[3], FACE_ROWS))
    face_pixels = face.load()
    for y in range(face.height):
        for x in range(face.width):
            r, g, b, a = face_pixels[x, y]
            if a and (r, g, b) == (255, 255, 255):
                face_pixels[x, y] = (232, 245, 160, 255)
    directory = root / "sprites" / "noelle_face"
    directory.mkdir(parents=True, exist_ok=True)
    face.save(directory / "00.png")
    sprites["noelle_face"] = [
        {"file": "sprites/noelle_face/00.png", "x": face.width // 2, "y": face.height // 2}
    ]

    for key, box in SNOW_TILES.items():
        tile = cut(sheet, box)
        directory = root / "sprites" / key
        directory.mkdir(parents=True, exist_ok=True)
        tile.save(directory / "00.png")
        sprites[key] = [{"file": f"sprites/{key}/00.png", "x": 0, "y": 0}]

    name = name_image()
    directory = root / "sprites" / "noelle_name"
    directory.mkdir(parents=True, exist_ok=True)
    name.save(directory / "00.png")
    sprites["noelle_name"] = [
        {"file": "sprites/noelle_name/00.png", "x": name.width // 2, "y": 2}
    ]

    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n")
    print("Noelle added to", root)


if __name__ == "__main__":
    main()
