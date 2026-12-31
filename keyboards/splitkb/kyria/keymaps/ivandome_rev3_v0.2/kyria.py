#!/usr/bin/env python3
"""Kyria rev3 host control over QMK Raw HID (protocol v2).

Subcommands:
  text LINE TEXT   Show ASCII TEXT on a user OLED line (LINE 0 or 1)
  led <mode> ...   on/off/blink/pulse/sweep/random/rainbow/gradient LED effects
  status           Query protocol version, layer and RGB state
  scan             List the QMK Raw HID interfaces found

The keyboard answers every command with a 32-byte ACK report:
  byte 0: command echoed
  byte 1: status (0 = ok, see STATUS_NAMES)
  byte 2+: command specific payload
"""
import argparse
import glob
import math
import os
import sys
import time
import unicodedata

import hid

VID = 0x8D1D
PID = 0xCF44

# QMK Raw HID usage page / usage (see tmk_core/protocol/usb_descriptor_common.h)
RAW_USAGE_PAGE = 0xFF60
RAW_USAGE_ID = 0x61

CMD_LED_ON = 0x01
CMD_LED_OFF = 0x02
CMD_OLED_TEXT = 0x03
CMD_STATUS = 0x04
CMD_LED_SWEEP = 0x05
CMD_LED_EFFECT = 0x06
CMD_LED_FRAME = 0x07

STATUS_NAMES = {
    0: "OK",
    1: "longitud inválida",
    2: "línea inválida",
    3: "comando desconocido",
    4: "modo inválido",
    5: "índice inválido",
}
EFFECT_MODES = {"random": 3, "rainbow": 4, "gradient": 5}

USER_LINES = 2
MAX_TEXT_BYTES = 21
PROTOCOL_VERSION = 2
LAYER_NAMES = ["QWERTY", "Dvorak", "Colemak-DH", "Nav", "Sym", "Function", "Adjust"]
OVERLAY_MODES = {0: "apagado", 1: "color sólido", 2: "barrido", 3: "destellos aleatorios", 4: "arcoíris", 5: "gradiente", 6: "frame (host)"}
LED_COUNT = 62
FRAME_CHUNK = 9


def sanitize_text(text, max_bytes):
    """Map text to printable ASCII for the OLED font and truncate to max_bytes.

    Returns (encoded_bytes, was_sanitized, was_truncated).
    """
    sanitized = []
    changed = False
    for char in text:
        if ord(char) < 32 or ord(char) == 127:
            changed = True
            continue
        decomposed = unicodedata.normalize("NFKD", char)
        base = "".join(c for c in decomposed if not unicodedata.combining(c))
        if base and all(ord(c) < 128 for c in base):
            if base != char:
                changed = True
            sanitized.append(base)
        else:
            changed = True
            sanitized.append("?")
    encoded = "".join(sanitized).encode("ascii")
    if len(encoded) > max_bytes:
        return encoded[:max_bytes], changed, True
    return encoded, changed, False


def _descriptor_is_raw_hid(descriptor):
    """Return True if a HID report descriptor declares the QMK Raw HID usage."""
    index = 0
    usage_page = 0
    length = len(descriptor)
    while index < length:
        prefix = descriptor[index]
        size = prefix & 0x03
        if size == 3:
            size = 4
        item_type = (prefix >> 2) & 0x03
        item_tag = (prefix >> 4) & 0x0F
        value = 0
        for offset in range(size):
            if index + 1 + offset >= length:
                return False
            value |= descriptor[index + 1 + offset] << (8 * offset)
        index += 1 + size
        if item_type == 1 and item_tag == 0:
            usage_page = value
        elif item_type == 2 and item_tag == 0 and usage_page == RAW_USAGE_PAGE and value == RAW_USAGE_ID:
            return True
    return False


