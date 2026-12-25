/* Copyright 2019 Thomas Baart <thomas@splitkb.com>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 2 of the License, or
 * (at your option) any later version.
 */
#include <stdint.h>
#include QMK_KEYBOARD_H
#include "raw_hid.h"
#include "transactions.h"
#include <string.h>

// --- CONFIGURACIÓN OLED ---
// 21 caracteres visibles + 1 nulo = 22 bytes
#define OLED_LINE_LENGTH 22
#define OLED_NUM_LINES 4

// Buffer de memoria para las 4 líneas
char oled_lines[OLED_NUM_LINES][OLED_LINE_LENGTH] = {
    "ESPERANDO DATOS...", // Linea 0
    "",                   // Linea 1
    "",                   // Linea 2
    ""                    // Linea 3
};

// Flags para saber qué líneas han cambiado y necesitan enviarse al esclavo
// Esto permite acumular cambios mientras el teclado duerme
bool dirty_lines[OLED_NUM_LINES] = {true, true, true, true};

// --- VARIABLES DE DEBUG ESCLAVO ---
volatile uint32_t slave_rpc_count   = 0;
volatile uint32_t slave_last_rpc_ms = 0;
volatile uint32_t slave_scan_count  = 0;
volatile uint32_t slave_scan_rate   = 0;
// Nuevas variables para detalle de paquetes
volatile uint8_t slave_last_line = 0;
volatile uint8_t slave_last_size = 0;

// Comandos RawHID
#define CMD_LED_ON 0x01
#define CMD_LED_OFF 0x02
#define CMD_OLED_TEXT 0x03

enum layers {
    _QWERTY = 0,
    _DVORAK,
    _COLEMAK_DH,
    _NAV,
    _SYM,
    _FUNCTION,
    _ADJUST,
};

#define QWERTY DF(_QWERTY)
#define COLEMAK DF(_COLEMAK_DH)
#define DVORAK DF(_DVORAK)
#define SYM MO(_SYM)
#define NAV MO(_NAV)
#define FKEYS MO(_FUNCTION)
#define ADJUST MO(_ADJUST)

#define CTL_ESC MT(MOD_LCTL, KC_ESC)
#define CTL_QUOT MT(MOD_RCTL, KC_QUOTE)
#define CTL_MINS MT(MOD_RCTL, KC_MINUS)
#define ALT_ENT MT(MOD_LALT, KC_ENT)

