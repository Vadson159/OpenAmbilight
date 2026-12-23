"""Generate defect-hiding OpenRGB (.orp) preset profiles for the XPG Summoner keyboard.

Each preset guarantees R == 0 on all 9 affected keys (F3, F4, 4, 5, R, T, G, B, I)
while keeping every key brightly lit and visually cohesive as an intentional pattern.

Usage:
    py tools/generate_keyboard_presets.py
    py tools/generate_keyboard_presets.py --template OpenRGB-patched/config/yellow.orp --out-dir OpenRGB-patched/config
"""
from __future__ import annotations

import argparse
import math
import os
import struct
import sys

# Exact 104-key physical ANSI coordinates (cx, row) matching RGBController_XPGSummoner.cpp.
# Keys are lowercased for case-insensitive matching against OpenRGB LED names.
ANSI_KEY_COORDS: dict[str, tuple[float, float]] = {
    # Row 0: Function row
    "key: escape":          (0.50,  0.0),
    "key: f1":              (2.50,  0.0),
    "key: f2":              (3.50,  0.0),
    "key: f3":              (4.50,  0.0),
    "key: f4":              (5.50,  0.0),
    "key: f5":              (7.00,  0.0),
    "key: f6":              (8.00,  0.0),
    "key: f7":              (9.00,  0.0),
    "key: f8":              (10.00, 0.0),
    "key: f9":              (11.50, 0.0),
    "key: f10":             (12.50, 0.0),
    "key: f11":             (13.50, 0.0),
    "key: f12":             (14.50, 0.0),
    "key: print screen":    (15.75, 0.0),
    "key: scroll lock":     (16.75, 0.0),
    "key: pause/break":     (17.75, 0.0),

    # Row 1: Number row + Nav + Numpad top
    "key: `":               (0.50,  1.0),
    "key: 1":               (1.50,  1.0),
    "key: 2":               (2.50,  1.0),
    "key: 3":               (3.50,  1.0),
    "key: 4":               (4.50,  1.0),
    "key: 5":               (5.50,  1.0),
    "key: 6":               (6.50,  1.0),
    "key: 7":               (7.50,  1.0),
    "key: 8":               (8.50,  1.0),
    "key: 9":               (9.50,  1.0),
    "key: 0":               (10.50, 1.0),
    "key: -":               (11.50, 1.0),
    "key: =":               (12.50, 1.0),
    "key: backspace":       (14.00, 1.0),
    "key: insert":          (15.75, 1.0),
    "key: home":            (16.75, 1.0),
    "key: page up":         (17.75, 1.0),
    "key: num lock":        (19.00, 1.0),
    "key: number pad /":    (20.00, 1.0),
    "key: number pad *":    (21.00, 1.0),
    "key: number pad -":    (22.00, 1.0),

    # Row 2: QWERTY + Nav + Numpad 7-9/+
    "key: tab":             (0.75,  2.0),
    "key: q":               (2.00,  2.0),
    "key: w":               (3.00,  2.0),
    "key: e":               (4.00,  2.0),
    "key: r":               (5.00,  2.0),
    "key: t":               (6.00,  2.0),
    "key: y":               (7.00,  2.0),
    "key: u":               (8.00,  2.0),
    "key: i":               (9.00,  2.0),
    "key: o":               (10.00, 2.0),
    "key: p":               (11.00, 2.0),
    "key: [":               (12.00, 2.0),
    "key: ]":               (13.00, 2.0),
    "key: \\ (ansi)":       (14.25, 2.0),
    "key: \\":              (14.25, 2.0),
    "key: delete":          (15.75, 2.0),
    "key: end":             (16.75, 2.0),
    "key: page down":       (17.75, 2.0),
    "key: number pad 7":    (19.00, 2.0),
    "key: number pad 8":    (20.00, 2.0),
    "key: number pad 9":    (21.00, 2.0),
    "key: number pad +":    (22.00, 2.0),

    # Row 3: ASDF + Numpad 4-6
    "key: caps lock":       (0.875, 3.0),
    "key: a":               (2.25,  3.0),
    "key: s":               (3.25,  3.0),
    "key: d":               (4.25,  3.0),
    "key: f":               (5.25,  3.0),
    "key: g":               (6.25,  3.0),
    "key: h":               (7.25,  3.0),
    "key: j":               (8.25,  3.0),
    "key: k":               (9.25,  3.0),
    "key: l":               (10.25, 3.0),
    "key: ;":               (11.25, 3.0),
    "key: '":               (12.25, 3.0),
    "key: enter (iso)":     (13.875, 3.0),
    "key: enter":           (13.875, 3.0),
    "key: number pad 4":    (19.00, 3.0),
    "key: number pad 5":    (20.00, 3.0),
    "key: number pad 6":    (21.00, 3.0),

    # Row 4: ZXCV + Up + Numpad 1-3/Enter
    "key: left shift":      (1.125, 4.0),
    "key: z":               (2.75,  4.0),
    "key: x":               (3.75,  4.0),
    "key: c":               (4.75,  4.0),
    "key: v":               (5.75,  4.0),
    "key: b":               (6.75,  4.0),
    "key: n":               (7.75,  4.0),
    "key: m":               (8.75,  4.0),
    "key: ,":               (9.75,  4.0),
    "key: .":               (10.75, 4.0),
    "key: /":               (11.75, 4.0),
    "key: right shift":     (13.625, 4.0),
    "key: up arrow":        (16.75, 4.0),
    "key: number pad 1":    (19.00, 4.0),
    "key: number pad 2":    (20.00, 4.0),
    "key: number pad 3":    (21.00, 4.0),
    "key: number pad enter":(22.00, 4.0),

    # Row 5: Bottom row + Arrows + Numpad 0/.
    "key: left control":    (0.625, 5.0),
    "key: left windows":    (1.875, 5.0),
    "key: left alt":        (3.125, 5.0),
    "key: space":           (6.875, 5.0),
    "key: right alt":       (10.625, 5.0),
    "key: right fn":        (11.875, 5.0),
    "key: right function":  (11.875, 5.0),
    "key: menu":            (13.125, 5.0),
    "key: right control":   (14.375, 5.0),
    "key: left arrow":      (15.75, 5.0),
    "key: down arrow":      (16.75, 5.0),
    "key: right arrow":     (17.75, 5.0),
    "key: number pad 0":    (19.50, 5.0),
    "key: number pad .":    (21.00, 5.0),
}

