import hid
import sys

# TUS IDs
VID = 0x8d1d
PID = 0xcf44
INTERFACE_NUM = 1  # La ganadora

def enviar_texto(texto):
    # 1. Buscar el dispositivo correcto (Interfaz 2)
    path = None
    for d in hid.enumerate(VID, PID):
        if d['interface_number'] == INTERFACE_NUM:
            path = d['path']
            break

    if not path:
        print(f"❌ No se encontró el teclado (Int {INTERFACE_NUM}).")
        return

    try:
        # 2. Abrir conexión
        h = hid.device()
        h.open_path(path)

        # 3. Preparar paquete (33 bytes)
        # Byte 0: 0x00 (Report ID)
        # Byte 1: 0x03 (Comando CMD_OLED_TEXT)
        # Bytes 2+: Tu texto

        buffer = [0] * 33
        buffer[0] = 0x00
        buffer[1] = 0x03

        # Codificar texto
        encoded = texto.encode('utf-8')
        for i, byte in enumerate(encoded):
            if i < 30: # Límite de 30 caracteres
                buffer[i + 2] = byte

        # 4. Enviar
        h.write(buffer)
        print(f"✅ Enviado: '{texto}'")
        h.close()

    except Exception as e:
        print(f"❌ Error: {e}")

if __name__ == "__main__":
    # Puedes pasar el texto como argumento: python3 enviar_oled.py "Hola Mundo"
    msg = "Hola Linux"
    if len(sys.argv) > 1:
        msg = sys.argv[1]

    enviar_texto(msg)