// clang-format off
const uint16_t PROGMEM keymaps[][MATRIX_ROWS][MATRIX_COLS] = {
    [_QWERTY] = LAYOUT(
     KC_TAB  , KC_Q ,  KC_W   ,  KC_E  ,   KC_R ,   KC_T ,                                        KC_Y,   KC_U ,  KC_I ,   KC_O ,  KC_P , KC_BSPC,
     CTL_ESC , KC_A ,  KC_S   ,  KC_D  ,   KC_F ,   KC_G ,                                        KC_H,   KC_J ,  KC_K ,   KC_L ,KC_SCLN,CTL_QUOT,
     KC_LSFT , KC_Z ,  KC_X   ,  KC_C  ,   KC_V ,   KC_B , KC_LBRC,KC_CAPS,     FKEYS  , KC_RBRC, KC_N,   KC_M ,KC_COMM, KC_DOT ,KC_SLSH, KC_RSFT,
                                ADJUST , KC_LGUI, ALT_ENT, KC_SPC , NAV   ,     SYM    , KC_SPC ,KC_RALT, KC_RGUI, KC_APP
    ),
    [_DVORAK] = LAYOUT(
     KC_TAB  ,KC_QUOTE,KC_COMM,  KC_DOT,   KC_P ,   KC_Y ,                                        KC_F,   KC_G ,  KC_C ,   KC_R ,  KC_L , KC_BSPC,
     CTL_ESC , KC_A ,  KC_O   ,  KC_E  ,   KC_U ,   KC_I ,                                        KC_D,   KC_H ,  KC_T ,   KC_N ,  KC_S , CTL_MINS,
     KC_LSFT ,KC_SCLN, KC_Q   ,  KC_J  ,   KC_K ,   KC_X , KC_LBRC,KC_CAPS,     FKEYS  , KC_RBRC, KC_B,   KC_M ,  KC_W ,   KC_V ,  KC_Z , KC_RSFT,
                                 ADJUST, KC_LGUI, ALT_ENT, KC_SPC , NAV   ,     SYM    , KC_SPC ,KC_RALT, KC_RGUI, KC_APP
    ),
    [_COLEMAK_DH] = LAYOUT(
     KC_TAB  , KC_Q ,  KC_W   ,  KC_F  ,   KC_P ,   KC_B ,                                        KC_J,   KC_L ,  KC_U ,   KC_Y ,KC_SCLN, KC_BSPC,
     CTL_ESC , KC_A ,  KC_R   ,  KC_S  ,   KC_T ,   KC_G ,                                        KC_M,   KC_N ,  KC_E ,   KC_I ,  KC_O , CTL_QUOT,
     KC_LSFT , KC_Z ,  KC_X   ,  KC_C  ,   KC_D ,   KC_V , KC_LBRC,KC_CAPS,     FKEYS  , KC_RBRC, KC_K,   KC_H ,KC_COMM, KC_DOT ,KC_SLSH, KC_RSFT,
                                 ADJUST, KC_LGUI, ALT_ENT, KC_SPC , NAV   ,     SYM    , KC_SPC ,KC_RALT, KC_RGUI, KC_APP
    ),
    [_NAV] = LAYOUT(
      _______, _______, _______, _______, _______, _______,                                     KC_PGUP, KC_HOME, KC_UP,   KC_END,  KC_VOLU, KC_DEL,
      _______, KC_LGUI, KC_LALT, KC_LCTL, KC_LSFT, _______,                                     KC_PGDN, KC_LEFT, KC_DOWN, KC_RGHT, KC_VOLD, KC_INS,
      _______, _______, _______, _______, _______, _______, _______, KC_SCRL, _______, _______,KC_PAUSE, KC_MPRV, KC_MPLY, KC_MNXT, KC_MUTE, KC_PSCR,
                                 _______, _______, _______, _______, _______, _______, _______, _______, _______, _______
    ),
    [_SYM] = LAYOUT(
      KC_GRV ,   KC_1 ,   KC_2 ,   KC_3 ,   KC_4 ,   KC_5 ,                                       KC_6 ,   KC_7 ,   KC_8 ,   KC_9 ,   KC_0 , KC_EQL ,
     KC_TILD , KC_EXLM,  KC_AT , KC_HASH,  KC_DLR, KC_PERC,                                     KC_CIRC, KC_AMPR, KC_ASTR, KC_LPRN, KC_RPRN, KC_PLUS,
     KC_PIPE , KC_BSLS, KC_COLN, KC_SCLN, KC_MINS, KC_LBRC, KC_LCBR, _______, _______, KC_RCBR, KC_RBRC, KC_UNDS, KC_COMM,  KC_DOT, KC_SLSH, KC_QUES,
                                 _______, _______, _______, _______, _______, _______, _______, _______, _______, _______
    ),
    [_FUNCTION] = LAYOUT(
      _______,  KC_F9 ,  KC_F10,  KC_F11,  KC_F12, _______,                                     _______, _______, _______, _______, _______, _______,
      _______,  KC_F5 ,  KC_F6 ,  KC_F7 ,  KC_F8 , _______,                                     _______, KC_RSFT, KC_RCTL, KC_LALT, KC_RGUI, _______,
      _______,  KC_F1 ,  KC_F2 ,  KC_F3 ,  KC_F4 , _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
                                 _______, _______, _______, _______, _______, _______, _______, _______, _______, _______
    ),
    [_ADJUST] = LAYOUT(
      _______, _______, _______, QWERTY , _______, _______,                                    _______, _______, _______, _______,  _______, _______,
      _______, _______, _______, DVORAK , _______, _______,                                    RM_TOGG, RM_SATU, RM_HUEU, RM_VALU,  RM_NEXT, _______,
      _______, _______, _______, COLEMAK, _______, _______,_______, _______, _______, _______, _______, RM_SATD, RM_HUED, RM_VALD, RM_PREV, _______,
                                 _______, _______, _______,_______, _______, _______, _______, _______, _______, _______
    ),
};

#ifdef OLED_ENABLE
oled_rotation_t oled_init_user(oled_rotation_t rotation) { return OLED_ROTATION_180; }

