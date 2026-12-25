import hid
import time

# TUS IDs
VID = 0x8d1d
PID = 0xcf44

def send_debug_pattern():
    # Buscar interfaz 2
    path = None
    for d in hid.enumerate(VID, PID):
        if d['interface_number'] == 2:
            path = d['path']
            break

    if not path:
        print("No encuentro el teclado.")
        return

    print(f"Abriendo {path}...")
    h = hid.device()
    h.open_path(path)

    # --- ENVIAR PATRÓN DE PRUEBA ---
    # Queremos ver dónde caen los bytes
    # Byte 0 (Report ID para HIDAPI) = 0x00
    # Byte 1 (Data[0] en C) = 0xAA
    # Byte 2 (Data[1] en C) = 0xBB
    # Byte 3 (Data[2] en C) = 0xCC
    # Byte 4 (Data[3] en C) = 0xDD

    buffer = [0] * 33
    buffer[0] = 0x00 # Report ID
    buffer[1] = 0xAA # <--- Debería ser data[0]
    buffer[2] = 0xBB # <--- Debería ser data[1]
    buffer[3] = 0xCC
    buffer[4] = 0xDD

    print("Enviando: AA BB CC DD")
    h.write(buffer)
    h.close()

if __name__ == "__main__":
    send_debug_pattern()
