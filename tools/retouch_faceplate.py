"""Turns the product photo into the plugin's faceplate assets.

Reads assets/source/xl-plus-top-view-colour.png and assets/layout.json and
writes assets/generated/: the faceplate with every LED dark, the LCD blank and
the knob pointers removed, plus the small photo-derived sprites the plugin
lays back over it (lit LEDs, knob pointer, lever nubs, LCD icons).

Needs Pillow, numpy and scipy.
"""
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image
from scipy import ndimage as ndi

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "assets/source/xl-plus-top-view-colour.png"
OUT = ROOT / "assets/generated"

OCTAVE_TINTS = {"green": (0.45, 1.0, 0.25), "orange": (1.0, 0.55, 0.12), "red": (1.0, 0.16, 0.10)}


def radial_alpha(size, solid, fade):
    half = (size - 1) / 2
    yy, xx = np.mgrid[0:size, 0:size]
    r = np.hypot(xx - half, yy - half)
    return np.clip((fade - r) / (fade - solid), 0, 1)


def patch(img, centre, size):
    x0 = int(round(centre[0] - size / 2))
    y0 = int(round(centre[1] - size / 2))
    return img[y0:y0 + size, x0:x0 + size], (x0, y0)


def save_rgba(rgb, alpha, name):
    data = np.dstack([np.clip(rgb, 0, 255), np.clip(alpha, 0, 1) * 255]).astype(np.uint8)
    Image.fromarray(data, "RGBA").save(OUT / name)


def rotate_about(img, centre, degrees):
    """Samples img rotated about centre; used to borrow pixels from along a knob's rim."""
    t = np.radians(degrees)
    h, w = img.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w].astype(float)
    dx, dy = xx - centre[0], yy - centre[1]
    sx = centre[0] + dx * np.cos(t) - dy * np.sin(t)
    sy = centre[1] + dx * np.sin(t) + dy * np.cos(t)
    return np.dstack([ndi.map_coordinates(img[..., c], [sy, sx], order=1, mode="nearest") for c in range(3)])


def erase_tick(img, centre, radius, angle, erase_radius):
    """Paints out a knob's pointer with the rim on either side of it. Returns what was removed."""
    t = np.radians(angle)
    tick = (centre[0] + radius * np.sin(t), centre[1] - radius * np.cos(t))
    pad = radius + 24
    x0, y0 = int(centre[0] - pad), int(centre[1] - pad)
    region = img[y0:y0 + 2 * pad, x0:x0 + 2 * pad].copy()
    local = (centre[0] - x0, centre[1] - y0)
    borrowed = (rotate_about(region, local, 14) + rotate_about(region, local, -14)) / 2
    yy, xx = np.mgrid[0:2 * pad, 0:2 * pad]
    r = np.hypot(xx - (tick[0] - x0), yy - (tick[1] - y0))
    mask = np.clip((erase_radius - r) / 3, 0, 1)[..., None]
    cleaned = region * (1 - mask) + borrowed * mask
    removed = np.clip(region - cleaned, 0, 255).mean(axis=2)
    img[y0:y0 + 2 * pad, x0:x0 + 2 * pad] = cleaned
    size = 24
    sx, sy = int(round(tick[0] - x0 - size / 2)), int(round(tick[1] - y0 - size / 2))
    return removed[sy:sy + size, sx:sx + size], angle


def blank_lcd(img, lcd):
    """Replaces the LCD's glass with its bare backlight. Returns the darkness that was removed."""
    x0, y0, x1, y1 = lcd["glass"]
    glass = img[y0:y1, x0:x1].copy()
    lum = glass.mean(axis=2)
    # Segments, icons and meter bars are all darker than the backlight behind
    # them, so a wide closing (brightest then darkest neighbour) leaves only
    # the backlight; the blur afterwards takes out the closing's blockiness.
    backlight = np.dstack([
        ndi.gaussian_filter(ndi.grey_closing(glass[..., c], size=(45, 45), mode="nearest"), 16, mode="nearest")
        for c in range(3)])
    rng = np.random.default_rng(7)
    grain = rng.normal(0, 1.4, lum.shape)[..., None]
    h, w = lum.shape
    yy, xx = np.mgrid[0:h, 0:w]
    edge = np.minimum.reduce([xx, yy, w - 1 - xx, h - 1 - yy])
    inside = np.clip((edge - 2) / 5, 0, 1)[..., None]
    img[y0:y1, x0:x1] = glass * (1 - inside) + (backlight + grain) * inside
    back_lum = backlight.mean(axis=2)
    darkness = np.clip((back_lum - lum) / np.maximum(back_lum - 18, 1), 0, 1) * inside[..., 0]
    # Unlit segments show faintly in the photo; they are drawn by the plugin, so
    # only the properly lit marks are kept in the sprite.
    marks = np.clip((darkness - 0.35) / 0.4, 0, 1)
    segment_colour = glass[darkness > 0.85].mean(axis=0) if (darkness > 0.85).any() else np.array([20, 14, 8])
    return marks, segment_colour, backlight.reshape(-1, 3).mean(axis=0)


