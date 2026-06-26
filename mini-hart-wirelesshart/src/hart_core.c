/**
 * @file hart_core.c
 * @brief HART Protocol Core Implementation - L1, L2
 *
 * Implements core HART protocol functions:
 *   - Frame initialization and addressing
 *   - Longitudinal parity checksum
 *   - 4-20 mA loop current conversion
 *   - Device variable management
 *
 * References:
 *   - HCF_SPEC-13, HART Communication Foundation
 *   - IEC 61158 Type 20
 */

#include "hart_core.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

/* ============================================================
 * L2: Frame Initialization
 * ============================================================ */

void hart_frame_init(hart_frame_t *frame) {
    if (!frame) return;
    memset(frame, 0, sizeof(hart_frame_t));
    frame->preamble_count = HART_PREAMBLE_DEFAULT;
    frame->delimiter = HART_DELIM_MASTER;
    frame->address_len = 1;
    frame->command = 0;
    frame->byte_count = 0;
    frame->data_len = 0;
    frame->checksum = 0;
    frame->response_code[0] = 0;
    frame->response_code[1] = 0;
}

void hart_frame_set_short_addr(hart_frame_t *frame, uint8_t poll_addr, bool primary_master) {
    if (!frame) return;
    if (poll_addr > 15) return;

    frame->address_len = 1;
    /* Short frame address byte: bits 0-3 = poll address,
     * bit 5 = primary/secondary master flag, bit 7 = frame type */
    frame->address[0] = (poll_addr & 0x0F);
    if (!primary_master) {
        frame->address[0] |= 0x20;  /* Set secondary master bit */
    }
    /* Set delimiter to match address type and direction */
    frame->delimiter = primary_master ? HART_DELIM_MASTER : HART_DELIM_SLAVE;
}

void hart_frame_set_long_addr(hart_frame_t *frame, const hart_unique_id_t *uid) {
    if (!frame || !uid) return;

    frame->address_len = 5;
    /* Long address: 5 bytes
     * Byte 0: low byte of device ID (bit 7 = 1 for long frame)
     * Byte 1: high byte of device ID (bits 6-0)
     * Byte 2: device ID bits 15-8
     * Byte 3: device ID bits 23-16
     * Byte 4: manufacturer ID (bits 5-0)
     */
    uint32_t dev_id = uid->device_id & 0x00FFFFFF;
    frame->address[0] = (uint8_t)(dev_id & 0x7F) | 0x80;  /* Set bit 7 for long frame */
    frame->address[1] = (uint8_t)((dev_id >> 7) & 0x7F);
    frame->address[2] = (uint8_t)((dev_id >> 14) & 0x7F);
    frame->address[3] = (uint8_t)((dev_id >> 21) & 0x7F);
    frame->address[4] = uid->manufacturer_id & 0x3F;

    /* Long frame delimiter: bit 7 = 1 for long address */
    frame->delimiter = HART_DELIM_MASTER_L;
}

/* ============================================================
 * L2: Checksum (Longitudinal Parity)
 * ============================================================ */

uint8_t hart_compute_checksum(const hart_frame_t *frame) {
    if (!frame) return 0;

    uint8_t checksum = 0;
    uint32_t i;

    /* XOR starting from delimiter byte */
    checksum ^= frame->delimiter;

    /* XOR all address bytes */
    for (i = 0; i < frame->address_len; i++) {
        checksum ^= frame->address[i];
    }

    /* XOR command byte */
    checksum ^= frame->command;

    /* XOR byte count */
    checksum ^= frame->byte_count;

    /* XOR data bytes */
    for (i = 0; i < frame->data_len; i++) {
        checksum ^= frame->data[i];
    }

    /* In response frames, also XOR status bytes */
    if (frame->response_code[0] != 0 || frame->response_code[1] != 0) {
        checksum ^= frame->response_code[0];
        checksum ^= frame->response_code[1];
    }

    return checksum;
}

bool hart_verify_checksum(const hart_frame_t *frame) {
    if (!frame) return false;
    uint8_t computed = hart_compute_checksum(frame);
    return computed == frame->checksum;
}