bool oled_task_user(void) {
    // Limitación de tasa de refresco para no saturar el bus I2C
    static uint16_t oled_timer = 0;
    if (timer_elapsed(oled_timer) < OLED_UPDATE_INTERVAL) {
        return false;
    }
    oled_timer = timer_read();

    if (is_keyboard_master()) {
        // ============================================================
        // LADO MAESTRO (Izquierdo/USB): Muestra Estado Original
        // ============================================================

        // QMK Logo and version information
        // clang-format off
        static const char PROGMEM qmk_logo[] = {
            0x80,0x81,0x82,0x83,0x84,0x85,0x86,0x87,0x88,0x89,0x8a,0x8b,0x8c,0x8d,0x8e,0x8f,0x90,0x91,0x92,0x93,0x94,
            0xa0,0xa1,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,0xa8,0xa9,0xaa,0xab,0xac,0xad,0xae,0xaf,0xb0,0xb1,0xb2,0xb3,0xb4,
            0xc0,0xc1,0xc2,0xc3,0xc4,0xc5,0xc6,0xc7,0xc8,0xc9,0xca,0xcb,0xcc,0xcd,0xce,0xcf,0xd0,0xd1,0xd2,0xd3,0xd4,0};
        // clang-format on

        oled_write_P(qmk_logo, false);
        oled_write_P(PSTR("\n"), false);
        oled_write_P(PSTR("Kyria rev3.0"), false);
        oled_write_P(PSTR("\n\n"), false);

        // Host Keyboard Layer Status
        oled_write_P(PSTR("Layer: "), false);
        switch (get_highest_layer(layer_state | default_layer_state)) {
            case _QWERTY:
                oled_write_P(PSTR("QWERTY\n"), false);
                break;
            case _DVORAK:
                oled_write_P(PSTR("Dvorak\n"), false);
                break;
            case _COLEMAK_DH:
                oled_write_P(PSTR("Colemak-DH\n"), false);
                break;
            case _NAV:
                oled_write_P(PSTR("Nav\n"), false);
                break;
            case _SYM:
                oled_write_P(PSTR("Sym\n"), false);
                break;
            case _FUNCTION:
                oled_write_P(PSTR("Function\n"), false);
                break;
            case _ADJUST:
                oled_write_P(PSTR("Adjust\n"), false);
                break;
            default:
                oled_write_P(PSTR("Undefined\n"), false);
        }

        // Write host Keyboard LED Status to OLEDs
        led_t led_usb_state = host_keyboard_led_state();
        oled_write_P(led_usb_state.num_lock ? PSTR("NUMLCK ") : PSTR("       "), false);
        oled_write_P(led_usb_state.caps_lock ? PSTR("CAPLCK ") : PSTR("       "), false);
        oled_write_P(led_usb_state.scroll_lock ? PSTR("SCRLCK ") : PSTR("       "), false);

    } else {
        // ============================================================
        // LADO ESCLAVO (Derecho): Texto Usuario + Dashboard Debug
        // ============================================================

        char debug_buf[OLED_LINE_LENGTH + 1];

        for (int i = 0; i < OLED_NUM_LINES; i++) {
            oled_set_cursor(0, i * 2);

            if (i < 2) {
                // Líneas 0 y 1: Texto del usuario (USB)
                oled_write(oled_lines[i], false);
                int current_len = strlen(oled_lines[i]);
                for (int s = current_len; s < 21; s++)
                    oled_write_char(' ', false);
            } else if (i == 2) {
                // Línea 2: Datos de Comunicación (Último paquete)
                // RPC:Total L:IndexLine S:Size
                snprintf(debug_buf, sizeof(debug_buf), "RPC:%lu L:%u S:%u", slave_rpc_count, slave_last_line, slave_last_size);
                oled_write(debug_buf, false);
                int current_len = strlen(debug_buf);
                for (int s = current_len; s < 21; s++)
                    oled_write_char(' ', false);
            } else if (i == 3) {
                // Línea 3: Rendimiento y Tiempo
                uint32_t uptime = timer_read32() / 1000;
                snprintf(debug_buf, sizeof(debug_buf), "Hz:%lu Up:%lus", slave_scan_rate, uptime);
                oled_write(debug_buf, false);
                int current_len = strlen(debug_buf);
                for (int s = current_len; s < 21; s++)
                    oled_write_char(' ', false);
            }
        }
    }

    return false;
}
#endif

