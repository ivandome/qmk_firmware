# Proyecto: Kyria Custom Keymap (ivandome_rev3_v0.2)

Este proyecto contiene un firmware altamente personalizado para el teclado split **Kyria Rev3** (basado en el microcontrolador **RP2040**), junto con herramientas de integración en Python para el control externo de sus pantallas OLED y LEDs.

## 🚀 Resumen Técnico

- **Hardware:** Kyria Rev3 (RP2040).
- **Firmware:** Basado en QMK con soporte para comunicación Split avanzada.
- **Características Clave:**
  - **Sincronización OLED Custom:** Utiliza transacciones RPC personalizadas para enviar texto desde el lado maestro al esclavo.
  - **Dashboard de Debug:** La pantalla derecha muestra telemetría en tiempo real (RPC count, tasa de escaneo en Hz, uptime).
  - **Integración RawHID:** Permite a una computadora host enviar comandos (texto OLED, control de LEDs) directamente al teclado mediante Python.
  - **Optimización de Rendimiento:** Intervalos de actualización OLED controlados para evitar saturación del bus I2C y lag en el escaneo de teclas.

## 📂 Estructura del Proyecto

- `keymap.c`: Lógica principal del teclado, gestión de capas, y manejo de transacciones RPC.
- `config.h` & `rules.mk`: Configuración de hardware, habilitación de RawHID, Consola y Matrix RGB.
- `control_kyria.py`: Script principal para interactuar con el teclado desde el terminal (envío de texto a líneas específicas del OLED).
- `scan_devices.py` & `test_oled.py`: Utilidades para diagnóstico de conexión HID.
- `venv/`: Entorno virtual Python para las dependencias de los scripts.

## 🛠️ Comandos de Construcción y Uso

### Compilación y Flasheo (QMK)
Para compilar y flashear este keymap (asumiendo que estás en la raíz de `qmk_firmware`):

```bash
# Compilar
qmk compile -kb splitkb/kyria/rev3 -km ivandome_rev3_v0.2 -e CONVERT_TO=rp2040_ce

# Flashear (pon el teclado en modo bootloader primero)
qmk flash -kb splitkb/kyria/rev3 -km ivandome_rev3_v0.2 -e CONVERT_TO=rp2040_ce
```

### Uso de Herramientas Python
Los scripts permiten controlar el teclado en tiempo real. Se recomienda utilizar el entorno virtual:

```bash
# Instalación inicial
python3 -m venv venv
./venv/bin/pip install -r requirements.txt

# Enviar texto a la línea 0 del OLED derecho
./venv/bin/python control_kyria.py --line 0 --text "Hola Mundo"
```

## 🧠 Convenciones de Desarrollo

1. **Gestión de Memoria OLED:** Las líneas de texto se almacenan en un buffer de 4x22 bytes. Los cambios se marcan como "sucios" (`dirty_lines`) y se sincronizan de forma asíncrona en el `housekeeping_task_user` para no impactar la latencia de escritura.
2. **Seguridad RawHID:** Se implementan protecciones contra desbordamiento de búfer y terminaciones nulas en la recepción de paquetes USB.
3. **Depuración:** La tasa de escaneo (Hz) en el lado esclavo es un indicador crítico de salud. Valores >1000Hz son ideales.
4. **Layout:** El teclado utiliza un sistema de capas (QWERTY, Dvorak, Colemak, Nav, Sym, Fun, Adjust) optimizado para minimalismo y ergonomía.