/* ============================================================
 * L2: 4-20 mA Loop Current Conversion
 * ============================================================ */

double hart_loop_current_to_eng(double current_ma, double lrv, double urv) {
    /* Handle edge case: range is zero (division by zero) */
    if (fabs(urv - lrv) < 1e-12) {
        return lrv;
    }
    /* Linear interpolation: PV = LRV + (URV-LRV)*(I-4)/16 */
    double fraction = (current_ma - 4.0) / 16.0;
    return lrv + (urv - lrv) * fraction;
}

double hart_eng_to_loop_current(double eng_value, double lrv, double urv) {
    /* Handle edge case: range is zero */
    if (fabs(urv - lrv) < 1e-12) {
        return 4.0;
    }
    /* Inverse linear interpolation: I = 4 + 16*(PV-LRV)/(URV-LRV) */
    double fraction = (eng_value - lrv) / (urv - lrv);
    double current = 4.0 + 16.0 * fraction;

    /* Clamp to valid 4-20 mA range with 10% margin for fault detection */
    if (current < 3.6) current = 3.6;
    if (current > 21.0) current = 21.0;
    return current;
}

/* ============================================================
 * L2: Device Management
 * ============================================================ */

void hart_device_init(hart_device_t *dev, uint8_t num_vars) {
    if (!dev) return;

    memset(dev, 0, sizeof(hart_device_t));
    dev->num_device_vars = (num_vars <= 254) ? num_vars : 255;
    dev->num_preambles = HART_PREAMBLE_DEFAULT;
    dev->rev_level = 7;  /* HART 7 revision */
    dev->short_addr.poll_address = 0;  /* Point-to-point mode */
    dev->short_addr.master_type = 0;   /* Primary master */

    /* Initialize all device variables to NaN (not-a-number = unconfigured) */
    uint32_t i;
    for (i = 0; i < dev->num_device_vars; i++) {
        dev->device_vars[i].variable_code = (uint8_t)i;
        dev->device_vars[i].variable_class = HART_VAR_PRIMARY;
        dev->device_vars[i].unit_code = 0;
        dev->device_vars[i].value = NAN;
        dev->device_vars[i].data_quality = 0;
        dev->device_vars[i].limit_status = 0;
    }

    /* Set default tag, descriptor, message to spaces */
    memset(dev->tag, ' ', sizeof(dev->tag));
    memset(dev->descriptor, ' ', sizeof(dev->descriptor));
    memset(dev->message, ' ', sizeof(dev->message));
    memset(dev->manufacturer_name, ' ', sizeof(dev->manufacturer_name));
    memset(dev->device_type_name, ' ', sizeof(dev->device_type_name));
}

void hart_device_set_variable(hart_device_t *dev, uint8_t variable_code, double value) {
    if (!dev || variable_code >= dev->num_device_vars) return;

    dev->device_vars[variable_code].value = value;
    dev->device_vars[variable_code].data_quality = 0xC0;  /* Good quality */
}

const hart_device_variable_t *hart_device_get_variable(const hart_device_t *dev, uint8_t variable_code) {
    if (!dev || variable_code >= dev->num_device_vars) return NULL;
    return &dev->device_vars[variable_code];
}

int hart_device_status_string(const hart_device_status_t *status, char *buf, size_t bufsz) {
    if (!status || !buf || bufsz == 0) return 0;

    const char *malfunction_str = status->malfunction ? "MALFUNCTION " : "";
    const char *config_str = status->config_changed ? "CONFIG_CHANGED " : "";
    const char *cold_str = status->cold_start ? "COLD_START " : "";
    const char *saturated_str = status->analog_saturated ? "SATURATED " : "";
    const char *alarm_str = status->variable_alarm ? "ALARM " : "";

    return snprintf(buf, bufsz, "HART Status: RC=0x%02X Device=0x%02X %s%s%s%s%s",
                    status->response_code, status->field_device_status,
                    malfunction_str, config_str, cold_str, saturated_str, alarm_str);
}
