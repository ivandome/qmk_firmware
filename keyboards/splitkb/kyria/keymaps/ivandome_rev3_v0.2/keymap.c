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
#include "color.h"
#include <lib/lib8tion/lib8tion.h>
#include <string.h>

// --- CONFIGURACIÓN OLED ---
// 21 caracteres visibles + 1 nulo = 22 bytes
#define OLED_LINE_LENGTH 22
#define OLED_MAX_TEXT (OLED_LINE_LENGTH - 1)
// Líneas de texto de usuario visibles en el OLED esclavo (0 y 1).
// Las filas 2 y 3 del display están reservadas para el dashboard de debug.
#define OLED_USER_LINES 2
#define OLED_NUM_LINES 4

// Versión del protocolo Raw HID host -> teclado
#define PROTOCOL_VERSION 2

// Buffer de memoria para las líneas de usuario
char oled_lines[OLED_USER_LINES][OLED_LINE_LENGTH] = {
    "ESPERANDO DATOS...", // Linea 0
    ""                    // Linea 1
};

// Flags para saber qué líneas han cambiado y necesitan enviarse al esclavo
// Esto permite acumular cambios mientras el teclado duerme
bool dirty_lines[OLED_USER_LINES] = {true, true};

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
#define CMD_STATUS 0x04
#define CMD_LED_SWEEP 0x05
#define CMD_LED_EFFECT 0x06
#define CMD_LED_FRAME 0x07

// Estados de la respuesta (ACK) del teclado hacia el host
#define ACK_OK 0
#define ACK_INVALID_LENGTH 1
#define ACK_INVALID_LINE 2
#define ACK_UNKNOWN_COMMAND 3
#define ACK_INVALID_MODE 4
#define ACK_INVALID_INDEX 5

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
    // El refresco lo limita el core con OLED_UPDATE_INTERVAL.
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

            if (i < OLED_USER_LINES) {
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
    (void)out_buflen;
    (void)out_data;

    // Paquete mínimo: [índice] + al menos un byte de texto/nulo.
    if (in_buflen < 2) return;

    const uint8_t *data     = (const uint8_t *)in_data;
    uint8_t        line_idx = data[0];

    slave_rpc_count++;
    slave_last_rpc_ms = timer_read32();
    slave_last_line   = line_idx;
    slave_last_size   = in_buflen;

    if (line_idx >= OLED_USER_LINES) return;

    // In_buflen incluye el índice; el maestro envía texto + nulo.
    uint8_t text_len = in_buflen - 1;
    if (text_len > OLED_MAX_TEXT) text_len = OLED_MAX_TEXT;

    memcpy(oled_lines[line_idx], &data[1], text_len);
    oled_lines[line_idx][text_len] = '\0';
}

#ifdef RGB_MATRIX_ENABLE
#    define HOST_LED_MODE_OFF 0
#    define HOST_LED_MODE_SOLID 1
#    define HOST_LED_MODE_SWEEP 2
#    define HOST_LED_MODE_RANDOM 3
#    define HOST_LED_MODE_RAINBOW 4
#    define HOST_LED_MODE_GRADIENT 5
#    define HOST_LED_MODE_FRAME 6

// Mitad derecha (esclava) del layout: los LED globales [RIGHT_START .. COUNT-1].
#    define LED_RIGHT_START (RGB_MATRIX_LED_COUNT / 2)
#    define LED_RIGHT_COUNT (RGB_MATRIX_LED_COUNT - LED_RIGHT_START)
#    define LED_FRAME_MAX_CHUNK 9

// Geometria del barrido: los x de g_led_config van de 0 a 224.
#    define SWEEP_MAX_X 224
#    define SWEEP_CORE 8
#    define SWEEP_HALF 20
#    define SWEEP_DEFAULT_PERIOD_MS 3000
#    define RANDOM_DEFAULT_PERIOD_MS 1200
#    define RAINBOW_DEFAULT_PERIOD_MS 5000

static uint8_t  host_led_mode   = HOST_LED_MODE_OFF;
static uint8_t  host_led_r      = 0;
static uint8_t  host_led_g      = 0;
static uint8_t  host_led_b      = 0;
static uint8_t  host_led_r2     = 0;
static uint8_t  host_led_g2     = 0;
static uint8_t  host_led_b2     = 0;
static uint16_t host_led_period = SWEEP_DEFAULT_PERIOD_MS;
static bool     led_sync_dirty  = false;

