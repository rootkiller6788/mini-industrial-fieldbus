/**
 * @file hart_core.h
 * @brief HART Protocol Core Definitions (L1, L2)
 *
 * HART (Highway Addressable Remote Transducer) is a hybrid analog+digital
 * industrial field communication protocol that superimposes digital Frequency
 * Shift Keying (FSK) signals on top of a standard 4-20 mA analog current loop.
 *
 * Physical Layer:
 *   - Analog: 4-20 mA current loop (primary process variable)
 *   - Digital: Bell 202 FSK, 1200 Hz = mark ("1"), 2200 Hz = space ("0")
 *   - Amplitude: 0.5 mA peak-to-peak (does not disturb analog signal)
 *   - Bit rate: 1200 bps
 *
 * Data Link Layer:
 *   - Character-oriented framing with preamble, delimiter, address, command,
 *     byte count, data, and checksum
 *   - Master-slave protocol (analogous to poll/response)
 *   - Up to 15 slave devices in multidrop
 *
 * Reference Standards:
 *   - IEC 61158 Type 20 (HART)
 *   - IEC 62591 (WirelessHART)
 *   - HART Communication Foundation HCF_SPEC-13
 *
 * @see Oppenheim & Willsky, Signals and Systems (1997) Sec 9.7 FSK Demod
 * @see Proakis & Salehi, Digital Communications (2008) Ch 5 Digital Signaling
 */

#ifndef HART_CORE_H
#define HART_CORE_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* ============================================================
 * L1: Core Definitions -- Protocol Constants
 * ============================================================ */

#define HART_MAX_MSG_LEN       255
#define HART_PREAMBLE_MIN       5
#define HART_PREAMBLE_DEFAULT  10
#define HART_MAX_DATA_LEN       25

#define HART_FSK_MARK_HZ       1200
#define HART_FSK_SPACE_HZ      2200
#define HART_FSK_BAUD_RATE     1200
#define HART_FSK_AMPLITUDE_MA  0.5
#define HART_FSK_BIT_PERIOD_US 833

#define HART_MULTIDROP_CURRENT_MA 4.0

#define HART_DELIM_MASTER    0x02
#define HART_DELIM_SLAVE     0x06
#define HART_DELIM_MASTER_L  0x82
#define HART_DELIM_SLAVE_L   0x86
#define HART_DELIM_BURST     0x01

#define HART_VAR_PRIMARY      0x00
#define HART_VAR_SECONDARY    0x01
#define HART_VAR_TERTIARY     0x02
#define HART_VAR_QUATERNARY   0x03

#define HART_CMD_UNIVERSAL    0x00
#define HART_CMD_COMMON_PRACT 0x20
#define HART_CMD_DEVICE_SPEC  0x80

#define HART_CMD_READ_UNIQUE_ID     0
#define HART_CMD_READ_PV            1
#define HART_CMD_READ_LOOP_CURRENT  2
#define HART_CMD_READ_DYNAMIC_VARS  3
#define HART_CMD_SET_PV_ZERO        42
#define HART_CMD_WRITE_LOOP_MODE    14
#define HART_CMD_READ_MESSAGE       12
#define HART_CMD_WRITE_MESSAGE      17
#define HART_CMD_READ_TAG           13
#define HART_CMD_WRITE_TAG          18

#define HART_RC_SUCCESS             0x00
#define HART_RC_INVALID_CMD         0x40
#define HART_RC_PASSED_PARAM_TOO_LG 0x41
#define HART_RC_PASSED_PARAM_TOO_SM 0x42
#define HART_RC_WRITE_PROTECT       0x46
#define HART_RC_CMD_NOT_IMPL        0x64
#define HART_RC_NO_DEVICE_VARIABLE  0x47

#define HART_STATUS_MALFUNCTION       0x80
#define HART_STATUS_CONFIG_CHANGED    0x40
#define HART_STATUS_COLD_START        0x20
#define HART_STATUS_MORE_STATUS_AVAIL 0x10
#define HART_STATUS_ANALOG_SATURATED  0x04
#define HART_STATUS_VARIABLE_ALARM    0x02

