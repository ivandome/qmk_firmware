MCU = RP2040
BOOTLOADER = rp2040

RAW_ENABLE = yes        # Enable RAW HID API
CONSOLE_ENABLE = yes    # Para depurar si falla (IMPORTANTE AHORA)

SPLIT_KEYBOARD = yes
SPLIT_COMMON_ENABLE = yes

VIA_ENABLE = no         # Desactivar VIA para que no robe la señal
VIAL_ENABLE = no        # Desactivar VIAL
LTO_ENABLE = no        # Opcional, ayuda a reducir tamaño

OLED_ENABLE = yes		# Enable OLED display support
RGB_MATRIX_ENABLE = yes # Disable keyboard RGB matrix, as it is enabled by default on rev3
RGBLIGHT_ENABLE = no    # Enable keyboard RGB underglow
ENCODER_ENABLE = no     # Enables the use of one or more encoders