// Frame arbitrario enviado por el host (RGB por LED).
static uint8_t host_frame_r[RGB_MATRIX_LED_COUNT];
static uint8_t host_frame_g[RGB_MATRIX_LED_COUNT];
static uint8_t host_frame_b[RGB_MATRIX_LED_COUNT];
static bool    frame_sync_dirty = false;
static uint8_t frame_tx_packet[LED_RIGHT_COUNT * 3];

// El esclavo recibe el estado del overlay por RPC y lo aplica en su propio
// rgb_matrix_indicators_user(), así ambos lados muestran el mismo efecto.
void slave_led_sync_handler(uint8_t in_buflen, const void *in_data, uint8_t out_buflen, void *out_data) {
    (void)out_buflen;
    (void)out_data;
    if (in_buflen < 10) return;
    const uint8_t *d = (const uint8_t *)in_data;
    host_led_mode    = d[0];
    host_led_r       = d[1];
    host_led_g       = d[2];
    host_led_b       = d[3];
    host_led_r2      = d[4];
    host_led_g2      = d[5];
    host_led_b2      = d[6];
    host_led_period  = (uint16_t)d[7] | ((uint16_t)d[8] << 8);
}

// El esclavo recibe los colores de su mitad (LEDs RIGHT_START..) por RPC.
void slave_led_frame_handler(uint8_t in_buflen, const void *in_data, uint8_t out_buflen, void *out_data) {
    (void)out_buflen;
    (void)out_data;
    if (in_buflen < LED_RIGHT_COUNT * 3) return;
    const uint8_t *d = (const uint8_t *)in_data;
    for (uint8_t i = 0; i < LED_RIGHT_COUNT; i++) {
        uint8_t idx       = LED_RIGHT_START + i;
        host_frame_r[idx] = d[i * 3];
        host_frame_g[idx] = d[i * 3 + 1];
        host_frame_b[idx] = d[i * 3 + 2];
    }
    host_led_mode = HOST_LED_MODE_FRAME;
}
#endif

void keyboard_pre_init_user(void) {
    gpio_set_pin_output(24);
    gpio_write_pin_high(24);
}

void keyboard_post_init_user(void) {
    // Registrar RPC para sincronización
    transaction_register_rpc(RPC_ID_OLED_SYNC, slave_oled_sync_handler);
#ifdef RGB_MATRIX_ENABLE
    transaction_register_rpc(RPC_ID_LED_SYNC, slave_led_sync_handler);
    transaction_register_rpc(RPC_ID_LED_FRAME_SYNC, slave_led_frame_handler);
#endif
}