def _linux_report_descriptor(info):
    """Best-effort read of a Linux sysfs HID report descriptor for an interface."""
    path = info.get("path") or b""
    if isinstance(path, bytes):
        path = path.decode(errors="ignore")
    candidates = []
    if path.startswith("/dev/"):
        hidraw_dir = os.path.join("/sys/class/hidraw", os.path.basename(path))
        candidates += [
            os.path.join(hidraw_dir, "device", "report_descriptor"),
            os.path.join(hidraw_dir, "device", "..", "report_descriptor"),
        ]
    else:
        usb_dir = os.path.join("/sys/bus/usb/devices", path)
        candidates.append(os.path.join(usb_dir, "report_descriptor"))
        candidates += sorted(glob.glob(os.path.join(usb_dir, "*", "report_descriptor")))
        candidates += sorted(glob.glob(os.path.join(usb_dir, "*", "*", "report_descriptor")))

    for candidate in candidates:
        try:
            with open(candidate, "rb") as handle:
                return handle.read()
        except OSError:
            continue
    return None


def _linux_interface_has_out_endpoint(info):
    """True when the Linux sysfs interface directory exposes an OUT endpoint."""
    path = info.get("path") or b""
    if isinstance(path, bytes):
        path = path.decode(errors="ignore")
    if not path or path.startswith("/dev/"):
        return False
    usb_dir = os.path.join("/sys/bus/usb/devices", path)
    return bool(glob.glob(os.path.join(usb_dir, "ep_0*")))


def _interface_is_raw_hid(info):
    if info.get("usage_page") == RAW_USAGE_PAGE and info.get("usage") == RAW_USAGE_ID:
        return True
    # On Linux, hidapi's libusb backend reports usage_page/usage as 0 and
    # detaches usbhid while a device is open, so the report descriptor in
    # sysfs may be missing. Fall back to the descriptor when present and to
    # the OUT endpoint (only Raw HID has one among QMK's HID interfaces).
    if sys.platform.startswith("linux"):
        descriptor = _linux_report_descriptor(info)
        if descriptor is not None:
            return _descriptor_is_raw_hid(descriptor)
        return _linux_interface_has_out_endpoint(info)
    return False


def find_raw_hid_interfaces():
    return [info for info in hid.enumerate(VID, PID) if _interface_is_raw_hid(info)]


def open_device():
    matches = find_raw_hid_interfaces()
    if not matches:
        known = hid.enumerate(VID, PID)
        print(
            f"No se encontró la interfaz Raw HID de la Kyria (VID=0x{VID:04x} PID=0x{PID:04x}).",
            file=sys.stderr,
        )
        if known:
            print(f"Interfaces vistas para ese VID/PID: {len(known)} (ninguna con usage 0xFF60/0x61).", file=sys.stderr)
            print("¿El firmware tiene RAW_ENABLE=yes y es la versión con protocolo v2?", file=sys.stderr)
        else:
            print("Asegurate de que el teclado esté conectado y de tener permisos udev.", file=sys.stderr)
        print("Si un proceso anterior quedó colgado con el dispositivo abierto, reconectá el USB.", file=sys.stderr)
        return None

    device_info = matches[0]
    try:
        device = hid.device()
        device.open_path(device_info["path"])
        return device
    except Exception as exc:
        print(f"Error abriendo el dispositivo: {exc}", file=sys.stderr)
        return None


def drain_input(device):
    # timeout_ms=0 blocks on some hidapi Linux backends, so use a tiny timeout.
    for _ in range(16):
        try:
            if not device.read(33, 1):
                break
        except Exception:
            break


def send_command(device, payload, expect_cmd, timeout_ms=500, drain=True):
    """Send one command and wait for its ACK. Returns (status, response) or (None, None)."""
    report = [0x00] * 33
    for index, byte in enumerate(payload[:32]):
        report[index + 1] = byte

    if drain:
        drain_input(device)
    try:
        device.write(report)
    except Exception as exc:
        print(f"Error enviando el comando: {exc}", file=sys.stderr)
        return None, None

    deadline = time.monotonic() + timeout_ms / 1000.0
    while True:
        remaining_ms = int((deadline - time.monotonic()) * 1000)
        if remaining_ms <= 0:
            break
        try:
            raw = device.read(33, remaining_ms)
        except Exception as exc:
            print(f"Error leyendo la respuesta: {exc}", file=sys.stderr)
            return None, None
        if not raw:
            break
        response = raw[1:] if len(raw) == 33 else raw
        if len(response) < 2:
            continue
        if response[0] == expect_cmd:
            return response[1], response

    print("Sin respuesta del teclado (timeout esperando ACK).", file=sys.stderr)
    return None, None