ZERO_RED_PROTECTED_KEYS = {
    "key: f3", "key: f4", "key: 4", "key: 5",
    "key: r", "key: t", "key: g", "key: b", "key: i",
}

WASD_AND_ARROWS = {
    "key: escape", "key: w", "key: a", "key: s", "key: d",
    "key: up arrow", "key: down arrow", "key: left arrow", "key: right arrow",
}
MODIFIERS = {
    "key: `", "key: tab", "key: caps lock", "key: left shift", "key: left control",
    "key: left windows", "key: left alt", "key: backspace", "key: enter (iso)", "key: enter",
    "key: right shift", "key: right alt", "key: right fn", "key: right function",
    "key: menu", "key: right control",
    "key: f1", "key: f2", "key: f9", "key: f10", "key: f11", "key: f12",
    "key: print screen", "key: scroll lock", "key: pause/break",
    "key: insert", "key: home", "key: page up", "key: delete", "key: end", "key: page down",
}
NUMPAD_ACCENT = {"key: num lock", "key: number pad enter", "key: number pad +"}


def _lerp_rgb(c1: tuple[int, int, int], c2: tuple[int, int, int], t: float) -> tuple[int, int, int]:
    t = max(0.0, min(1.0, t))
    return (
        max(0, min(255, int(math.floor(c1[0] + (c2[0] - c1[0]) * t + 0.5)))),
        max(0, min(255, int(math.floor(c1[1] + (c2[1] - c1[1]) * t + 0.5)))),
        max(0, min(255, int(math.floor(c1[2] + (c2[2] - c1[2]) * t + 0.5)))),
    )


def _pos_mod(x: float, m: float) -> float:
    return ((x % m) + m) % m