def darken_leds(img, layout, original):
    size = layout["ledSpriteSize"]
    leds = layout["leds"]
    alpha = radial_alpha(size, 13, 22)[..., None]
    dark_amber, _ = patch(original, leds["timbre2"]["centre"], size)
    dark_button, _ = patch(original, leds["write"]["centre"], size)
    dark_clear, _ = patch(original, leds["octaveUp"]["centre"], size)
    off_patch = {"tempo": dark_amber, "originalValue": dark_amber, "timbre1": dark_amber,
                 "arpOn": dark_button, "vocoder": dark_button, "octaveDown": dark_clear}
    lit = {}
    for name, led in leds.items():
        if led["litIn"] is None:
            continue
        current, (x0, y0) = patch(img, led["centre"], size)
        lit[name] = current.copy()
        img[y0:y0 + size, x0:x0 + size] = current * (1 - alpha) + off_patch[name] * alpha
    sprite_alpha = radial_alpha(size, 12, 23)
    save_rgba(lit["arpOn"], sprite_alpha, "led_yellow.png")
    save_rgba(lit["timbre1"], sprite_alpha, "led_amber.png")
    glow = lit["octaveDown"]
    brightness = glow.max(axis=2, keepdims=True)
    for colour, tint in OCTAVE_TINTS.items():
        tinted = brightness * np.array(tint) + np.clip(brightness - 215, 0, 40) * 2.0
        lens = np.clip((brightness[..., 0] - 50) / 70, 0, 1)
        save_rgba(tinted, sprite_alpha * lens, f"led_octave_{colour}.png")


def lift_nub(img, lever, name):
    """Cuts a lever's nub out as a sprite and fills the slot behind it."""
    cx, cy = lever["nub"]
    radius = lever["nubRadius"]
    size = 2 * radius + 8
    sprite, (x0, y0) = patch(img, (cx, cy), size)
    sprite = sprite.copy()
    sx0, sy0, sx1, sy1 = lever["slot"]
    slot = img[sy0 + 8:sy1 - 8, sx0 + 10:sx1 - 10]
    yy, xx = np.mgrid[sy0 + 8:sy1 - 8, sx0 + 10:sx1 - 10]
    clear = np.hypot(xx - cx, yy - cy) > radius + 6
    floor = np.median(slot[clear], axis=0)
    rng = np.random.default_rng(11)
    fill = floor + rng.normal(0, 1.2, (size, size, 1))
    alpha = radial_alpha(size, radius + 1, radius + 4)[..., None]
    img[y0:y0 + size, x0:x0 + size] = sprite * (1 - alpha) + fill * alpha
    save_rgba(sprite, radial_alpha(size, radius, radius + 3), f"nub_{name}.png")


def bank_b_patch(img, rect):
    """The bank lever only appears at A; mirrored top to bottom it stands at B."""
    x0, y0, x1, y1 = rect
    region = img[y0:y1, x0:x1]
    flipped = region[::-1].copy()
    h, w = flipped.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w]
    edge = np.minimum.reduce([xx, yy, w - 1 - xx, h - 1 - yy])
    alpha = np.clip(edge / 6, 0, 1)
    save_rgba(flipped, alpha, "bank_b.png")


