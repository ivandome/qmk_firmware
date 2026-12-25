import hid
import time

# TUS IDs (Verificados anteriormente)
VID = 0x8d1d
PID = 0xcf44

def brute_force_send():
    print(f"Buscando teclado VID=0x{VID:04x} PID=0x{PID:04x}...")

    interfaces = hid.enumerate(VID, PID)

    if not interfaces:
        print("❌ No se encontró el teclado.")
        return

    print(f"✅ Se encontraron {len(interfaces)} interfaces.")

    # Mensaje a enviar
    # Usamos 32 bytes directos (sin Report ID 0x00 al principio)
    # y luego probamos con Report ID.

    for device_info in interfaces:
        if_num = device_info['interface_number']
        path = device_info['path']

        print(f"\n--- Probando INTERFAZ {if_num} ---")
        print(f"Path: {path}")

        try:
            h = hid.device()
            h.open_path(path)

            msg_str = f"INT {if_num}" # Texto corto: "INT 0", "INT 1", etc.

            # --- INTENTO A: 33 Bytes (Byte 0 = 0x00) ---
            buff_a = [0] * 33
            buff_a[0] = 0x00
            buff_a[1] = 0x03 # CMD (si usas switch)
            # Escribir texto
            for i, c in enumerate(msg_str):
                buff_a[i+2] = ord(c)

            try:
                h.write(buff_a)
                print(f"   ➡️  Enviado (Formato 33 bytes). ¡MIRA LA PANTALLA!")
            except Exception as e:
                print(f"   ⚠️  Fallo formato A: {e}")

            # --- INTENTO B: 32 Bytes (Sin byte 0) ---
            buff_b = [0] * 32
            buff_b[0] = 0x03 # CMD directo
            for i, c in enumerate(msg_str):
                buff_b[i+1] = ord(c)

            try:
                h.write(buff_b)
                print(f"   ➡️  Enviado (Formato 32 bytes). ¡MIRA LA PANTALLA!")
            except Exception as e:
                print(f"   ⚠️  Fallo formato B: {e}")

            h.close()

            print("⏳ Esperando 2 segundos antes de probar la siguiente...")
            time.sleep(2)

        except Exception as e:
            print(f"❌ No se pudo abrir la interfaz {if_num}: {e}")

if __name__ == "__main__":
    brute_force_send()
