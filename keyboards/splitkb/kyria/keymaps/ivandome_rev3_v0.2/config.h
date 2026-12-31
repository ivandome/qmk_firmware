/* Copyright 2022 Thomas Baart <thomas@splitkb.com>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#pragma once

#ifdef RGBLIGHT_ENABLE
#    define RGBLIGHT_EFFECT_BREATHING
#    define RGBLIGHT_EFFECT_RAINBOW_MOOD
#    define RGBLIGHT_EFFECT_RAINBOW_SWIRL
#    define RGBLIGHT_EFFECT_SNAKE
#    define RGBLIGHT_EFFECT_KNIGHT
#    define RGBLIGHT_EFFECT_CHRISTMAS
#    define RGBLIGHT_EFFECT_STATIC_GRADIENT
#    define RGBLIGHT_EFFECT_RGB_TEST
#    define RGBLIGHT_EFFECT_ALTERNATING
#    define RGBLIGHT_EFFECT_TWINKLE
#    define RGBLIGHT_HUE_STEP 8
#    define RGBLIGHT_SAT_STEP 8
#    define RGBLIGHT_VAL_STEP 8
#    ifndef RGBLIGHT_LIMIT_VAL
#        define RGBLIGHT_LIMIT_VAL 150
#    endif
#endif

#ifdef RGB_MATRIX_ENABLE
#    define RGB_MATRIX_KEYPRESSES // Habilita la detección de pulsaciones
#    define ENABLE_RGB_MATRIX_SOLID_REACTIVE_SIMPLE
#    define ENABLE_RGB_MATRIX_SOLID_REACTIVE
#    define ENABLE_RGB_MATRIX_SOLID_REACTIVE_SPLASH
#    define ENABLE_RGB_MATRIX_SOLID_REACTIVE_MULTIWIDE
#    define ENABLE_RGB_MATRIX_CYCLE_ALL
#    define ENABLE_RGB_MATRIX_CYCLE_LEFT_RIGHT
#    define ENABLE_RGB_MATRIX_BREATHING
#    define ENABLE_RGB_MATRIX_RAINBOW_MOVING_CHEVRON
#endif

// Use the microcontroller LED for Caps Lock
#define LED_CAPS_LOCK_PIN 24
#define LED_PIN_ON_STATE 0

// Fix for issue slave side hangs up at cold.
// #define SPLIT_WATCHDOG_ENABLE // Desactivado para depurar bootloop en esclavo

// Habilitar IDs de transacción de usuario
// RPC_ID_OLED_SYNC: texto del OLED maestro -> esclavo
// RPC_ID_LED_SYNC: overlay LED del host maestro -> esclavo
// RPC_ID_LED_FRAME_SYNC: frame arbitrario del host (mitad esclava)
#define SPLIT_TRANSACTION_IDS_USER RPC_ID_OLED_SYNC, RPC_ID_LED_SYNC, RPC_ID_LED_FRAME_SYNC

// Buffer RPC para poder enviar el frame LED de la mitad esclava (31 LEDs x 3 bytes)
#define RPC_M2S_BUFFER_SIZE 128

// #define OLED_TIMEOUT 300000 // Oled timeout in ms (0 to disable)
#define OLED_TIMEOUT 600000 // 10 min

#define OLED_DISPLAY_128X64
#define SPLIT_OLED_ENABLE

// Intervalo de actualización del OLED en ms (evita saturación y lag)
#define OLED_UPDATE_INTERVAL 100
