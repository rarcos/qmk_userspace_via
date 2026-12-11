// Copyright 2026 Ricardo Arcos
// SPDX-License-Identifier: GPL-2.0-or-later

/* The GMK68's VIA handlers: a keyboard value for the lighting, the key
 * scanner's, Bluetooth and power counters and the bootloader command. */

#include QMK_KEYBOARD_H
#include "via.h"
#include "raw_hid.h"
#include "gmk68_keyscan.h"
#ifdef GMK68_BLE_ENABLE
#    include "gmk68_ble.h"
#endif
#ifdef GMK68_WIRELESS_ENABLE
#    include "gmk68_power.h"
#endif
#include <string.h>

/* VIA custom channel 0: the GMK68's own values.
 *   id 1     saturation alone, for the rainbow effects: they replace the hue
 *            but keep the saturation, which VIA's colour picker sets only
 *            together with a hue. The VIA definition's lighting menu shows it.
 *   id 2-6   key scanner counters, read-only, 4 bytes big-endian each:
 *            cycles, entries, overflows, timeouts, most keys in one cycle.
 *   id 7     Bluetooth counters (builds with GMK68_BLUETOOTH), read-only: the
 *            first value byte picks the counter (gmk68_ble.h), the next 4
 *            bytes return it, big-endian.
 *   id 8     power counters (wireless builds): battery, power saving and the
 *            BLE host thread (gmk68_power.h), the same way as id 7. */
enum gmk68_via_value {
    id_gmk68_saturation      = 1,
    id_gmk68_keyscan_cycles  = 2,
    id_gmk68_keyscan_entries = 3,
    id_gmk68_keyscan_overflows,
    id_gmk68_keyscan_timeouts,
    id_gmk68_keyscan_max_entries,
    id_gmk68_ble_stat,
    id_gmk68_power_stat,
};

#if defined(GMK68_KEYSCAN) || defined(GMK68_BLE_ENABLE) || defined(GMK68_WIRELESS_ENABLE)
static void put_u32(uint8_t *out, uint32_t v) {
    out[0] = (uint8_t)(v >> 24);
    out[1] = (uint8_t)(v >> 16);
    out[2] = (uint8_t)(v >> 8);
    out[3] = (uint8_t)v;
}
#endif

void via_custom_value_command_kb(uint8_t *data, uint8_t length) {
    /* data = [ command_id, channel_id, value_id, value_data ] */
    uint8_t *command_id = &data[0];
    uint8_t *channel_id = &data[1];
    uint8_t *value_id   = &data[2];
    uint8_t *value      = &data[3];

    if (*channel_id != id_custom_channel) {
        *command_id = id_unhandled;
        return;
    }
    /* The VIA app saves a whole channel: "save" carries no value id. */
    if (*command_id == id_custom_save) {
#ifdef RGB_MATRIX_ENABLE
        eeconfig_force_flush_rgb_matrix();
#endif
        return;
    }
#ifdef GMK68_KEYSCAN
    if (*command_id == id_custom_get_value && *value_id >= id_gmk68_keyscan_cycles && *value_id <= id_gmk68_keyscan_max_entries) {
        const gmk68_keyscan_stats_t *st = &gmk68_keyscan_stats;
        const uint32_t               v[] = {st->cycles, st->entries, st->overflows, st->timeouts, st->max_entries};
        put_u32(value, v[*value_id - id_gmk68_keyscan_cycles]);
        return;
    }
#endif
#ifdef GMK68_BLE_ENABLE
    if (*command_id == id_custom_get_value && *value_id == id_gmk68_ble_stat) {
        put_u32(&value[1], gmk68_ble_stat(value[0]));
        return;
    }
#endif
#ifdef GMK68_WIRELESS_ENABLE
    if (*command_id == id_custom_get_value && *value_id == id_gmk68_power_stat) {
        put_u32(&value[1], gmk68_power_stat(value[0]));
        return;
    }
#endif
#ifdef RGB_MATRIX_ENABLE
    if (*value_id == id_gmk68_saturation) {
        switch (*command_id) {
            case id_custom_set_value:
                rgb_matrix_sethsv_noeeprom(rgb_matrix_get_hue(), value[0], rgb_matrix_get_val());
                return;
            case id_custom_get_value:
                value[0] = rgb_matrix_get_sat();
                return;
            default:
                break;
        }
    }
#endif
    *command_id = id_unhandled;
}

/* Bootloader from the host: VIA's id_bootloader_jump (0x0B), which QMK no
 * longer handles, followed by "GMK68BOOT" so nothing sends it by accident.
 * It is the way back to the bootloader when the keys can't be read (a
 * broken matrix leaves neither QK_BOOT nor bootmagic). The keyboard answers,
 * then leaves USB and jumps. gmk68flash's via_test.py sends it. */
#define GMK68_VIA_BOOT_MAGIC "GMK68BOOT"
bool via_command_kb(uint8_t *data, uint8_t length) {
    if (data[0] != id_bootloader_jump || length < 1U + sizeof(GMK68_VIA_BOOT_MAGIC) - 1U || memcmp(&data[1], GMK68_VIA_BOOT_MAGIC, sizeof(GMK68_VIA_BOOT_MAGIC) - 1U) != 0) {
        return false;
    }
    raw_hid_send(data, length);
    wait_ms(10);
    reset_keyboard();
    return true;
}
