import hid

print("--- Escaneando dispositivos HID ---")
devices = hid.enumerate()

found_any = False

for d in devices:
    # Filtramos para mostrar solo dispositivos que parezcan tu teclado
    # (Si no sale nada, comenta la línea 'if' para ver todo)
    # Buscamos por nombre común de QMK o Kyria
    name = d.get('product_string', '').lower()
    mfg = d.get('manufacturer_string', '').lower()

    if 'kyria' in name or 'splitkb' in mfg or 'qmk' in mfg or 'rp2040' in name:
        found_any = True
        print(f"\nDispositivo encontrado: {d['manufacturer_string']} - {d['product_string']}")
        print(f"  VID: 0x{d['vendor_id']:04x} | PID: 0x{d['product_id']:04x}")
        print(f"  Path: {d['path']}")
        print(f"  Usage Page: 0x{d['usage_page']:04x} | Usage: 0x{d['usage']:04x}")
        print(f"  Interface: {d['interface_number']}")

if not found_any:
    print("\nNo se encontraron dispositivos que coincidan con 'kyria', 'splitkb' o 'qmk'.")
    print("Ejecuta 'lsusb' en la terminal para ver si el teclado está conectado.")