def send_led_frame(device, pixels):
    """Send one full frame of RGB_COUNT (r, g, b) tuples for all LEDs. Returns True on success."""
    if len(pixels) != LED_COUNT:
        raise ValueError(f"se esperaban {LED_COUNT} LEDs y se recibieron {len(pixels)}")
    first = True
    for start in range(0, LED_COUNT, FRAME_CHUNK):
        chunk = pixels[start : start + FRAME_CHUNK]
        commit = 0x80 if start + len(chunk) >= LED_COUNT else 0
        payload = [CMD_LED_FRAME, start, len(chunk) | commit]
        for r, g, b in chunk:
            payload += [int(r) & 0xFF, int(g) & 0xFF, int(b) & 0xFF]
        status, response = send_command(device, payload, CMD_LED_FRAME, drain=first)
        first = False
        if not check_status(status, response) or response is None:
            return False
    return True


def parse_color(text):
    value = text.lstrip("#")
    if len(value) != 6:
        raise ValueError("formato de color inválido, usá #RRGGBB")
    try:
        return tuple(int(value[i : i + 2], 16) for i in (0, 2, 4))
    except ValueError:
        raise ValueError("formato de color inválido, usá #RRGGBB") from None


def check_status(status, response, allow_unknown=False):
    if status is None:
        return False
    if status == 0:
        return True
    name = STATUS_NAMES.get(status, f"estado {status}")
    if allow_unknown and status == 3:
        print("✗ El firmware no reconoce el comando (¿firmware v2?)")
        return False
    print(f"✗ El teclado rechazó el comando: {name}", file=sys.stderr)
    return False


def cmd_text(device, line, text):
    data, sanitized, truncated = sanitize_text(text, MAX_TEXT_BYTES)
    payload = [CMD_OLED_TEXT, line] + list(data)
    status, response = send_command(device, payload, CMD_OLED_TEXT)
    if not check_status(status, response) or response is None:
        return 1
    accepted = response[3] if len(response) > 3 else len(data)
    print(f"✓ Línea {line} actualizada ({accepted} bytes): '{data.decode('ascii')}'")
    if sanitized:
        print("⚠️  El OLED solo muestra ASCII: acentos transliterados y otros caracteres como '?'.")
    if truncated:
        print(f"⚠️  Texto recortado a {MAX_TEXT_BYTES} bytes (límite de la pantalla).")
    return 0


def cmd_led(device, state, color_arg, color2_arg="#00FFFF", times=3, period_ms=None):
    if state == "off":
        status, response = send_command(device, [CMD_LED_OFF], CMD_LED_OFF)
        if not check_status(status, response) or response is None:
            return 1
        print("✓ Overlay LED apagado; animación RGB restaurada.")
        return 0

    try:
        r, g, b = parse_color(color_arg)
    except ValueError as exc:
        print(f"✗ {exc}", file=sys.stderr)
        return 1

    if state == "on":
        status, response = send_command(device, [CMD_LED_ON, r, g, b], CMD_LED_ON)
        if not check_status(status, response) or response is None:
            return 1
        print(f"✓ LED ON color R:{r} G:{g} B:{b} (sobrescribe el efecto mientras esté activo).")
        return 0

    if state in EFFECT_MODES:
        try:
            r2, g2, b2 = parse_color(color2_arg)
        except ValueError as exc:
            print(f"✗ --color2: {exc}", file=sys.stderr)
            return 1
        return _cmd_led_effect(device, state, (r, g, b), (r2, g2, b2), period_ms)

    if period_ms is None:
        period_ms = 3000 if state == "sweep" else 250
    if state == "pulse":
        return _cmd_led_pulse(device, r, g, b, times, period_ms)
    if state == "sweep":
        return _cmd_led_sweep(device, r, g, b, times, period_ms)
    return _cmd_led_blink(device, r, g, b, times, period_ms)