#define HART_BURST_OFF           0
#define HART_BURST_CONTINUOUS    1
#define HART_BURST_WINDOW        2
#define HART_BURST_RISING        3
#define HART_BURST_FALLING       4
#define HART_BURST_ON_CHANGE     5

/* ============================================================
 * L1: Core Data Structures
 * ============================================================ */

typedef struct {
    uint8_t poll_address  : 4;
    uint8_t master_type   : 1;
    uint8_t reserved      : 3;
} hart_short_addr_t;

typedef struct {
    uint8_t  manufacturer_id;
    uint8_t  device_type_code;
    uint8_t  preambles_required;
    uint8_t  rev_universal_cmd;
    uint8_t  rev_transmitter_spec;
    uint8_t  rev_software;
    uint8_t  rev_hardware;
    uint8_t  flags;
    uint32_t device_id;
} hart_unique_id_t;

typedef struct {
    uint8_t  preamble_count;
    uint8_t  delimiter;
    uint8_t  address[HART_MAX_MSG_LEN];
    uint8_t  address_len;
    uint8_t  command;
    uint8_t  byte_count;
    uint8_t  data[HART_MAX_DATA_LEN];
    uint8_t  data_len;
    uint8_t  checksum;
    uint8_t  response_code[2];
} hart_frame_t;

typedef struct {
    uint8_t  variable_code;
    uint8_t  variable_class;
    uint8_t  unit_code;
    double   value;
    uint8_t  data_quality;
    uint8_t  limit_status;
} hart_device_variable_t;

typedef struct {
    hart_unique_id_t   unique_id;
    hart_short_addr_t  short_addr;
    uint8_t            manufacturer_name[32];
    uint8_t            device_type_name[32];
    uint8_t            tag[8];
    uint8_t            descriptor[16];
    uint8_t            message[32];
    uint8_t            write_protect;
    uint8_t            private_label;
    uint8_t            num_device_vars;
    uint8_t            num_preambles;
    uint8_t            rev_level;
    hart_device_variable_t device_vars[256];
} hart_device_t;

typedef struct {
    uint8_t   command_number;
    uint8_t   category;
    uint8_t   request_data_len;
    uint8_t   response_data_len;
    char      description[64];
} hart_command_descriptor_t;

typedef struct {
    double   mark_freq_hz;
    double   space_freq_hz;
    double   baud_rate;
    double   sample_rate_hz;
    double   amplitude;
    uint32_t samples_per_bit;
} hart_fsk_params_t;

typedef struct {
    uint8_t  response_code;
    uint8_t  field_device_status;
    bool     malfunction;
    bool     config_changed;
    bool     cold_start;
    bool     more_status_avail;
    bool     analog_saturated;
    bool     variable_alarm;
    uint8_t  extended_status[5];
} hart_device_status_t;

typedef struct {
    double   loop_current_ma;
    double   pv_engineering;
    double   lower_range_value;
    double   upper_range_value;
    bool     fault_detected;
} hart_loop_current_t;

/* ============================================================
 * L2: Core Concept Operations
 * ============================================================ */

void hart_frame_init(hart_frame_t *frame);
void hart_frame_set_short_addr(hart_frame_t *frame, uint8_t poll_addr, bool primary_master);
void hart_frame_set_long_addr(hart_frame_t *frame, const hart_unique_id_t *uid);
uint8_t hart_compute_checksum(const hart_frame_t *frame);
bool hart_verify_checksum(const hart_frame_t *frame);
double hart_loop_current_to_eng(double current_ma, double lrv, double urv);
double hart_eng_to_loop_current(double eng_value, double lrv, double urv);
void hart_device_init(hart_device_t *dev, uint8_t num_vars);
void hart_device_set_variable(hart_device_t *dev, uint8_t variable_code, double value);
const hart_device_variable_t *hart_device_get_variable(const hart_device_t *dev, uint8_t variable_code);
int hart_device_status_string(const hart_device_status_t *status, char *buf, size_t bufsz);

#endif /* HART_CORE_H */