def redraw_screws(img, screws):
    """The photo's screw heads are smeared. Each is replaced by a drawn Phillips
    head lit from the upper left like the rest of the panel."""
    radius, scale = screws["radius"], 4
    rng = np.random.default_rng(11)
    half = int(radius + 8)
    yy, xx = (np.mgrid[0:2 * half * scale, 0:2 * half * scale] + 0.5) / scale - half
    r = np.hypot(xx, yy)
    for cx, cy in screws["centres"]:
        x0, y0 = int(round(cx)) - half, int(round(cy)) - half
        region = img[y0:y0 + 2 * half, x0:x0 + 2 * half]
        ry, rx = np.mgrid[0:2 * half, 0:2 * half] - half + 0.5
        ring = (np.hypot(rx, ry) > radius + 4) & (np.hypot(rx, ry) < radius + 7)
        panel = np.median(region[ring], axis=0)
        cover = np.clip((radius + 3 - np.hypot(rx, ry)) / 2, 0, 1)[..., None]
        region[:] = region * (1 - cover) + panel * cover

        turn = rng.uniform(0, np.pi / 2)
        u, v = xx * np.cos(turn) + yy * np.sin(turn), -xx * np.sin(turn) + yy * np.cos(turn)
        light = -(xx + yy) / (radius * 1.414)
        dome = np.sqrt(np.clip(1 - (r / radius) ** 2, 0, 1))
        shade = 150 + 62 * light + 38 * dome + 10 * np.sin(np.arctan2(yy, xx) * 2 + turn) * (r / radius)
        shade = np.where(r > radius - 1.6, shade * 0.55, shade)
        arm, width = radius * 0.56, radius * 0.11
        slot = ((np.abs(u) < arm) & (np.abs(v) < width)) | ((np.abs(v) < arm) & (np.abs(u) < width))
        lip = ((np.abs(u) < arm + 0.8) & (np.abs(v) < width + 0.8)) | ((np.abs(v) < arm + 0.8) & (np.abs(u) < width + 0.8))
        shade = np.where(lip & ~slot, shade + 28 * np.sign(xx + yy), shade)
        shade = np.where(slot, 38 + 30 * np.clip((xx + yy) / radius, -1, 1), shade)
        alpha = np.clip((radius - r) * scale / 2 + 0.5, 0, 1)
        shadow = 0.45 * np.clip((radius + 2.5 - np.hypot(xx - 1.5, yy - 2.0)) / 2.5, 0, 1)

        def shrink(a):
            return a.reshape(2 * half, scale, 2 * half, scale).mean(axis=(1, 3))

        shade, alpha, shadow = shrink(np.clip(shade, 0, 255)), shrink(alpha)[..., None], shrink(shadow)[..., None]
        metal = shade[..., None] * np.array([0.97, 0.99, 1.02])
        region[:] = (region * (1 - shadow)) * (1 - alpha) + metal * alpha


def grey_background(img, colour):
    """The photo sits on white. Whatever white touches the image border becomes
    the window's background grey, blended at the edge so no white fringe is left."""
    brightness = img.min(axis=2)
    labels, _ = ndi.label(brightness > 200)
    border = np.unique(np.concatenate([labels[0], labels[-1], labels[:, 0], labels[:, -1], labels[12], labels[-18]]))
    outside = ndi.binary_dilation(np.isin(labels, border[border > 0]), iterations=3)
    alpha = (np.clip((brightness - 60) / 150, 0, 1) * outside)[..., None]
    img[:] = img * (1 - alpha) + np.array(colour, dtype=float) * alpha


def main():
    layout = json.loads((ROOT / "assets/layout.json").read_text())
    OUT.mkdir(parents=True, exist_ok=True)
    original = np.asarray(Image.open(SOURCE).convert("RGB")).astype(float)
    img = original.copy()

    marks, segment_colour, backlight_colour = blank_lcd(img, layout["lcd"])
    save_rgba(np.broadcast_to(segment_colour, marks.shape + (3,)), marks, "lcd_marks.png")

    darken_leds(img, layout, original)

    ticks = []
    for knob in list(layout["knobs"].values()) + list(layout["dials"].values()):
        ticks.append(erase_tick(img, knob["centre"], knob["tickRadius"], knob["photoAngle"], layout["tickEraseRadius"]))
    upright = [t for t, angle in ticks if abs(angle) < 0.5]
    tick = np.mean(upright, axis=0)
    tick_alpha = np.clip(tick / max(tick.max(), 1) * 1.15, 0, 1)
    save_rgba(np.full(tick.shape + (3,), 236.0), tick_alpha, "tick.png")

    lift_nub(img, layout["octaveLever"], "octave")
    lift_nub(img, layout["timbreLever"], "timbre")
    bank_b_patch(img, layout["bankLever"]["rect"])
    redraw_screws(img, layout["screws"])
    grey_background(img, layout["background"])

    Image.fromarray(np.clip(img, 0, 255).astype(np.uint8), "RGB").save(OUT / "faceplate.png", optimize=True)
    colours = {"segment": [int(v) for v in segment_colour], "backlight": [int(v) for v in backlight_colour]}
    (OUT / "lcd_colours.json").write_text(json.dumps(colours) + "\n")
    print("wrote", ", ".join(sorted(p.name for p in OUT.iterdir())))
    print("lcd colours", colours)


if __name__ == "__main__":
    sys.exit(main())
