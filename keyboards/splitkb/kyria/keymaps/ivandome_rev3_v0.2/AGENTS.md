# Proyecto: Kyria Custom Keymap (ivandome_rev3_v0.2)

Este proyecto contiene un firmware altamente personalizado para el teclado split **Kyria Rev3** (basado en el microcontrolador **RP2040**), junto con una herramienta de integración en Python para el control externo de sus pantallas OLED y LEDs.

## 🚀 Resumen Técnico

- **Hardware:** Kyria Rev3 (RP2040).
- **Firmware:** Basado en QMK con soporte para comunicación Split avanzada.
- **Características Clave:**
  - **Sincronización OLED Custom:** Utiliza transacciones RPC personalizadas para enviar texto desde el lado maestro al esclavo.
  - **Dashboard de Debug:** La pantalla derecha muestra telemetría en tiempo real (RPC count, tasa de escaneo en Hz, uptime).
  - **Integración RawHID:** Permite a una computadora host enviar comandos (texto OLED, control de LEDs, estado) directamente al teclado mediante Python, con ACK de respuesta.
  - **Optimización de Rendimiento:** Intervalos de actualización OLED controlados por `OLED_UPDATE_INTERVAL` para evitar saturación del bus I2C y lag en el escaneo de teclas.

## 📂 Estructura del Proyecto

- `keymap.c`: Lógica principal del teclado, gestión de capas, protocolo RawHID, y manejo de transacciones RPC.
- `config.h` & `rules.mk`: Configuración de hardware, habilitación de RawHID, Consola y Matrix RGB.
- `kyria.py`: CLI única para interactuar con el teclado desde el terminal (incluye `send_led_frame()`).
- `kyria_anim.py`: animaciones arbitrarias por LED desde la PC (plasma, rainbow, wave, noise, random).
- `kyria_demo.py`: demo/showcase completo (~14 s) con OLED, efectos locales y cometa custom por LED.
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

### Uso de la CLI Python
La herramienta permite controlar el teclado en tiempo real. Se recomienda utilizar el entorno virtual:

```bash
# Instalación inicial
python3 -m venv venv
./venv/bin/pip install -r requirements.txt

# Mostrar texto en una línea del OLED esclavo (líneas 0 y 1)
./venv/bin/python kyria.py text 0 "Hola Mundo"
./venv/bin/python kyria.py text 1 "Segunda línea"

# Superponer un color fijo a la animación RGB (ambas mitades), parpadear, o volver a la animación
./venv/bin/python kyria.py led on --color "#00FF00"
./venv/bin/python kyria.py led blink --color "#FF69B4" --times 5 --period-ms 250
./venv/bin/python kyria.py led pulse --color "#FF0000" --times 3 --period-ms 1000   # 0 = continuo (Ctrl+C)
./venv/bin/python kyria.py led sweep --color "#FF69B4" --times 2 --period-ms 3000  # columna de luz izq->der
./venv/bin/python kyria.py led random --color "#FF69B4" --period-ms 1200         # destellos aleatorios
./venv/bin/python kyria.py led rainbow --period-ms 5000                          # arcoíris animado
./venv/bin/python kyria.py led gradient --color "#FF0000" --color2 "#0000FF"     # gradiente espacial
./venv/bin/python kyria.py led off

# Animaciones arbitrarias por LED desde la PC (frames Raw HID, ~20 fps)
./venv/bin/python kyria_anim.py --effect plasma --fps 20 --seconds 5
./venv/bin/python kyria_anim.py --effect noise --seconds 0   # hasta Ctrl+C

# Showcase completo (OLED + gradiente + sweep + random + rainbow + cometa)
./venv/bin/python kyria_demo.py

# Consultar versión de protocolo, capa activa y estado RGB
./venv/bin/python kyria.py status

# Listar interfaces QMK Raw HID encontradas
./venv/bin/python kyria.py scan
```

## 🔌 Protocolo Raw HID (v2)

Reportes de 32 bytes (host → teclado), con ACK de 32 bytes (teclado → host).