def _cmd_led_blink(device, r, g, b, times, period_ms):
    # Alterna color / negro y al final quita el overlay.
    if times < 1:
        print("✗ --times debe ser al menos 1", file=sys.stderr)
        return 1
    period = max(period_ms, 20) / 1000.0
    ok = True
    try:
        for _ in range(times):
            for color in ((r, g, b), (0, 0, 0)):
                status, response = send_command(device, [CMD_LED_ON, *color], CMD_LED_ON)
                if not check_status(status, response) or response is None:
                    ok = False
                    break
                time.sleep(period)
            if not ok:
                break
    finally:
        status, response = send_command(device, [CMD_LED_OFF], CMD_LED_OFF)
        restored = check_status(status, response) and response is not None
    if not ok or not restored:
        return 1
    print(f"✓ Parpadeo x{times} en R:{r} G:{g} B:{b} ({int(period * 1000)} ms por fase); animación restaurada.")
    return 0


def _cmd_led_pulse(device, r, g, b, times, period_ms):
    # Pulso suave (seno^2): la intensidad sube y baja dentro de cada período.
    # times == 0 pulsa hasta Ctrl+C; en ambos casos restaura la animación.
    if times < 0:
        print("✗ --times no puede ser negativo", file=sys.stderr)
        return 1
    period = max(period_ms, 100) / 1000.0
    step = 0.03
    start = time.monotonic()
    deadline = start + period * times if times > 0 else None
    ok = True
    try:
        while True:
            now = time.monotonic()
            if deadline is not None and now >= deadline:
                break
            phase = ((now - start) % period) / period
            level = math.sin(math.pi * phase) ** 2
            color = [int(round(channel * level)) for channel in (r, g, b)]
            status, response = send_command(device, [CMD_LED_ON, *color], CMD_LED_ON)
            if not check_status(status, response) or response is None:
                ok = False
                break
            next_tick = start + (int((now - start) / step) + 1) * step
            delay = next_tick - time.monotonic()
            if delay > 0:
                time.sleep(delay)
    except KeyboardInterrupt:
        print("\nPulso interrumpido por el usuario.")
    finally:
        status, response = send_command(device, [CMD_LED_OFF], CMD_LED_OFF)
        restored = check_status(status, response) and response is not None
    if not ok or not restored:
        return 1
    count = f"x{times}" if times > 0 else "continuo"
    print(f"✓ Pulso {count} en R:{r} G:{g} B:{b} (período {int(period * 1000)} ms); animación restaurada.")
    return 0


def _cmd_led_effect(device, name, color1, color2, period_ms):
    # Efectos locales de firmware: quedan corriendo hasta otro comando o led off.
    mode = EFFECT_MODES[name]
    if period_ms is None:
        period_ms = {"random": 1200, "rainbow": 5000, "gradient": 0}[name]
    period_ms = min(max(period_ms, 0), 65535)
    r, g, b = color1
    r2, g2, b2 = color2
    payload = [CMD_LED_EFFECT, mode, r, g, b, r2, g2, b2, period_ms & 0xFF, (period_ms >> 8) & 0xFF]
    status, response = send_command(device, payload, CMD_LED_EFFECT)
    if not check_status(status, response) or response is None:
        return 1
    extra = f" (período {period_ms} ms)" if period_ms else ""
    print(f"✓ Efecto {name} activo con R:{r} G:{g} B:{b}{extra}; se detiene con 'led off'.")
    return 0


def _cmd_led_sweep(device, r, g, b, times, period_ms):
    # La columna de luz la anima el propio firmware; el host solo la lanza,
    # espera la duración pedida y luego quita el overlay.
    if times < 0:
        print("✗ --times no puede ser negativo", file=sys.stderr)
        return 1
    period_ms = min(max(period_ms, 200), 65535)
    payload = [CMD_LED_SWEEP, r, g, b, period_ms & 0xFF, (period_ms >> 8) & 0xFF]
    status, response = send_command(device, payload, CMD_LED_SWEEP)
    if not check_status(status, response) or response is None:
        return 1
    try:
        if times == 0:
            while True:
                time.sleep(0.5)
        else:
            time.sleep(period_ms * times / 1000.0)
    except KeyboardInterrupt:
        print("\nBarrido interrumpido por el usuario.")
    status, response = send_command(device, [CMD_LED_OFF], CMD_LED_OFF)
    restored = check_status(status, response) and response is not None
    if not restored:
        return 1
    count = f"x{times}" if times > 0 else "continuo"
    print(f"✓ Barrido {count} en R:{r} G:{g} B:{b} (período {period_ms} ms); animación restaurada.")
    return 0


