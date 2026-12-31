#!/usr/bin/env python3
"""Showcase de las capacidades de la Kyria rev3 (OLED + LEDs por Raw HID).

Secuencia (~14 s):
  1. Texto en las lineas 0 y 1 del OLED esclavo
  2. Gradiente rojo -> azul
  3. Barrido de columna de luz rosa (una pasada de 2 s)
  4. Destellos aleatorios rosa
  5. Arcoiris animado
  6. Cometa custom por LED dibujado desde Python (~25 fps)
  7. led off -> animacion RGB normal restaurada

Uso:
  ./venv/bin/python kyria_demo.py
"""
import colorsys
import sys
import time

import kyria
import kyria_anim


def send(device, payload, expect):
    status, response = kyria.send_command(device, payload, expect)
    if not kyria.check_status(status, response) or response is None:
        raise RuntimeError(f"comando 0x{expect:02x} fallo (status={status})")


def send_text(device, line, text):
    data = text.encode("ascii")[: kyria.MAX_TEXT_BYTES]
    send(device, [kyria.CMD_OLED_TEXT, line] + list(data), kyria.CMD_OLED_TEXT)


def send_effect(device, mode, color1, color2=(0, 0, 255), period_ms=1200):
    r, g, b = color1
    r2, g2, b2 = color2
    payload = [kyria.CMD_LED_EFFECT, mode, r, g, b, r2, g2, b2, period_ms & 0xFF, (period_ms >> 8) & 0xFF]
    send(device, payload, kyria.CMD_LED_EFFECT)


def run_comet(device, coords, fps=25.0, duration=3.0):
    interval = 1.0 / fps
    frames = 0
    start = time.monotonic()
    while frames * interval < duration:
        t = frames * interval
        center = -20.0 + 264.0 * ((t * 0.6) % 1.0)
        pixels = []
        for x, _y in coords:
            level = max(0.0, 1.0 - abs(x - center) / 45.0)
            level *= level
            hue = ((x - center) / 70.0 + t * 0.3) % 1.0
            r, g, b = colorsys.hsv_to_rgb(hue, 0.9, level)
            pixels.append((int(r * 255), int(g * 255), int(b * 255)))
        if not kyria.send_led_frame(device, pixels):
            raise RuntimeError("fallo enviando frame")
        frames += 1
        delay = start + frames * interval - time.monotonic()
        if delay > 0:
            time.sleep(delay)
    return frames, frames / (time.monotonic() - start)


def main():
    device = kyria.open_device()
    if device is None:
        return 1
    coords = kyria_anim.load_coords()
    try:
        send_text(device, 0, "DEMO KYRIA")
        send_text(device, 1, "Hola Ivan!")
        time.sleep(0.3)
        print("1. OLED: textos en lineas 0 y 1")

        send_effect(device, 5, (255, 0, 0), (0, 0, 255), 0)
        time.sleep(2.0)
        print("2. gradiente rojo -> azul")

        send(device, [kyria.CMD_LED_SWEEP, 255, 105, 180, 2000 & 0xFF, 2000 >> 8], kyria.CMD_LED_SWEEP)
        time.sleep(2.2)
        print("3. barrido de columna rosa")

        send_effect(device, 3, (255, 105, 180), (0, 0, 255), 1200)
        time.sleep(2.0)
        print("4. destellos aleatorios rosa")

        send_effect(device, 4, (255, 0, 0), (0, 0, 255), 4000)
        time.sleep(2.0)
        print("5. arcoiris animado")

        frames, fps = run_comet(device, coords)
        print(f"6. cometa custom por LED desde Python ({frames} frames, {fps:.1f} fps)")
        return 0
    except RuntimeError as exc:
        print(f"✗ {exc}", file=sys.stderr)
        return 1
    finally:
        status, response = kyria.send_command(device, [kyria.CMD_LED_OFF], kyria.CMD_LED_OFF)
        ok = kyria.check_status(status, response) and response is not None
        print("7. led off ->", "restaurado" if ok else "ERROR")
        device.close()


if __name__ == "__main__":
    sys.exit(main())