def evaluate_static_pattern(pattern: str, led_name: str, cx: float, row: float) -> tuple[int, int, int]:
    key = led_name.lower()
    d = cx - 0.50 * row
    t_row = max(0.0, min(1.0, row / 5.0))

    if pattern == "white_cyan_stripes":
        is_cool = _pos_mod(d - 3.70, 4.0) < 2.0
        return _lerp_rgb((0, 240, 255), (0, 145, 255), t_row) if is_cool else (255, 255, 255)

    if pattern == "cyberpunk_stripes":
        is_cool = _pos_mod(d - 3.70, 4.0) < 2.0
        if is_cool:
            return _lerp_rgb((0, 255, 240), (0, 110, 255), t_row)
        return _lerp_rgb((255, 0, 175), (155, 0, 255), t_row)

    if pattern == "synthwave":
        phase = _pos_mod(d - 3.70, 8.0)
        if phase < 2.0:
            return _lerp_rgb((0, 250, 255), (0, 170, 255), t_row)
        if phase < 4.0:
            return _lerp_rgb((255, 165, 0), (255, 75, 0), t_row)
        if phase < 6.0:
            return _lerp_rgb((0, 110, 255), (0, 45, 255), t_row)
        return _lerp_rgb((255, 20, 150), (210, 0, 255), t_row)

    if pattern == "ice_fire":
        if d < 3.70:
            u = max(0.0, min(1.0, (d + 1.5) / 5.2))
            if u < 0.55:
                return _lerp_rgb((255, 25, 0), (255, 110, 0), u / 0.55)
            return _lerp_rgb((255, 110, 0), (255, 200, 0), (u - 0.55) / 0.45)
        u = max(0.0, min(1.0, (d - 3.70) / 17.5))
        if u < 0.22:
            return _lerp_rgb((0, 255, 255), (0, 210, 255), u / 0.22)
        if u < 0.65:
            return _lerp_rgb((0, 210, 255), (0, 70, 255), (u - 0.22) / 0.43)
        return _lerp_rgb((0, 70, 255), (0, 225, 205), (u - 0.65) / 0.35)

    if pattern == "gaming_zones":
        if key in WASD_AND_ARROWS:
            return (255, 45, 0)
        if key in MODIFIERS:
            return (0, 80, 255)
        if key in NUMPAD_ACCENT:
            return (0, 255, 165)
        if cx >= 18.25:
            return (0, 165, 255)
        return _lerp_rgb((0, 250, 215), (0, 195, 255), t_row)

    if pattern == "ocean_aurora":
        phase = _pos_mod(cx * 0.14 - row * 0.08, 1.0)
        if phase < 0.33:
            return _lerp_rgb((0, 50, 255), (0, 245, 255), phase / 0.33)
        if phase < 0.66:
            return _lerp_rgb((0, 245, 255), (0, 255, 120), (phase - 0.33) / 0.33)
        return _lerp_rgb((0, 255, 120), (0, 50, 255), (phase - 0.66) / 0.34)

    if pattern == "matrix_rain":
        col_idx = int(math.floor(cx * 1.15 + 0.5))
        head = (col_idx * 7 + 3) % 6
        dist = (head - int(math.floor(row + 0.5))) % 6
        palette = (
            (0, 255, 220),
            (0, 255, 95),
            (0, 220, 65),
            (0, 175, 50),
            (0, 140, 45),
            (0, 190, 115),
        )
        return palette[dist]

    raise ValueError(f"Unknown static pattern: {pattern}")


# Static profile definitions: (pattern_id, profile_filename, accent_primary, accent_secondary)
STATIC_PROFILES = [
    ("white_cyan_stripes", "Ice & Snow Stripes.orp",  (0, 215, 255), (255, 255, 255)),
    ("cyberpunk_stripes",  "Cyberpunk Stripes.orp",   (0, 235, 255), (255, 0, 175)),
    ("synthwave",          "Synthwave Stripes.orp",   (255, 25, 150), (0, 225, 255)),
    ("ice_fire",           "Fire & Ice Split.orp",    (255, 85, 0),  (0, 215, 255)),
    ("gaming_zones",       "Gaming Zones (WASD).orp", (0, 225, 215), (0, 85, 255)),
    ("ocean_aurora",       "Ocean Aurora.orp",        (0, 235, 255), (0, 255, 130)),
    ("matrix_rain",        "Matrix Rain.orp",         (0, 255, 110), (0, 255, 210)),
]


def _pack_rgb(rgb: tuple[int, int, int]) -> int:
    r, g, b = rgb
    return (r & 0xFF) | ((g & 0xFF) << 8) | ((b & 0xFF) << 16)