| Comando | Byte 0 | Datos |
| --- | --- | --- |
| LED ON | `0x01` | `[1]=R`, `[2]=G`, `[3]=B` |
| LED OFF | `0x02` | — |
| Texto OLED | `0x03` | `[1]=línea (0-1)`, `[2..]=ASCII imprimible (máx. 21 bytes)` |
| Estado | `0x04` | — |
| Barrido | `0x05` | `[1]=R`, `[2]=G`, `[3]=B`, `[4..5]=período ms (LE, mín. 200)` |
| Efecto local | `0x06` | `[1]=modo (3=random, 4=rainbow, 5=gradient)`, `[2..4]=RGB1`, `[5..7]=RGB2`, `[8..9]=período ms (LE)` |
| Frame LED | `0x07` | `[1]=start index`, `[2]=count (1-9) | 0x80 si commitea frame`, `[3..]=count x RGB` |

ACK: `[0]=comando`, `[1]=estado` (`0=OK`, `1=longitud inválida`, `2=línea inválida`, `3=comando desconocido`).
Para `CMD_OLED_TEXT` OK: `[2]=línea`, `[3]=bytes aceptados`.
Para `CMD_STATUS` OK: `[2]=versión de protocolo (2)`, `[3]=RGB habilitada`, `[4]=capa activa`, `[5]=LED host activo`, `[6]=líneas de usuario`, `[7]=máximo de bytes por línea`, `[8]=modo overlay (0=apagado, 1=sólido, 2=barrido, 3=random, 4=arcoriris, 5=gradiente, 6=frame host)`.

`CMD_LED_ON` superpone un color fijo sobre la animación RGB; `CMD_LED_OFF` quita ese overlay y vuelve a la animación normal (para apagar/encender la matriz usá la tecla `RM_TOGG` de la capa Adjust). El overlay se sincroniza al lado esclavo con el RPC `RPC_ID_LED_SYNC`, así que ambas mitades muestran el mismo color, y se escala por la luminosidad configurada de la matriz (`rgb_matrix_get_val()`, tope 128) para no exceder la corriente de USB. `led blink` alterna color/negro `--times` veces con `--period-ms` por fase y termina restaurando la animación. `led pulse` hace lo mismo pero con intensidad senoidal suave (`sen^2`) dentro de cada período; con `--times 0` pulsa hasta Ctrl+C y en ambos casos restaura la animación. `led sweep` corre en el firmware un barrido de una columna vertical de luz que recorre las x de los LEDs (0..224) de izquierda a derecha atravesando ambas mitades; usa el timer sincronizado de la split. `led random` (destellos aleatorios con fase y período por LED derivados de un hash), `led rainbow` (arcoíris por x que rota el matiz) y `led gradient` (gradiente espacial color1→color2) también corren en firmware hasta que se manda `led off` o otro efecto. El estado se sincroniza al esclavo por `RPC_ID_LED_SYNC` (paquete de 10 bytes: modo, RGB1, RGB2, período), así ambas mitades muestran el mismo efecto. En modo `frame` (6) el host envía los 62 LEDs en chunks de hasta 9 (`CMD_LED_FRAME`); el maestro guarda el frame y al commitear reenvía la mitad esclava (31 LEDs x 3 bytes = 93 bytes) por `RPC_ID_LED_FRAME_SYNC` (`RPC_M2S_BUFFER_SIZE 128`). `kyria_anim.py` usa esta API para dibujar cualquier animación desde Python; los colores también se escalan por `rgb_matrix_get_val()`.

La CLI descubre el teclado por **usage page `0xFF60` / usage `0x61`** (QMK Raw HID), con fallback en Linux al report descriptor de sysfs y, si el driver está desprendido, al único endpoint OUT entre las interfaces HID. No depende del número de interfaz.

## 🧠 Convenciones de Desarrollo

1. **Gestión de Memoria OLED:** Las líneas de usuario (2 líneas x 22 bytes) se almacenan en `oled_lines`. Los cambios se marcan como "sucios" (`dirty_lines`) y se sincronizan de forma asíncrona en `housekeeping_task_user`; solo se limpia el flag si el envío RPC fue aceptado.
2. **Seguridad RawHID:** Se validan longitudes, rango de línea y terminación nula en la recepción de paquetes USB. La fuente del OLED solo dibuja ASCII imprimible: la CLI translitera acentos (`á`→`a`) y reemplaza otros caracteres no ASCII por `?`, y recorta a 21 bytes antes de enviar.
3. **Depuración:** La tasa de escaneo (Hz) en el lado esclavo es un indicador crítico de salud. Valores >1000Hz son ideales.
4. **Layout:** El teclado utiliza un sistema de capas (QWERTY, Dvorak, Colemak, Nav, Sym, Fun, Adjust) optimizado para minimalismo y ergonomía.
