"""Draw the map on the globe behind the matchmaking search. Runs headless:

    blender --background --factory-startup --python scripts/blender/create_globe_map.py -- <folder>

Reads two files from the folder, both in the public domain, which aren't in the repository:
    ne_50m_land.zip, the outlines of all land, by Natural Earth:
        https://naciscdn.org/naturalearth/50m/physical/ne_50m_land.zip
    world.topo.bathy.200412.3x5400x2700.jpg, NASA's Blue Marble of December, by the NASA Earth Observatory:
        https://assets.science.nasa.gov/content/dam/science/esd/eo/images/bmng/bmng-topography-bathymetry/december/world.topo.bathy.200412.3x5400x2700.jpg

Writes etc/art/globe/T_Globe.png, for scripts/editor/create_globe.py: the whole Earth, longitude across from -180 to 180
and latitude down from 90 to -90. Red is the land's relief, green how close the coast is, and blue where land is.
"""

import os
import struct
import sys
import zipfile

import bpy
import numpy as np

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
OUT = os.path.join(ROOT, "etc", "art", "globe", "T_Globe.png")
WIDTH, HEIGHT = 4096, 2048
SAMPLES = 2  # Each way in a pixel, for smooth coasts.


def read_rings(path):
    """The outlines in a zipped shapefile, as arrays of (longitude, latitude)."""
    with zipfile.ZipFile(path) as archive:
        data = archive.read("ne_50m_land.shp")
    rings, at = [], 100
    while at < len(data):
        words = struct.unpack(">i", data[at + 4:at + 8])[0]
        record = data[at + 8:at + 8 + 2 * words]
        at += 8 + 2 * words
        if struct.unpack("<i", record[:4])[0] != 5:  # Polygons only.
            continue
        parts, points = struct.unpack("<2i", record[36:44])
        starts = list(struct.unpack(f"<{parts}i", record[44:44 + 4 * parts])) + [points]
        xy = np.frombuffer(record, "<f8", 2 * points, 44 + 4 * parts).reshape(-1, 2)
        rings += [xy[a:b] for a, b in zip(starts, starts[1:])]
    return rings


def draw_land(rings):
    """How much of each pixel is land."""
    width, height = WIDTH * SAMPLES, HEIGHT * SAMPLES
    # Marks where each outline crosses each line of samples. Between an odd and an even crossing is land.
    crossings = np.zeros((height, width + 1), np.uint8)
    for ring in rings:
        x = (ring[:, 0] + 180.0) / 360.0 * width
        y = (90.0 - ring[:, 1]) / 180.0 * height - 0.5
        for x0, y0, x1, y1 in zip(x, y, x[1:], y[1:]):
            if y0 > y1:
                x0, y0, x1, y1 = x1, y1, x0, y0
            rows = np.arange(max(int(np.ceil(y0)), 0), min(int(np.ceil(y1)), height))
            if len(rows):
                columns = np.ceil(x0 + (rows - y0) * (x1 - x0) / (y1 - y0) - 0.5).astype(int)
                crossings[rows, np.clip(columns, 0, width)] ^= 1
    land = np.bitwise_xor.accumulate(crossings, axis=1)[:, :width]
    return land.reshape(HEIGHT, SAMPLES, WIDTH, SAMPLES).mean(axis=(1, 3))


def read_picture(path):
    """The brightness of each pixel, from 0 to 1, top row first."""
    image = bpy.data.images.load(path)
    image.scale(WIDTH, HEIGHT)
    pixels = np.empty(WIDTH * HEIGHT * 4, np.float32)
    image.pixels.foreach_get(pixels)
    return pixels.reshape(HEIGHT, WIDTH, 4)[::-1, :, :3] @ np.array([0.3, 0.6, 0.1])


def blur(picture, pixels):
    """Blurs by as much everywhere on the globe, though the map is stretched toward the poles."""
    latitude = np.radians(90.0 - (np.arange(HEIGHT) + 0.5) * 180.0 / HEIGHT)
    across = pixels / np.maximum(np.cos(latitude), 0.02)
    waves = np.fft.rfftfreq(WIDTH)
    rows = np.fft.rfft(picture, axis=1) * np.exp(-2.0 * (np.pi * across[:, None] * waves) ** 2)
    picture = np.fft.irfft(rows, WIDTH, axis=1)
    # Down, over the poles to the other side.
    around = np.concatenate([picture, np.roll(picture[::-1], WIDTH // 2, axis=1)])
    columns = np.fft.rfft(around, axis=0) * np.exp(-2.0 * (np.pi * pixels * np.fft.rfftfreq(2 * HEIGHT)[:, None]) ** 2)
    return np.fft.irfft(columns, 2 * HEIGHT, axis=0)[:HEIGHT]


def main():
    folder = sys.argv[sys.argv.index("--") + 1]
    land = draw_land(read_rings(os.path.join(folder, "ne_50m_land.zip")))
    bright = read_picture(os.path.join(folder, "world.topo.bathy.200412.3x5400x2700.jpg"))

    # The relief stands out against what's around it, however strong it is there, so that a desert isn't one bright patch
    # and snow doesn't outshine everything. Softened, for the look of clouds.
    def around(picture):
        return blur(picture * land, 30.0) / np.maximum(blur(land, 30.0), 0.02)

    soft = 0.6 * blur(bright, 1.2) + 0.4 * blur(bright, 5.0)
    level = around(soft)
    spread = np.sqrt(np.maximum(around((soft - level) ** 2), 0.0)) + 0.03
    relief = np.clip(0.42 + 0.2 * level + 0.3 * np.tanh(0.7 * (soft - level) / spread), 0.0, 1.0)

    # A thin line on the coast, in a wide glow.
    coast = np.zeros_like(land)
    for pixels, strength in ((1.2, 0.6), (4.0, 0.3), (14.0, 0.25)):
        near = np.clip(blur(land, pixels), 0.0, 1.0)
        coast += strength * 4.0 * near * (1.0 - near)

    channels = [relief * land, np.clip(coast, 0.0, 1.0), land, np.ones_like(land)]
    image = bpy.data.images.new("T_Globe", WIDTH, HEIGHT, alpha=False)
    image.colorspace_settings.name = "Non-Color"
    image.pixels.foreach_set(np.stack(channels, axis=-1)[::-1].astype(np.float32).ravel())
    image.filepath_raw = OUT
    image.file_format = "PNG"
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    image.save()
    print("Wrote", OUT)


main()