// --- SINCRONIZACIÓN SPLIT ---
// Esta función se ejecuta en el ESCLAVO cuando recibe datos
void slave_oled_sync_handler(uint8_t in_buflen, const void *in_data, uint8_t out_buflen, void *out_data) {
    const uint8_t *data     = (const uint8_t *)in_data;
    uint8_t        line_idx = data[0];

    slave_rpc_count++;
    slave_last_rpc_ms = timer_read32();
    slave_last_line   = line_idx;
    slave_last_size   = in_buflen;

    // Verificación de seguridad

    // Verificación de seguridad
    if (line_idx < OLED_NUM_LINES) {
        // Copiar texto. Restamos 1 al tamaño porque el primer byte era el índice.
        // in_buflen incluye el índice + texto + nulo.
        uint8_t text_len = in_buflen - 1;

        // Protección extra contra desbordamiento en el esclavo
        if (text_len >= OLED_LINE_LENGTH) text_len = OLED_LINE_LENGTH - 1;

        memcpy(oled_lines[line_idx], &data[1], text_len);

        // Garantizar terminación nula
        oled_lines[line_idx][text_len] = '\0';
    }
}

void keyboard_pre_init_user(void) {
    gpio_set_pin_output(24);
    gpio_write_pin_high(24);
}

void keyboard_post_init_user(void) {
    // Registrar RPC para sincronización
    transaction_register_rpc(RPC_ID_OLED_SYNC, slave_oled_sync_handler);
}

// --- RECEPCIÓN RAW HID ---
void raw_hid_receive(uint8_t *data, uint8_t length) {
    switch (data[0]) {
        case CMD_LED_ON:
            // Aplicar el color recibido desde el host (R, G, B)
            rgb_matrix_set_color_all(data[1], data[2], data[3]);
            break;

        case CMD_LED_OFF:
            rgb_matrix_set_color_all(0, 0, 0);
            // writePinHigh(24);
            break;

        case CMD_OLED_TEXT: { // Bloque para variables locales
            uint8_t line_index = data[1];

            // 1. Protección de rango de línea
            if (line_index >= OLED_NUM_LINES) return;

            // 2. Protección de terminación nula del paquete USB
            // Esto es CRUCIAL para evitar lecturas de memoria prohibida
            data[length - 1] = '\0';

            // 3. Copia segura al buffer
            // Usamos snprintf para no pasarnos jamás de OLED_LINE_LENGTH
            snprintf(oled_lines[line_index], OLED_LINE_LENGTH, "%s", (char *)&data[2]);

            // 4. Marcamos la línea como "Sucia" (Dirty)
            // NO sincronizamos aquí directamente. Lo hará housekeeping_task_user
            // cuando sea seguro y la pantalla esté encendida.
            dirty_lines[line_index] = true;

            // Debug (visible si usas 'qmk console')
            // uprintf("OLED L%d: %s\n", line_index, oled_lines[line_index]);
        } break;
    }
}

// --- TAREAS DE FONDO (Housekeeping) ---
void housekeeping_task_user(void) {
    // Lógica de medición para el esclavo
    if (!is_keyboard_master()) {
        static uint32_t last_scan_ms = 0;
        slave_scan_count++;
        if (timer_elapsed32(last_scan_ms) > 1000) {
            slave_scan_rate  = slave_scan_count;
            slave_scan_count = 0;
            last_scan_ms     = timer_read32();
        }
    }

    if (is_keyboard_master()) {
        // Solo intentamos sincronizar si la pantalla está ENCENDIDA.
        // Esto evita despertar al esclavo innecesariamente (parpadeos).
        if (is_oled_on()) {
            // Recorremos las líneas para ver si alguna necesita actualizarse
            for (int i = 0; i < OLED_NUM_LINES; i++) {
                if (dirty_lines[i]) {
                    // Preparamos paquete: [Indice] + [Texto]
                    uint8_t sync_buffer[OLED_LINE_LENGTH + 1];
                    sync_buffer[0] = i;

                    // Copiamos el texto
                    strcpy((char *)&sync_buffer[1], oled_lines[i]);

                    // Calculamos tamaño real para no enviar bytes basura
                    uint8_t packet_size = strlen(oled_lines[i]) + 2; // +1 indice +1 nulo

                    // Enviamos
                    transaction_rpc_send(RPC_ID_OLED_SYNC, packet_size, sync_buffer);

                    // Marcamos como limpia
                    dirty_lines[i] = false;

                    // IMPORTANTE: Retornamos aquí.
                    // Solo enviamos UNA línea por ciclo de housekeeping para no saturar
                    // la conexión serial y evitar lag en el tecleo.
                    // Si hay más líneas sucias, se enviarán en los siguientes milisegundos.
                    return;
                }
            }
        }
    }
}