// --- RECEPCIÓN RAW HID ---
#ifdef RGB_MATRIX_ENABLE
// Se ejecuta después de cada efecto: pinta el color/efecto pedido por el host
// por encima de la animación activa.
bool rgb_matrix_indicators_user(void) {
    if (host_led_mode == HOST_LED_MODE_OFF) return true;

    // Escalamos por la luminosidad configurada de la matriz: los efectos lo
    // hacen, pero los indicadores crudos pueden superar la corriente segura
    // de USB cuando los tres canales están altos.
    uint8_t  val = rgb_matrix_get_val();
    uint32_t now = timer_read32();

    if (host_led_mode == HOST_LED_MODE_SOLID) {
        rgb_matrix_set_color_all((uint8_t)((uint16_t)host_led_r * val / 255), (uint8_t)((uint16_t)host_led_g * val / 255), (uint8_t)((uint16_t)host_led_b * val / 255));
        return true;
    }

    if (host_led_mode == HOST_LED_MODE_FRAME) {
        // Frame arbitrario por LED enviado desde el host (escalado por brillo).
        for (uint8_t i = 0; i < RGB_MATRIX_LED_COUNT; i++) {
            rgb_matrix_set_color(i, (uint8_t)((uint16_t)host_frame_r[i] * val / 255), (uint8_t)((uint16_t)host_frame_g[i] * val / 255), (uint8_t)((uint16_t)host_frame_b[i] * val / 255));
        }
        return true;
    }

    if (host_led_mode == HOST_LED_MODE_GRADIENT) {
        // Gradiente espacial entre color1 y color2 a lo largo de x (0..224).
        for (uint8_t i = 0; i < RGB_MATRIX_LED_COUNT; i++) {
            uint32_t mix = (uint32_t)g_led_config.point[i].x * 255 / SWEEP_MAX_X;
            if (mix > 255) mix = 255;
            uint8_t r = (uint8_t)((host_led_r * (255 - mix) + host_led_r2 * mix) / 255);
            uint8_t g = (uint8_t)((host_led_g * (255 - mix) + host_led_g2 * mix) / 255);
            uint8_t b = (uint8_t)((host_led_b * (255 - mix) + host_led_b2 * mix) / 255);
            rgb_matrix_set_color(i, (uint8_t)((uint16_t)r * val / 255), (uint8_t)((uint16_t)g * val / 255), (uint8_t)((uint16_t)b * val / 255));
        }
        return true;
    }

    if (host_led_mode == HOST_LED_MODE_RAINBOW) {
        // Arcoíris por x que además rota el matiz con el tiempo.
        uint32_t period = host_led_period ? host_led_period : RAINBOW_DEFAULT_PERIOD_MS;
        uint8_t  shift  = (uint8_t)(((uint64_t)now * 256 / period) & 0xff);
        for (uint8_t i = 0; i < RGB_MATRIX_LED_COUNT; i++) {
            uint8_t hue = (uint8_t)((uint32_t)g_led_config.point[i].x * 256 / (SWEEP_MAX_X + 1) + shift);
            RGB     rgb = hsv_to_rgb((HSV){.h = hue, .s = 255, .v = val});
            rgb_matrix_set_color(i, rgb.r, rgb.g, rgb.b);
        }
        return true;
    }

    if (host_led_mode == HOST_LED_MODE_RANDOM) {
        // Destellos aleatorios: cada LED tiene fase y período propios derivados
        // de un hash de su índice, con pico suave senoidal.
        uint32_t period = host_led_period ? host_led_period : RANDOM_DEFAULT_PERIOD_MS;
        for (uint8_t i = 0; i < RGB_MATRIX_LED_COUNT; i++) {
            uint32_t h      = ((uint32_t)i + 1) * 2654435761u;
            uint32_t per    = period * (3 + ((h >> 16) % 5)) / 5; // 0.6x .. 1.4x
            uint8_t  a      = (uint8_t)(((uint64_t)now * 256 / per) + (h & 0xFF));
            uint8_t  v      = sin8(a);
            v               = scale8(v, v);
            v               = scale8(v, v);
            uint32_t factor = (uint32_t)v * val / 255;
            rgb_matrix_set_color(i, (uint8_t)((uint32_t)host_led_r * factor / 255), (uint8_t)((uint32_t)host_led_g * factor / 255), (uint8_t)((uint32_t)host_led_b * factor / 255));
        }
        return true;
    }

    // Barrido: una columna vertical de luz que recorre de izquierda a derecha
    // todas las x del teclado (0..224) y vuelve a empezar. Ambos lados usan el
    // timer sincronizado de la split y la misma config de LEDs, así la columna
    // cruza las dos mitades de forma continua.
    uint32_t period = host_led_period ? host_led_period : SWEEP_DEFAULT_PERIOD_MS;
    uint32_t phase  = now % period;
    int32_t  center = (int32_t)((uint32_t)(SWEEP_MAX_X + SWEEP_HALF * 2) * phase / period) - SWEEP_HALF;

    for (uint8_t i = 0; i < RGB_MATRIX_LED_COUNT; i++) {
        int32_t dx = (int32_t)g_led_config.point[i].x - center;
        if (dx < 0) dx = -dx;

        uint8_t level = 0;
        if (dx <= SWEEP_CORE) {
            level = 255;
        } else if (dx < SWEEP_HALF) {
            level = (uint8_t)((SWEEP_HALF - dx) * 255 / (SWEEP_HALF - SWEEP_CORE));
        }

        uint32_t factor = (uint32_t)level * val / 255;
        rgb_matrix_set_color(i, (uint8_t)((uint32_t)host_led_r * factor / 255), (uint8_t)((uint32_t)host_led_g * factor / 255), (uint8_t)((uint32_t)host_led_b * factor / 255));
    }
    return true;
}
#endif

static void raw_hid_send_ack(uint8_t cmd, uint8_t status, const uint8_t *payload, uint8_t payload_len) {
    uint8_t ack[32] = {0};
    ack[0]          = cmd;
    ack[1]          = status;
    for (uint8_t i = 0; i < payload_len && (uint8_t)(2 + i) < sizeof(ack); i++) {
        ack[2 + i] = payload[i];
    }
    raw_hid_send(ack, sizeof(ack));
}

