import hid
import sys
import argparse

# --- CONFIGURACIÓN ---
# IDs de tu Kyria Rev3 (RP2040)
VID = 0x8d1d
PID = 0xcf44
INTERFACE_NUM = 1  # <-- CONFIRMADO: Usamos la Interfaz 1

# Comandos definidos en keymap.c
CMD_LED_ON    = 0x01
CMD_LED_OFF   = 0x02
CMD_OLED_TEXT = 0x03

def get_device():
    """Busca y abre el dispositivo en la Interfaz 1"""
    path = None
    # Buscar el dispositivo
    for d in hid.enumerate(VID, PID):
        if d['interface_number'] == INTERFACE_NUM:
            path = d['path']
            break

    if not path:
        print(f"❌ No se encontró el teclado Kyria en la Interfaz {INTERFACE_NUM}.")
        print("   Asegúrate de que está conectado y tienes permisos (udev rules).")
        return None

    try:
        h = hid.device()
        h.open_path(path)
        return h
    except Exception as e:
        print(f"❌ Error abriendo el dispositivo: {e}")
        return None


def send_text_to_line(device, line_num, text):
    try:
        buffer = [0] * 33
        buffer[0] = 0x00        # Report ID
        buffer[1] = 0x03        # Comando Texto
        buffer[2] = line_num    # <--- NUEVO: Byte de línea (0, 1, 2, 3)

        # El texto va del byte 3 en adelante (29 bytes disponibles)
        # Recortamos a 21 para que quede bonito en pantalla
        safe_text = text[:21]

        encoded = safe_text.encode('utf-8')
        for i, byte in enumerate(encoded):
            if i < 29:
                buffer[i + 3] = byte # Nota el offset +3

        device.write(buffer)

        # DEGUG
        print(f"✅ Texto enviado a la línea {line_num}: '{safe_text}'")

        return True
    except Exception as e:
        print(f"Error: {e}")
        return False


def main():
    # Configurar argumentos de línea de comandos
    parser = argparse.ArgumentParser(description="Controlar Kyria Split KB (OLED y LEDs)")

    # Opción para número de línea
    parser.add_argument("--line", type=int, default=0, help="Número de línea (0-3)")

    # Opción para texto
    parser.add_argument("-t", "--text", type=str, help="Texto para mostrar en la pantalla OLED")

    # Opción para LED (on/off)
    parser.add_argument("-l", "--led", choices=['on', 'off'], help="Encender o apagar el LED del controlador")

    # Opción para color (Hex)
    parser.add_argument("-c", "--color", type=str, default="#FF0000", help="Color en formato Hex (ej: #FF0000)")

    args = parser.parse_args()

    # Si no se pasan argumentos, mostrar ayuda
    if not args.text and not args.led:
        parser.print_help()
        return

    # Conectar
    dev = get_device()
    if not dev:
        return

    # Procesar comando LED
    if args.led:
        if args.led == 'on':
            r, g, b = 255, 0, 0 # Default rojo
            if args.color:
                try:
                    hex_val = args.color.lstrip('#')
                    r, g, b = tuple(int(hex_val[i:i+2], 16) for i in (0, 2, 4))
                except Exception:
                    print("⚠️ Formato de color inválido, usando rojo por defecto.")

            print(f"💡 Enviando comando: LED ON (R:{r} G:{g} B:{b})")
            send_command(dev, CMD_LED_ON, r, g, b)
        elif args.led == 'off':
            print("🌑 Enviando comando: LED OFF")
            send_command(dev, CMD_LED_OFF)

    # Procesar comando Texto
    if args.text:
        print(f"📺 Enviando texto: '{args.text}'")
        send_text_to_line(dev, args.line, args.text)

    dev.close()

if __name__ == "__main__":
    main()