def parse_orp_controllers(data: bytes) -> list[dict]:
    """Parse an OpenRGB .orp binary profile (protocol v1..v5) and locate each controller's color array."""
    if len(data) < 20 or data[:16] != b"OPENRGB_PROFILE\x00":
        raise ValueError("Not a valid OpenRGB .orp profile")
    ver = struct.unpack_from("<I", data, 16)[0]
    off = 20
    controllers = []

    def rstr(buf: bytes, pos: int) -> tuple[str, int]:
        length = struct.unpack_from("<H", buf, pos)[0]
        pos += 2
        return buf[pos:pos + length].rstrip(b"\x00").decode("utf-8", "replace"), pos + length

    while off < len(data):
        sz = struct.unpack_from("<I", data, off)[0]
        blob = data[off:off + sz]
        p = 4
        dev_type = struct.unpack_from("<I", blob, p)[0]
        p += 4
        name, p = rstr(blob, p)
        for _ in range(5):  # vendor, description, version, serial, location
            _, p = rstr(blob, p)
        num_modes = struct.unpack_from("<H", blob, p)[0]
        p += 2
        active_mode = struct.unpack_from("<i", blob, p)[0]
        p += 4
        for _ in range(num_modes):
            _, p = rstr(blob, p)
            p += 12 * 4
            m_num_cols = struct.unpack_from("<H", blob, p)[0]
            p += 2 + m_num_cols * 4
        num_zones = struct.unpack_from("<H", blob, p)[0]
        p += 2
        for _ in range(num_zones):
            _, p = rstr(blob, p)
            p += 16
            msz = struct.unpack_from("<H", blob, p)[0]
            p += 2 + msz
            if ver >= 4:
                num_seg = struct.unpack_from("<H", blob, p)[0]
                p += 2
                for _ in range(num_seg):
                    _, p = rstr(blob, p)
                    p += 12
            if ver >= 5:
                p += 4
        num_leds = struct.unpack_from("<H", blob, p)[0]
        p += 2
        led_names = []
        for _ in range(num_leds):
            lname, p = rstr(blob, p)
            p += 4  # led.value
            led_names.append(lname)
        num_colors = struct.unpack_from("<H", blob, p)[0]
        p += 2
        colors_offset = off + p
        controllers.append({
            "name": name,
            "type": dev_type,
            "active_mode": active_mode,
            "led_names": led_names,
            "num_colors": num_colors,
            "colors_offset": colors_offset,
        })
        off += sz

    return controllers


def build_profile_bytes(
    template: bytes,
    pattern: str,
    accent_primary: tuple[int, int, int],
    accent_secondary: tuple[int, int, int],
) -> bytes:
    buf = bytearray(template)
    controllers = parse_orp_controllers(template)

    for ctrl in controllers:
        is_keyboard = (ctrl["type"] == 5) or ("summoner" in ctrl["name"].lower())
        num_colors = ctrl["num_colors"]
        colors_offset = ctrl["colors_offset"]

        if is_keyboard:
            for idx in range(num_colors):
                lname = ctrl["led_names"][idx] if idx < len(ctrl["led_names"]) else ""
                coords = ANSI_KEY_COORDS.get(lname.lower())
                if coords is None:
                    cx = idx * (22.0 / max(1, num_colors - 1))
                    row = 2.5
                else:
                    cx, row = coords
                rgb = evaluate_static_pattern(pattern, lname, cx, row)
                if lname.lower() in ZERO_RED_PROTECTED_KEYS and rgb[0] != 0:
                    raise AssertionError(f"Pattern {pattern!r} violated R==0 on {lname!r}: {rgb}")
                struct.pack_into("<I", buf, colors_offset + idx * 4, _pack_rgb(rgb))
        else:
            # Smooth companion gradient across RAM / motherboard / mouse
            for idx in range(num_colors):
                t = idx / max(1, num_colors - 1)
                rgb = _lerp_rgb(accent_primary, accent_secondary, t)
                struct.pack_into("<I", buf, colors_offset + idx * 4, _pack_rgb(rgb))

    return bytes(buf)


def main(argv: list[str] | None = None) -> int:
    repo_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    parser = argparse.ArgumentParser(description="Generate defect-hiding OpenRGB .orp profiles.")
    parser.add_argument(
        "--template",
        default=os.path.join(repo_root, "OpenRGB-patched", "config", "yellow.orp"),
        help="Path to an existing OpenRGB .orp profile with all devices in Direct mode.",
    )
    parser.add_argument(
        "--out-dir",
        default=os.path.join(repo_root, "OpenRGB-patched", "config"),
        help="Directory where generated .orp profiles are written.",
    )
    args = parser.parse_args(argv)

    with open(args.template, "rb") as f:
        template = f.read()

    os.makedirs(args.out_dir, exist_ok=True)
    for pattern, filename, c1, c2 in STATIC_PROFILES:
        out_bytes = build_profile_bytes(template, pattern, c1, c2)
        out_path = os.path.join(args.out_dir, filename)
        with open(out_path, "wb") as f:
            f.write(out_bytes)
        print(f"Wrote {out_path} ({len(out_bytes)} bytes)")

    return 0


if __name__ == "__main__":
    sys.exit(main())