void raw_hid_receive(uint8_t *data, uint8_t length) {
    if (length < 2) return;

    uint8_t cmd = data[0];

    switch (cmd) {
        case CMD_LED_ON: {
#ifdef RGB_MATRIX_ENABLE
            if (length < 4) {
                raw_hid_send_ack(cmd, ACK_INVALID_LENGTH, NULL, 0);
                break;
            }
            host_led_r     = data[1];
            host_led_g     = data[2];
            host_led_b     = data[3];
            host_led_mode  = HOST_LED_MODE_SOLID;
            led_sync_dirty = true;
            rgb_matrix_enable_noeeprom();
            uint8_t echo[3] = {host_led_r, host_led_g, host_led_b};
            raw_hid_send_ack(cmd, ACK_OK, echo, sizeof(echo));
#else
            raw_hid_send_ack(cmd, ACK_UNKNOWN_COMMAND, NULL, 0);
#endif
        } break;

        case CMD_LED_OFF: {
#ifdef RGB_MATRIX_ENABLE
            // Quitamos el overlay del host y restauramos la animación RGB normal.
            host_led_mode  = HOST_LED_MODE_OFF;
            led_sync_dirty = true;
            rgb_matrix_enable_noeeprom();
            raw_hid_send_ack(cmd, ACK_OK, NULL, 0);
#else
            raw_hid_send_ack(cmd, ACK_UNKNOWN_COMMAND, NULL, 0);
#endif
        } break;

        case CMD_LED_SWEEP: {
#ifdef RGB_MATRIX_ENABLE
            if (length < 6) {
                raw_hid_send_ack(cmd, ACK_INVALID_LENGTH, NULL, 0);
                break;
            }
            host_led_r      = data[1];
            host_led_g      = data[2];
            host_led_b      = data[3];
            uint16_t period = (uint16_t)data[4] | ((uint16_t)data[5] << 8);
            if (period < 200) period = 200;
            host_led_period = period;
            host_led_mode   = HOST_LED_MODE_SWEEP;
            led_sync_dirty  = true;
            rgb_matrix_enable_noeeprom();
            raw_hid_send_ack(cmd, ACK_OK, NULL, 0);
#else
            raw_hid_send_ack(cmd, ACK_UNKNOWN_COMMAND, NULL, 0);
#endif
        } break;

        case CMD_LED_EFFECT: {
#ifdef RGB_MATRIX_ENABLE
            if (length < 10) {
                raw_hid_send_ack(cmd, ACK_INVALID_LENGTH, NULL, 0);
                break;
            }
            uint8_t mode = data[1];
            if (mode < HOST_LED_MODE_RANDOM || mode > HOST_LED_MODE_GRADIENT) {
                raw_hid_send_ack(cmd, ACK_INVALID_MODE, NULL, 0);
                break;
            }
            host_led_r      = data[2];
            host_led_g      = data[3];
            host_led_b      = data[4];
            host_led_r2     = data[5];
            host_led_g2     = data[6];
            host_led_b2     = data[7];
            uint16_t period = (uint16_t)data[8] | ((uint16_t)data[9] << 8);
            if (period != 0 && period < 100) period = 100;
            host_led_period = period;
            host_led_mode   = mode;
            led_sync_dirty  = true;
            rgb_matrix_enable_noeeprom();
            raw_hid_send_ack(cmd, ACK_OK, NULL, 0);
#else
            raw_hid_send_ack(cmd, ACK_UNKNOWN_COMMAND, NULL, 0);
#endif
        } break;

        case CMD_LED_FRAME: {
#ifdef RGB_MATRIX_ENABLE
            if (length < 4) {
                raw_hid_send_ack(cmd, ACK_INVALID_LENGTH, NULL, 0);
                break;
            }
            uint8_t start  = data[1];
            uint8_t count  = data[2] & 0x7f;
            bool    commit = (data[2] & 0x80) != 0;
            if (count == 0 || count > LED_FRAME_MAX_CHUNK || length < (uint16_t)(3 + count * 3)) {
                raw_hid_send_ack(cmd, ACK_INVALID_LENGTH, NULL, 0);
                break;
            }
            if ((uint16_t)start + count > RGB_MATRIX_LED_COUNT) {
                raw_hid_send_ack(cmd, ACK_INVALID_INDEX, NULL, 0);
                break;
            }
            for (uint8_t i = 0; i < count; i++) {
                uint8_t idx       = start + i;
                host_frame_r[idx] = data[3 + i * 3];
                host_frame_g[idx] = data[4 + i * 3];
                host_frame_b[idx] = data[5 + i * 3];
            }
            host_led_mode = HOST_LED_MODE_FRAME;
            if (commit) frame_sync_dirty = true;
            rgb_matrix_enable_noeeprom();
            uint8_t detail[2] = {start, count};
            raw_hid_send_ack(cmd, ACK_OK, detail, sizeof(detail));
#else
            raw_hid_send_ack(cmd, ACK_UNKNOWN_COMMAND, NULL, 0);
#endif
        } break;

        case CMD_OLED_TEXT: {
            if (length < 3) {
                raw_hid_send_ack(cmd, ACK_INVALID_LENGTH, NULL, 0);
                break;
            }
            uint8_t line_index = data[1];
            if (line_index >= OLED_USER_LINES) {
                raw_hid_send_ack(cmd, ACK_INVALID_LINE, NULL, 0);
                break;
            }

            // Forzamos terminación nula en el último byte del reporte USB
            data[length - 1] = '\0';

            size_t text_len = strnlen((const char *)&data[2], (size_t)(length - 2));
            if (text_len > OLED_MAX_TEXT) text_len = OLED_MAX_TEXT;

            memcpy(oled_lines[line_index], &data[2], text_len);
            oled_lines[line_index][text_len] = '\0';

            // Marcamos la línea como "Sucia" (Dirty). La sincronización
            // al esclavo se hace en housekeeping_task_user.
            dirty_lines[line_index] = true;

            uint8_t detail[2] = {line_index, (uint8_t)text_len};
            raw_hid_send_ack(cmd, ACK_OK, detail, sizeof(detail));
        } break;

        case CMD_STATUS: {
            uint8_t info[7] = {0};
            info[0]         = PROTOCOL_VERSION;
#ifdef RGB_MATRIX_ENABLE
            info[1] = rgb_matrix_is_enabled();
            info[3] = host_led_mode != HOST_LED_MODE_OFF;
            info[6] = host_led_mode;
#else
            info[1] = 0;
            info[3] = 0;
#endif
            info[2] = (uint8_t)get_highest_layer(layer_state | default_layer_state);
            info[4] = OLED_USER_LINES;
            info[5] = OLED_MAX_TEXT;
            raw_hid_send_ack(cmd, ACK_OK, info, sizeof(info));
        } break;

        default:
            raw_hid_send_ack(cmd, ACK_UNKNOWN_COMMAND, NULL, 0);
            break;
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
#ifdef RGB_MATRIX_ENABLE
        // Sincronizamos el overlay LED al lado esclavo (ambas mitades).
        if (led_sync_dirty) {
            uint8_t led_packet[10] = {host_led_mode, host_led_r, host_led_g, host_led_b, host_led_r2, host_led_g2, host_led_b2, (uint8_t)(host_led_period & 0xff), (uint8_t)(host_led_period >> 8), 0};
            if (transaction_rpc_send(RPC_ID_LED_SYNC, sizeof(led_packet), led_packet)) {
                led_sync_dirty = false;
            }
        }
        // Sincronizamos al esclavo solo su mitad del frame arbitrario.
        if (frame_sync_dirty && host_led_mode == HOST_LED_MODE_FRAME) {
            for (uint8_t i = 0; i < LED_RIGHT_COUNT; i++) {
                uint8_t idx                = LED_RIGHT_START + i;
                frame_tx_packet[i * 3]     = host_frame_r[idx];
                frame_tx_packet[i * 3 + 1] = host_frame_g[idx];
                frame_tx_packet[i * 3 + 2] = host_frame_b[idx];
            }
            if (transaction_rpc_send(RPC_ID_LED_FRAME_SYNC, sizeof(frame_tx_packet), frame_tx_packet)) {
                frame_sync_dirty = false;
            }
        }
#endif
        // Solo intentamos sincronizar si la pantalla está ENCENDIDA.
        // Esto evita despertar al esclavo innecesariamente (parpadeos).
        if (is_oled_on()) {
            // Recorremos las líneas de usuario para ver si alguna necesita actualizarse
            for (int i = 0; i < OLED_USER_LINES; i++) {
                if (dirty_lines[i]) {
                    // Preparamos paquete: [Indice] + [Texto + nulo]
                    uint8_t sync_buffer[OLED_LINE_LENGTH + 1];
                    sync_buffer[0] = i;

                    size_t text_len = strlen(oled_lines[i]);
                    memcpy(&sync_buffer[1], oled_lines[i], text_len + 1);

                    // Calculamos tamaño real para no enviar bytes basura
                    uint8_t packet_size = text_len + 2; // +1 indice +1 nulo

                    // Solo marcamos la línea como limpia si el envío fue aceptado;
                    // si la cola RPC está llena, se reintenta en el próximo ciclo.
                    if (transaction_rpc_send(RPC_ID_OLED_SYNC, packet_size, sync_buffer)) {
                        dirty_lines[i] = false;
                    }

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
