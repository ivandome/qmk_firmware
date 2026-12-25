#!/usr/bin/env python3
"""Kyria rev3 host control over QMK Raw HID (protocol v2).

Subcommands:
  text LINE TEXT   Show TEXT on a user OLED line (LINE 0 or 1)
  led on|off       Overlay a solid color / turn the RGB matrix off
  status           Query protocol version, layer and RGB state
  scan             List the QMK Raw HID interfaces found

The keyboard answers every command with a 32-byte ACK report:
  byte 0: command echoed
  byte 1: status (0 = ok, see STATUS_NAMES)
  byte 2+: command specific payload
"""
import argparse
import sys
import time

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

STATUS_NAMES = {
    0: "OK",
    1: "longitud inválida",
    2: "línea inválida",
    3: "comando desconocido",
}

USER_LINES = 2
MAX_TEXT_BYTES = 21
PROTOCOL_VERSION = 2
LAYER_NAMES = ["QWERTY", "Dvorak", "Colemak-DH", "Nav", "Sym", "Function", "Adjust"]


def truncate_utf8(text, max_bytes):
    """Truncate text to at most max_bytes UTF-8 bytes without splitting a code point."""
    encoded = text.encode("utf-8")
    if len(encoded) <= max_bytes:
        return encoded, False
    out = bytearray()
    for char in text:
        chunk = char.encode("utf-8")
        if len(out) + len(chunk) > max_bytes:
            break
        out += chunk
    return bytes(out), True


def find_raw_hid_interfaces():
    matches = []
    for info in hid.enumerate(VID, PID):
        if info.get("usage_page") == RAW_USAGE_PAGE and info.get("usage") == RAW_USAGE_ID:
            matches.append(info)
    return matches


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
    for _ in range(16):
        try:
            if not device.read(33, 0):
                break
        except Exception:
            break


def send_command(device, payload, expect_cmd, timeout_ms=500):
    """Send one command and wait for its ACK. Returns (status, response) or (None, None)."""
    report = [0x00] * 33
    for index, byte in enumerate(payload[:32]):
        report[index + 1] = byte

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
    data, truncated = truncate_utf8(text, MAX_TEXT_BYTES)
    payload = [CMD_OLED_TEXT, line] + list(data)
    status, response = send_command(device, payload, CMD_OLED_TEXT)
    if not check_status(status, response) or response is None:
        return 1
    accepted = response[3] if len(response) > 3 else len(data)
    print(f"✓ Línea {line} actualizada ({accepted} bytes): '{data.decode('utf-8')}'")
    if truncated:
        print(f"⚠️  Texto recortado a {MAX_TEXT_BYTES} bytes (límite de la pantalla).")
    return 0


def cmd_led(device, state, color_arg):
    if state == "off":
        status, response = send_command(device, [CMD_LED_OFF], CMD_LED_OFF)
        if not check_status(status, response) or response is None:
            return 1
        print("✓ RGB matrix apagada (LED OFF).")
        return 0

    try:
        r, g, b = parse_color(color_arg)
    except ValueError as exc:
        print(f"✗ {exc}", file=sys.stderr)
        return 1
    status, response = send_command(device, [CMD_LED_ON, r, g, b], CMD_LED_ON)
    if not check_status(status, response) or response is None:
        return 1
    print(f"✓ LED ON color R:{r} G:{g} B:{b} (sobrescribe el efecto mientras esté activo).")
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
    layer = LAYER_NAMES[layer_index] if layer_index < len(LAYER_NAMES) else f"layer {layer_index}"

    print(f"Protocolo:      v{protocol} (esperado v{PROTOCOL_VERSION})")
    print(f"Capa activa:    {layer}")
    print(f"RGB matrix:     {'encendida' if rgb_enabled else 'apagada'}")
    print(f"LED host:       {'activo' if host_led else 'inactivo'}")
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
            f"interface={info.get('interface_number')} usage=0x{info['usage_page']:04x}/0x{info['usage']:02x}"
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

    led_parser = sub.add_parser("led", help="Controlar la matriz RGB")
    led_parser.add_argument("state", choices=["on", "off"])
    led_parser.add_argument("--color", default="#FF0000", help="color #RRGGBB para 'led on'")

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
            return cmd_led(device, args.state, args.color)
        if args.command == "status":
            return cmd_status(device)
        return 1
    finally:
        device.close()


if __name__ == "__main__":
    sys.exit(main())