def cmd_status(device):
    status, response = send_command(device, [CMD_STATUS], CMD_STATUS)
    if not check_status(status, response, allow_unknown=True) or response is None:
        return 1
    protocol = response[2] if len(response) > 2 else 0
    rgb_enabled = response[3] if len(response) > 3 else 0
    layer_index = response[4] if len(response) > 4 else 0
    host_led = response[5] if len(response) > 5 else 0
    lines = response[6] if len(response) > 6 else 0
    max_bytes = response[7] if len(response) > 7 else 0
    overlay_mode = response[8] if len(response) > 8 else None
    layer = LAYER_NAMES[layer_index] if layer_index < len(LAYER_NAMES) else f"layer {layer_index}"

    print(f"Protocolo:      v{protocol} (esperado v{PROTOCOL_VERSION})")
    print(f"Capa activa:    {layer}")
    print(f"RGB matrix:     {'encendida' if rgb_enabled else 'apagada'}")
    print(f"LED host:       {'activo' if host_led else 'inactivo'}")
    if overlay_mode is not None:
        print(f"Overlay LED:    {OVERLAY_MODES.get(overlay_mode, f'modo {overlay_mode}')}")
    print(f"Líneas de texto:{lines} (máx {max_bytes} bytes cada una)")
    return 0 if protocol == PROTOCOL_VERSION else 1


def cmd_scan(_args):
    interfaces = find_raw_hid_interfaces()
    if not interfaces:
        print("No se encontró ninguna interfaz QMK Raw HID (0xFF60/0x61).")
        return 1
    for info in interfaces:
        print(
            f"VID=0x{info['vendor_id']:04x} PID=0x{info['product_id']:04x} "
            f"interface={info.get('interface_number')}"
        )
        print(f"  product: {info.get('product_string')}")
        print(f"  path:    {info['path']}")
    return 0


def build_parser():
    parser = argparse.ArgumentParser(
        prog="kyria.py",
        description="Control de la Kyria rev3 por QMK Raw HID (protocolo v2).",
    )
    sub = parser.add_subparsers(dest="command", required=True)

    text_parser = sub.add_parser("text", help="Mostrar texto en una línea del OLED esclavo")
    text_parser.add_argument("line", type=int, choices=range(USER_LINES), metavar="LINE", help="0 o 1")
    text_parser.add_argument("text", nargs="?", default="", help="texto UTF-8 (se recorta a 21 bytes)")

    led_parser = sub.add_parser("led", help="Overlay de color fijo sobre la animación RGB")
    led_parser.add_argument(
        "state",
        choices=["on", "off", "blink", "pulse", "sweep", "random", "rainbow", "gradient"],
        help="on/off/blink/pulse/sweep/random/rainbow/gradient",
    )
    led_parser.add_argument("--color", default="#FF0000", help="color #RRGGBB principal")
    led_parser.add_argument("--color2", default="#00FFFF", help="color #RRGGBB secundaria (gradient)")
    led_parser.add_argument(
        "--times", type=int, default=3, help="repeticiones para 'blink'/'pulse'/'sweep' (0 = continuo en 'pulse'/'sweep')"
    )
    led_parser.add_argument(
        "--period-ms",
        type=int,
        default=None,
        help="ms por fase en 'blink' (250) / período en 'pulse' (250), 'sweep' (3000), 'random' (1200), 'rainbow' (5000)",
    )

    sub.add_parser("status", help="Consultar versión de protocolo, capa y estado RGB")
    sub.add_parser("scan", help="Listar interfaces QMK Raw HID encontradas")

    return parser


def main(argv=None):
    args = build_parser().parse_args(argv)

    if args.command == "scan":
        return cmd_scan(args)

    device = open_device()
    if device is None:
        return 1
    try:
        if args.command == "text":
            return cmd_text(device, args.line, args.text)
        if args.command == "led":
            return cmd_led(device, args.state, args.color, args.color2, args.times, args.period_ms)
        if args.command == "status":
            return cmd_status(device)
        return 1
    finally:
        device.close()


if __name__ == "__main__":
    sys.exit(main())
