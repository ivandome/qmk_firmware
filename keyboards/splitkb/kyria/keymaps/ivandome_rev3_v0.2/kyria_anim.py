#!/usr/bin/env python3
"""Stream arbitrary LED animations from the PC (LED-by-LED frames over Raw HID).

Each frame is sent as 7 Raw HID chunks (CMD_LED_FRAME) with the 62 LED colors;
the firmware mirrors the slave half over the split RPC, so both halves animate.

Usage:
  ./venv/bin/python kyria_anim.py --effect plasma --fps 20 --seconds 5
  ./venv/bin/python kyria_anim.py --effect noise --seconds 0   # hasta Ctrl+C
"""
import argparse
import colorsys
import json
import math
import os
import random
import re
import sys
import time

import kyria

EFFECTS = ("plasma", "noise", "rainbow", "wave", "random")


def load_coords():
    here = os.path.dirname(os.path.abspath(__file__))
    path = os.path.normpath(os.path.join(here, "..", "..", "rev3", "keyboard.json"))
    try:
        with open(path, encoding="utf-8") as handle:
            text = handle.read()
        # keyboard.json uses // comments (QMK json dialect), strip them before parsing.
        data = json.loads(re.sub(r"//.*", "", text))
        coords = [(entry.get("x", 0), entry.get("y", 0)) for entry in data["rgb_matrix"]["layout"]]
    except (OSError, ValueError, KeyError) as exc:
        raise SystemExit(f"No se pudo leer el layout de LEDs desde {path}: {exc}") from None
    if len(coords) != kyria.LED_COUNT:
        raise SystemExit(f"keyboard.json tiene {len(coords)} LEDs, se esperaban {kyria.LED_COUNT}")
    return coords


def _rgb(hue, saturation, value, brightness):
    r, g, b = colorsys.hsv_to_rgb(hue % 1.0, saturation, value)
    return (int(r * brightness), int(g * brightness), int(b * brightness))


def make_plasma(coords, brightness):
    def frame(t):
        pixels = []
        for x, y in coords:
            v = math.sin(x * 0.05 + t * 2.1) + math.sin(y * 0.09 - t * 1.7) + math.sin((x + y) * 0.03 + t * 1.3)
            hue = v / 6.0 + 0.5 + t * 0.05
            pixels.append(_rgb(hue, 0.9, 1.0, brightness))
        return pixels

    return frame


def make_rainbow(coords, brightness):
    def frame(t):
        return [_rgb(x / 224.0 + t * 0.12, 1.0, 1.0, brightness) for x, _y in coords]

    return frame


def make_wave(coords, brightness):
    def frame(t):
        pixels = []
        for x, _y in coords:
            level = 0.5 + 0.5 * math.cos(2.0 * math.pi * (x / 224.0 - t * 0.4))
            pixels.append(_rgb(0.92, 0.85, level, brightness))
        return pixels

    return frame


def make_noise(coords, brightness, rng):
    def frame(_t):
        pixels = []
        for _ in coords:
            if rng.random() < 0.5:
                pixels.append((0, 0, 0))
            else:
                pixels.append(_rgb(rng.random(), rng.uniform(0.3, 1.0), rng.uniform(0.4, 1.0), brightness))
        return pixels

    return frame


def make_random(coords, brightness, rng):
    n = len(coords)
    phases = [rng.uniform(0.0, 2.0 * math.pi) for _ in range(n)]
    speeds = [rng.uniform(0.6, 2.4) for _ in range(n)]
    hues = [rng.random() for _ in range(n)]

    def frame(t):
        pixels = []
        for i in range(n):
            level = max(0.0, math.sin(phases[i] + t * speeds[i])) ** 4
            pixels.append(_rgb(hues[i], 0.75, level, brightness))
        return pixels

    return frame


def build_generator(effect, coords, brightness, rng):
    if effect == "plasma":
        return make_plasma(coords, brightness)
    if effect == "rainbow":
        return make_rainbow(coords, brightness)
    if effect == "wave":
        return make_wave(coords, brightness)
    if effect == "noise":
        return make_noise(coords, brightness, rng)
    if effect == "random":
        return make_random(coords, brightness, rng)
    raise ValueError(f"efecto desconocido: {effect}")


def main(argv=None):
    parser = argparse.ArgumentParser(description="Animaciones LED arbitrarias por Raw HID para la Kyria.")
    parser.add_argument("--effect", choices=EFFECTS, default="plasma")
    parser.add_argument("--fps", type=float, default=20.0)
    parser.add_argument("--seconds", type=float, default=5.0, help="duración en segundos (0 = hasta Ctrl+C)")
    parser.add_argument("--brightness", type=int, default=255, help="0-255 (el firmware además escala por RGB_MATRIX val)")
    parser.add_argument("--seed", type=int, default=None)
    args = parser.parse_args(argv)

    fps = max(1.0, min(args.fps, 60.0))
    brightness = max(0, min(args.brightness, 255))
    rng = random.Random(args.seed)
    coords = load_coords()
    frame_fn = build_generator(args.effect, coords, brightness, rng)

    device = kyria.open_device()
    if device is None:
        return 1
    frames = 0
    start = time.monotonic()
    interval = 1.0 / fps
    ok = True
    try:
        while True:
            t = frames * interval
            if args.seconds > 0 and t >= args.seconds:
                break
            if not kyria.send_led_frame(device, frame_fn(t)):
                ok = False
                break
            frames += 1
            next_frame = start + frames * interval
            delay = next_frame - time.monotonic()
            if delay > 0:
                time.sleep(delay)
    except KeyboardInterrupt:
        print("\nAnimación interrumpida por el usuario.")
    finally:
        status, response = kyria.send_command(device, [kyria.CMD_LED_OFF], kyria.CMD_LED_OFF)
        restored = kyria.check_status(status, response) and response is not None
        device.close()

    elapsed = time.monotonic() - start
    if not ok or not restored:
        return 1
    actual = frames / elapsed if elapsed > 0 else 0.0
    print(f"✓ {frames} frames en {elapsed:.1f}s ({actual:.1f} fps efectivos) efecto {args.effect}; animación restaurada.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
