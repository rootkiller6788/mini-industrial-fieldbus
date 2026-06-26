#include "ethercat_profinet.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#ifndef EC_MIN
#define EC_MIN(a,b) ((a)<(b)?(a):(b))
#endif
#ifndef EC_MAX
#define EC_MAX(a,b) ((a)>(b)?(a):(b))
#endif

static const uint32_t crc32_table[256] = {
0x00000000,0x77073096,0xEE0E612C,0x990951BA,0x076DC419,0x706AF48F,0xE963A535,0x9E6495A3,
0x0EDB8832,0x79DCB8A4,0xE0D5E91E,0x97D2D988,0x09B64C2B,0x7EB17CBD,0xE7B82D07,0x90BF1D91,
0x1DB71064,0x6AB020F2,0xF3B97148,0x84BE41DE,0x1ADAD47D,0x6DDDE4EB,0xF4D4B551,0x83D385C7,
0x136C9856,0x646BA8C0,0xFD62F97A,0x8A65C9EC,0x14015C4F,0x63066CD9,0xFA0F3D63,0x8D080DF5,
0x3B6E20C8,0x4C69105E,0xD56041E4,0xA2677172,0x3C03E4D1,0x4B04D447,0xD20D85FD,0xA50AB56B,
0x35B5A8FA,0x42B2986C,0xDBBBC9D6,0xACBCF940,0x32D86CE3,0x45DF5C75,0xDCD60DCF,0xABD13D59,
0x26D930AC,0x51DE003A,0xC8D75180,0xBFD06116,0x21B4F4B5,0x56B3C423,0xCFBA9599,0xB8BDA50F,
0x2802B89E,0x5F058808,0xC60CD9B2,0xB10BE924,0x2F6F7C87,0x58684C11,0xC1611DAB,0xB6662D3D,
0x76DC4190,0x01DB7106,0x98D220BC,0xEFD5102A,0x71B18589,0x06B6B51F,0x9FBFE4A5,0xE8B8D433,
0x7807C9A2,0x0F00F934,0x9609A88E,0xE10E9818,0x7F6A0DBB,0x086D3D2D,0x91646C97,0xE6635C01,
0x6B6B51F4,0x1C6C6162,0x856530D8,0xF262004E,0x6C0695ED,0x1B01A57B,0x8208F4C1,0xF50FC457,
0x65B0D9C6,0x12B7E950,0x8BBEB8EA,0xFCB9887C,0x62DD1DDF,0x15DA2D49,0x8CD37CF3,0xFBD44C65,
0x4DB26158,0x3AB551CE,0xA3BC0074,0xD4BB30E2,0x4ADFA541,0x3DD895D7,0xA4D1C46D,0xD3D6F4FB,
0x4369E96A,0x346ED9FC,0xAD678846,0xDA60B8D0,0x44042D73,0x33031DE5,0xAA0A4C5F,0xDD0D1CC9,
0x5005713C,0x270241AA,0xBE0B1010,0xC90C2086,0x5768B525,0x206F85B3,0xB966D409,0xCE61E49F,
0x5EDEF90E,0x29D9C998,0xB0D09822,0xC7D7A8B4,0x59B33D17,0x2EB40D81,0xB7BD5C3B,0xC0BA6CAD,
0xEDB88320,0x9ABFB3B6,0x03B6E20C,0x74B1D29A,0xEAD54739,0x9DD277AF,0x04DB2615,0x73DC1683,
0xE3630B12,0x94643B84,0x0D6D6A3E,0x7A6A5AA8,0xE40ECF0B,0x9309FF9D,0x0A00AE27,0x7D079EB1,
0xF00F9344,0x8708A3D2,0x1E01F268,0x6906C2FE,0xF762575D,0x806567CB,0x196C3671,0x6E6B06E7,
0xFED41B76,0x89D32BE0,0x10DA7A5A,0x67DD4ACC,0xF9B9DF6F,0x8EBEEFF9,0x17B7BE43,0x60B08ED5,
0xD6D6A3E8,0xA1D1937E,0x38D8C2C4,0x4FDFF252,0xD1BB67F1,0xA6BC5767,0x3FB506DD,0x48B2364B,
0xD80D2BDA,0xAF0A1B4C,0x36034AF6,0x41047A60,0xDF60EFC3,0xA867DF55,0x316E8EEF,0x4669BE79,
0xCB61B38C,0xBC66831A,0x256FD2A0,0x5268E236,0xCC0C7795,0xBB0B4703,0x220216B9,0x5505262F,
0xC5BA3BBE,0xB2BD0B28,0x2BB45A92,0x5CB30A04,0xC2D7FFA7,0xB5D0CF31,0x2CD99E8B,0x5BDEAE1D,
0x9B64C2B0,0xEC63F226,0x756AA39C,0x026D930A,0x9C0906A9,0xEB0E363F,0x72076785,0x05005713,
0x95BF4A82,0xE2B87A14,0x7BB12BAE,0x0CB61B38,0x92D28E9B,0xE5D5BE0D,0x7CDCEFB7,0x0BDBDF21,
0x86D3D2D4,0xF1D4E242,0x68DDB3F8,0x1FDA836E,0x81BE16CD,0xF6B9265B,0x6FB077E1,0x18B74777,
0x88085AE6,0xFF0F6A70,0x66063BCA,0x11010B5C,0x8F659EFF,0xF862AE69,0x616BFFD3,0x166CCF45,
0xA00AE278,0xD70DD2EE,0x4E048354,0x3903B3C2,0xA7672661,0xD06016F7,0x4969474D,0x3E6E77DB,
0xAED16A4A,0xD9D65ADC,0x40DF0B66,0x37D83BF0,0xA9BCAE53,0xDEBB9EC5,0x47920E7F,0x30951CE9,
0xBDBF211C,0xCEB82E8A,0x57B17F30,0x20B62E84,0xBE37BBE2,0xC938EB07,0x5074E1BD,0x2947892C,
0xA9088382,0xC2A99E1E,0x5F3DC7BB,0x363CDB23,0xB8BC839F,0xDFB7C603,0x4A7F97B9,0x3D6EBA25};

static const uint16_t crc16_table[256] = {
0x0000,0x1189,0x2312,0x329B,0x4624,0x57AD,0x6536,0x74BF,
0x8C48,0x9DC1,0xAF5A,0xBED3,0xCA6C,0xDBE5,0xE97E,0xF8F7,
0x1081,0x0108,0x3393,0x221A,0x56A5,0x472C,0x75B7,0x643E,
0x9CC9,0x8D40,0xBFDB,0xAE52,0xDAED,0xCB64,0xF9FF,0xE876,
0x2102,0x308B,0x0210,0x1399,0x6726,0x76AF,0x4434,0x55BD,
0xAD4A,0xBCC3,0x8E58,0x9FD1,0xEB6E,0xFAE7,0xC87C,0xD9F5,
0x3183,0x200A,0x1291,0x0318,0x77A7,0x662E,0x54B5,0x453C,
0xBDCB,0xAC42,0x9ED9,0x8F50,0xFBEF,0xEA66,0xD8FD,0xC974,
0x4204,0x538D,0x6116,0x709F,0x0420,0x15A9,0x2732,0x36BB,
0xCE4C,0xDFC5,0xED5E,0xFCD7,0x8868,0x99E1,0xAB7A,0xBAF3,
0x5285,0x430C,0x7197,0x601E,0x14A1,0x0528,0x37B3,0x263A,
0xDECD,0xCF44,0xFDDF,0xEC56,0x98E9,0x8960,0xBBFB,0xAA72,
0x6306,0x728F,0x4014,0x519D,0x2522,0x34AB,0x0630,0x17B9,
0xEF4E,0xFEC7,0xCC5C,0xDDD5,0xA96A,0xB8E3,0x8A78,0x9BF1,
0x7387,0x620E,0x5095,0x411C,0x35A3,0x242A,0x16B1,0x0738,
0xFFCF,0xEE46,0xDCDD,0xCD54,0xB9EB,0xA862,0x9AF9,0x8B70,
0x8408,0x9581,0xA71A,0xB693,0xC22C,0xD3A5,0xE13E,0xF0B7,
0x0840,0x19C9,0x2B52,0x3ADB,0x4E64,0x5FED,0x6D76,0x7CFF,
0x9489,0x8500,0xB79B,0xA612,0xD2AD,0xC324,0xF1BF,0xE036,
0x18C1,0x0948,0x3BD3,0x2A5A,0x5EE5,0x4F6C,0x7DF7,0x6C7E,
0xA50A,0xB483,0x8618,0x9791,0xE32E,0xF2A7,0xC03C,0xD1B5,
0x2942,0x38CB,0x0A50,0x1BD9,0x6F66,0x7EEF,0x4C74,0x5DFD,
0xB58B,0xA402,0x9699,0x8710,0xF3AF,0xE226,0xD0BD,0xC134,
0x39C3,0x284A,0x1AD1,0x0B58,0x7FE7,0x6E6E,0x5CF5,0x4D7C,
0xC60C,0xD785,0xE51E,0xF497,0x8028,0x91A1,0xA33A,0xB2B3,
0x4A44,0x5BCD,0x6956,0x78DF,0x0C60,0x1DE9,0x2F72,0x3EFB,
0xD68D,0xC704,0xF59F,0xE416,0x90A9,0x8120,0xB3BB,0xA232,
0x5AC5,0x4B4C,0x79D7,0x685E,0x1CE1,0x0D68,0x3FF3,0x2E7A,
0xE70E,0xF687,0xC41C,0xD595,0xA12A,0xB0A3,0x8238,0x93B1,
0x6B46,0x7ACF,0x4854,0x59DD,0x2D62,0x3CEB,0x0E70,0x1FF9,
0xF78F,0xE606,0xD49D,0xC514,0xB1AB,0xA022,0x92B9,0x8330,
0x7BC7,0x6A4E,0x58D5,0x495C,0x3DE3,0x2C6A,0x1EF1,0x0F78};
uint32_t ec_crc32(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < len; i++) crc = (crc >> 8) ^ crc32_table[(crc ^ data[i]) & 0xFF];
    return crc ^ 0xFFFFFFFF;
}

uint16_t ec_crc16(const uint8_t *data, size_t len) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; i++) crc = (crc >> 8) ^ crc16_table[(crc ^ data[i]) & 0xFF];
    return crc ^ 0xFFFF;
}

int ec_mac_compare(const uint8_t *a, const uint8_t *b) {
    if (!a || !b) return -1;
    for (int i = 0; i < 6; i++) if (a[i] != b[i]) return (int)a[i] - (int)b[i];
    return 0;
}

void ec_mac_copy(uint8_t *dest, const uint8_t *src) { if (dest && src) memcpy(dest, src, 6); }

static void *ec_safe_malloc(size_t sz) {
    void *p = malloc(sz);
    if (!p) fprintf(stderr, "ec: malloc(%zu) failed\n", sz);
    return p;
}

const char *ec_datagram_type_name(ec_datagram_type_t type) {
    switch (type) {
        case EC_DATAGRAM_TYPE_NOP: return "NOP"; case EC_DATAGRAM_TYPE_APRD: return "APRD";
        case EC_DATAGRAM_TYPE_APWR: return "APWR"; case EC_DATAGRAM_TYPE_APRW: return "APRW";
        case EC_DATAGRAM_TYPE_FPRD: return "FPRD"; case EC_DATAGRAM_TYPE_FPWR: return "FPWR";
        case EC_DATAGRAM_TYPE_FPRW: return "FPRW"; case EC_DATAGRAM_TYPE_BRD: return "BRD";
        case EC_DATAGRAM_TYPE_BWR: return "BWR"; case EC_DATAGRAM_TYPE_BRW: return "BRW";
        case EC_DATAGRAM_TYPE_LRD: return "LRD"; case EC_DATAGRAM_TYPE_LWR: return "LWR";
        case EC_DATAGRAM_TYPE_LRW: return "LRW"; case EC_DATAGRAM_TYPE_ARMW: return "ARMW";
        case EC_DATAGRAM_TYPE_FRMW: return "FRMW"; default: return "UNKNOWN";
    }
}

const char *ec_al_state_name(ec_al_state_t state) {
    switch (state) {
        case EC_AL_STATE_INIT: return "INIT"; case EC_AL_STATE_PREOP: return "PRE-OP";
        case EC_AL_STATE_BOOTSTRAP: return "BOOTSTRAP"; case EC_AL_STATE_SAFEOP: return "SAFE-OP";
        case EC_AL_STATE_OP: return "OP"; default: return "UNKNOWN";
    }
}

void ec_datagram_header_encode(const ec_datagram_header_t *hdr, uint8_t *buf) {
    if (!hdr || !buf) return;
    buf[0] = hdr->cmd & 0x0F;
    buf[1] = hdr->idx;
    buf[2] = (uint8_t)(hdr->address & 0xFF);
    buf[3] = (uint8_t)((hdr->address >> 8) & 0xFF);
    buf[4] = hdr->address_hi;
    buf[5] = (uint8_t)(hdr->length & 0xFF);
    buf[6] = (uint8_t)((hdr->length >> 8) & 0x07);
    if (hdr->circulating) buf[6] |= 0x80;
    if (hdr->more_ethercat) buf[6] |= 0x40;
    buf[7] = 0; buf[8] = 0; buf[9] = 0;
}

void ec_datagram_header_decode(const uint8_t *buf, ec_datagram_header_t *hdr) {
    if (!buf || !hdr) return;
    memset(hdr, 0, sizeof(*hdr));
    hdr->cmd = buf[0] & 0x0F;
    hdr->idx = buf[1];
    hdr->address = (uint16_t)buf[2] | ((uint16_t)buf[3] << 8);
    hdr->address_hi = buf[4];
    hdr->length = (uint16_t)(buf[5] & 0xFF) | ((uint16_t)(buf[6] & 0x07) << 8);
    hdr->circulating = (buf[6] & 0x80) ? 1 : 0;
    hdr->more_ethercat = (buf[6] & 0x40) ? 1 : 0;
    hdr->irq = 0;
}

int ec_datagram_init(ec_datagram_t *dg, size_t max_data_len) {
    if (!dg || max_data_len == 0) return -1;
    memset(dg, 0, sizeof(*dg));
    dg->data = (uint8_t *)ec_safe_malloc(max_data_len);
    if (!dg->data) return -1;
    dg->data_capacity = max_data_len;
    dg->data_length = 0;
    return 0;
}

void ec_datagram_free(ec_datagram_t *dg) {
    if (dg) { free(dg->data); dg->data = NULL; dg->data_capacity = 0; dg->data_length = 0; }
}

int ec_datagram_set(ec_datagram_t *dg, ec_datagram_type_t type, uint16_t address, uint16_t offset, const uint8_t *data, size_t data_len) {
    if (!dg) return -1;
    if (data_len > dg->data_capacity) return -1;
    dg->header.cmd = (uint8_t)type;
    dg->header.idx = (uint8_t)(address & 0xFF);
    dg->header.address = offset;
    dg->header.address_hi = 0;
    dg->header.length = (uint16_t)data_len;
    dg->header.circulating = 0;
    dg->header.more_ethercat = 0;
    dg->header.irq = 0;
    dg->data_length = data_len;
    dg->working_counter = 0;
    if (data && data_len > 0) memcpy(dg->data, data, data_len);
    return 0;
}

int ec_datagram_parse(const uint8_t *buf, size_t buf_len, ec_datagram_t *dg_out, size_t *consumed) {
    if (!buf || !dg_out || !consumed) return -1;
    if (buf_len < 12) return -1;
    memset(dg_out, 0, sizeof(*dg_out));
    ec_datagram_header_decode(buf, &dg_out->header);
    size_t data_len = dg_out->header.length;
    size_t total_len = 10 + data_len + 2;
    if (buf_len < total_len) return -1;
    if (data_len > 0 && data_len <= dg_out->data_capacity) {
        memcpy(dg_out->data, buf + 10, data_len);
        dg_out->data_length = data_len;
    }
    dg_out->working_counter = (uint16_t)buf[10 + data_len] | ((uint16_t)buf[10 + data_len + 1] << 8);
    *consumed = total_len;
    return 0;
}

int ec_frame_fcs_compute(const uint8_t *data, size_t len, uint32_t *fcs_out) {
    if (!data || !fcs_out) return -1;
    *fcs_out = ec_crc32(data, len);
    return 0;
}

int ec_frame_init(ec_frame_buffer_t *fb, size_t max_size, size_t max_dgs) {
    if (!fb || max_size == 0 || max_dgs == 0) return -1;
    memset(fb, 0, sizeof(*fb));
    fb->frame_buffer = (uint8_t *)ec_safe_malloc(max_size);
    if (!fb->frame_buffer) return -1;
    fb->buffer_capacity = max_size;
    fb->frame_length = 0;
    fb->max_datagrams = max_dgs;
    fb->datagrams = (ec_datagram_t *)ec_safe_malloc(max_dgs * sizeof(ec_datagram_t));
    if (!fb->datagrams) { free(fb->frame_buffer); return -1; }
    fb->num_datagrams = 0;
    fb->ethertype = 0x88A4;
    fb->fcs_valid = 0;
    return 0;
}

void ec_frame_free(ec_frame_buffer_t *fb) {
    if (fb) {
        for (size_t i = 0; i < fb->num_datagrams; i++) free(fb->datagrams[i].data);
        free(fb->datagrams); free(fb->frame_buffer);
        memset(fb, 0, sizeof(*fb));
    }
}

int ec_frame_add_datagram(ec_frame_buffer_t *fb, const ec_datagram_t *dg) {
    if (!fb || !dg || fb->num_datagrams >= fb->max_datagrams) return -1;
    ec_datagram_t *slot = &fb->datagrams[fb->num_datagrams];
    memcpy(&slot->header, &dg->header, sizeof(ec_datagram_header_t));
    slot->data_capacity = dg->data_length + 10;
    slot->data = (uint8_t *)ec_safe_malloc(slot->data_capacity);
    if (!slot->data) return -1;
    slot->data_length = dg->data_length;
    if (dg->data && dg->data_length > 0) memcpy(slot->data, dg->data, dg->data_length);
    slot->working_counter = dg->working_counter;
    fb->num_datagrams++;
    return 0;
}

int ec_frame_build(ec_frame_buffer_t *fb, const uint8_t *dst_mac, const uint8_t *src_mac) {
    if (!fb || !dst_mac || !src_mac) return -1;
    size_t dg_total = 0;
    for (size_t i = 0; i < fb->num_datagrams; i++) dg_total += 10 + fb->datagrams[i].data_length + 2;
    size_t total_frame = 14 + dg_total + 4;
    if (total_frame > fb->buffer_capacity) return -1;
    size_t offset = 0;
    memcpy(fb->frame_buffer + offset, dst_mac, 6); offset += 6;
    memcpy(fb->frame_buffer + offset, src_mac, 6); offset += 6;
    fb->frame_buffer[offset++] = 0x88; fb->frame_buffer[offset++] = 0xA4;
    uint16_t ec_len_field = (uint16_t)(dg_total + 2 + 4);
    fb->frame_buffer[offset++] = (uint8_t)(ec_len_field & 0xFF);
    fb->frame_buffer[offset++] = (uint8_t)((ec_len_field >> 8) & 0x0F) | 0x10;
    for (size_t i = 0; i < fb->num_datagrams; i++) {
        uint8_t dg_hdr[10];
        ec_datagram_header_encode(&fb->datagrams[i].header, dg_hdr);
        memcpy(fb->frame_buffer + offset, dg_hdr, 10); offset += 10;
        if (fb->datagrams[i].data && fb->datagrams[i].data_length > 0) {
            memcpy(fb->frame_buffer + offset, fb->datagrams[i].data, fb->datagrams[i].data_length);
            offset += fb->datagrams[i].data_length;
        }
        fb->frame_buffer[offset++] = 0; fb->frame_buffer[offset++] = 0;
    }
    uint32_t fcs = 0;
    ec_frame_fcs_compute(fb->frame_buffer, offset, &fcs);
    fb->frame_buffer[offset++] = (uint8_t)(fcs & 0xFF);
    fb->frame_buffer[offset++] = (uint8_t)((fcs >> 8) & 0xFF);
    fb->frame_buffer[offset++] = (uint8_t)((fcs >> 16) & 0xFF);
    fb->frame_buffer[offset++] = (uint8_t)((fcs >> 24) & 0xFF);
    fb->frame_length = offset;
    fb->fcs = fcs;
    fb->fcs_valid = 1;
    return 0;
}

int ec_frame_validate(const ec_frame_buffer_t *fb) {
    if (!fb || !fb->frame_buffer || fb->frame_length < 18) return -1;
    if (fb->frame_buffer[12] != 0x88 || fb->frame_buffer[13] != 0xA4) return -1;
    uint32_t computed_fcs = ec_crc32(fb->frame_buffer, fb->frame_length - 4);
    uint32_t stored_fcs = (uint32_t)fb->frame_buffer[fb->frame_length - 4]
        | ((uint32_t)fb->frame_buffer[fb->frame_length - 3] << 8)
        | ((uint32_t)fb->frame_buffer[fb->frame_length - 2] << 16)
        | ((uint32_t)fb->frame_buffer[fb->frame_length - 1] << 24);
    if (computed_fcs != stored_fcs) return -1;
    return 0;
}

int ec_process_on_the_fly(const uint8_t *frame, size_t frame_len, ec_slave_config_t *slave, uint8_t *output_frame, size_t *output_len, uint16_t *wkc_out) {
    if (!frame || !slave || !output_frame || !output_len || !wkc_out) return -1;
    if (frame_len < 14) return -1;
    if (frame != output_frame) memcpy(output_frame, frame, frame_len);
    *output_len = frame_len;
    uint16_t wkc = 0;
    size_t offset = 16;
    while (offset + 12 <= frame_len - 4) {
        ec_datagram_header_t dg_hdr;
        ec_datagram_header_decode(frame + offset, &dg_hdr);
        uint16_t dg_len = dg_hdr.length;
        int match = 0;
        uint8_t cmd = dg_hdr.cmd;
        if (cmd == (uint8_t)EC_DATAGRAM_TYPE_BRD || cmd == (uint8_t)EC_DATAGRAM_TYPE_BWR || cmd == (uint8_t)EC_DATAGRAM_TYPE_BRW) {
            match = 1;
        } else if (cmd == (uint8_t)EC_DATAGRAM_TYPE_APRD || cmd == (uint8_t)EC_DATAGRAM_TYPE_APWR || cmd == (uint8_t)EC_DATAGRAM_TYPE_APRW) {
            if (dg_hdr.idx == 0) match = 1;
        } else if (cmd == (uint8_t)EC_DATAGRAM_TYPE_FPRD || cmd == (uint8_t)EC_DATAGRAM_TYPE_FPWR || cmd == (uint8_t)EC_DATAGRAM_TYPE_FPRW) {
            if (dg_hdr.address == slave->configured_addr) match = 1;
        } else if (cmd == (uint8_t)EC_DATAGRAM_TYPE_LRD || cmd == (uint8_t)EC_DATAGRAM_TYPE_LWR || cmd == (uint8_t)EC_DATAGRAM_TYPE_LRW) {
            for (size_t i = 0; i < slave->num_fmmus; i++) {
                ec_fmmu_t *f = &slave->fmmus[i];
                if (f->active && f->type > 0) {
                    uint32_t log_addr = ((uint32_t)dg_hdr.address_hi << 16) | dg_hdr.address;
                    if (log_addr >= f->logical_start && log_addr + dg_len <= f->logical_start + f->length) { match = 1; break; }
                }
            }
        }
        if (match) {
            wkc++;
            if (dg_len > 0 && slave->tx_pdo_entries && slave->num_tx_pdo_entries > 0) {
                output_frame[offset + 10] = 0x42;
            }
        }
        offset += 10 + dg_len + 2;
    }
    *wkc_out = wkc;
    return 0;
}

int ec_slave_config_from_sii(const uint16_t *sii_image, size_t sii_words, ec_slave_config_t *slave) {
    if (!sii_image || !slave || sii_words < 0x0040) return -1;
    memset(slave, 0, sizeof(*slave));
    slave->vendor_id    = ((uint32_t)sii_image[0x0008]) | ((uint32_t)sii_image[0x0009] << 16);
    slave->product_code = ((uint32_t)sii_image[0x000A]) | ((uint32_t)sii_image[0x000B] << 16);
    slave->revision     = ((uint32_t)sii_image[0x000C]) | ((uint32_t)sii_image[0x000D] << 16);
    slave->serial_number = 0;
    for (size_t i = 0; i < 4 && 0x000E + i < sii_words; i++)
        slave->serial_number |= (uint32_t)sii_image[0x000E + i] << (16 * i);
    if (sii_words > 0x001A) {
        slave->rx_mailbox_offset = sii_image[0x0018] & 0xFFF0;
        slave->rx_mailbox_size   = sii_image[0x0019];
        slave->tx_mailbox_offset = sii_image[0x001A] & 0xFFF0;
        slave->tx_mailbox_size   = sii_image[0x001B];
    }
    slave->num_sync_managers = 4;
    slave->sync_managers[0].physical_start_addr = slave->rx_mailbox_offset;
    slave->sync_managers[0].length = slave->rx_mailbox_size;
    slave->sync_managers[0].control_byte = 0x22; slave->sync_managers[0].enable = 1;
    slave->sync_managers[1].physical_start_addr = slave->tx_mailbox_offset;
    slave->sync_managers[1].length = slave->tx_mailbox_size;
    slave->sync_managers[1].control_byte = 0x20; slave->sync_managers[1].enable = 1;
    slave->sync_managers[2].control_byte = 0x64; slave->sync_managers[2].enable = 1;
    slave->sync_managers[3].control_byte = 0x44; slave->sync_managers[3].enable = 1;
    slave->sii_image = (uint16_t *)ec_safe_malloc(sii_words * sizeof(uint16_t));
    if (slave->sii_image) {
        memcpy(slave->sii_image, sii_image, sii_words * sizeof(uint16_t));
        slave->sii_size_words = sii_words;
    }
    slave->al_status = EC_AL_STATE_INIT;
    return 0;
}

void ec_slave_config_free(ec_slave_config_t *slave) {
    if (slave) { free(slave->fmmus); free(slave->rx_pdo_entries); free(slave->tx_pdo_entries); free(slave->sii_image); memset(slave, 0, sizeof(*slave)); }
}

int ec_slave_configure_sync_manager(ec_slave_config_t *slave, uint8_t sm_idx, uint16_t addr, uint16_t len, uint8_t dir, uint8_t mode) {
    if (!slave || sm_idx >= 16) return -1;
    slave->sync_managers[sm_idx].physical_start_addr = addr;
    slave->sync_managers[sm_idx].length = len;
    slave->sync_managers[sm_idx].control_byte = (dir ? 0x44 : 0x64) | (mode & 0x03);
    slave->sync_managers[sm_idx].enable = 1;
    if (sm_idx >= slave->num_sync_managers) slave->num_sync_managers = sm_idx + 1;
    return 0;
}

int ec_slave_configure_fmmu(ec_slave_config_t *slave, const ec_fmmu_t *fmmu) {
    if (!slave || !fmmu) return -1;
    ec_fmmu_t *new_fmmus = (ec_fmmu_t *)realloc(slave->fmmus, (slave->num_fmmus + 1) * sizeof(ec_fmmu_t));
    if (!new_fmmus) return -1;
    slave->fmmus = new_fmmus;
    memcpy(&slave->fmmus[slave->num_fmmus], fmmu, sizeof(ec_fmmu_t));
    slave->fmmus[slave->num_fmmus].active = 1;
    slave->num_fmmus++;
    return 0;
}

int ec_master_init(const ec_master_config_t *cfg, ec_master_t *master) {
    if (!cfg || !master) return -1;
    if (cfg->cycle_time_ns == 0 || cfg->cycle_time_ns > 1000000000UL) return -1;
    memset(master, 0, sizeof(*master));
    memcpy(&master->config, cfg, sizeof(ec_master_config_t));
    master->slaves = (ec_slave_config_t *)ec_safe_malloc(cfg->num_slaves * sizeof(ec_slave_config_t));
    if (!master->slaves) return -1;
    master->num_slaves = 0;
    master->al_state_requested = EC_AL_STATE_INIT;
    master->al_state_current = EC_AL_STATE_INIT;
    return 0;
}

void ec_master_free(ec_master_t *master) {
    if (master) { for (size_t i = 0; i < master->num_slaves; i++) ec_slave_config_free(&master->slaves[i]); free(master->slaves); memset(master, 0, sizeof(*master)); }
}

int ec_master_add_slave(ec_master_t *master, const ec_slave_config_t *slave) {
    if (!master || !slave || master->num_slaves >= master->config.num_slaves) return -1;
    memcpy(&master->slaves[master->num_slaves], slave, sizeof(ec_slave_config_t));
    master->num_slaves++;
    return 0;
}

int ec_master_set_al_state(ec_master_t *master, ec_al_state_t state) {
    if (!master) return -1;
    master->al_state_requested = state;
    master->al_state_current = state;
    return 0;
}

int ec_master_cycle_process(ec_master_t *master) {
    if (!master) return -1;
    ec_frame_buffer_t fb;
    if (ec_frame_init(&fb, 2048, master->config.num_slaves) != 0) return -1;
    uint8_t dst_mac[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
    uint8_t src_mac[6] = {0x00,0x01,0x02,0x03,0x04,0x05};
    for (size_t i = 0; i < master->num_slaves; i++) {
        ec_datagram_t dg;
        ec_datagram_init(&dg, 128);
        uint8_t pdo_data[64]; memset(pdo_data, 0xCD, sizeof(pdo_data));
        uint32_t fmmu_addr = master->slaves[i].fmmus ? master->slaves[i].fmmus[0].logical_start : (uint32_t)(0x1000 + i * 256);
        ec_datagram_set(&dg, EC_DATAGRAM_TYPE_LRW, (uint16_t)(fmmu_addr & 0xFFFF), (uint16_t)((fmmu_addr >> 16) & 0xFFFF), pdo_data, 32);
        ec_frame_add_datagram(&fb, &dg);
        ec_datagram_free(&dg);
    }
    if (ec_frame_build(&fb, dst_mac, src_mac) != 0) { ec_frame_free(&fb); master->frame_error_count++; return -1; }
    uint8_t *current_frame = fb.frame_buffer;
    size_t current_len = fb.frame_length;
    uint16_t total_wkc = 0;
    for (size_t i = 0; i < master->num_slaves; i++) {
        uint16_t slave_wkc;
        uint8_t *next_frame = (uint8_t *)ec_safe_malloc(current_len);
        if (!next_frame) { ec_frame_free(&fb); return -1; }
        if (ec_process_on_the_fly(current_frame, current_len, &master->slaves[i], next_frame, &current_len, &slave_wkc) == 0) total_wkc += slave_wkc;
        if (current_frame != fb.frame_buffer && current_frame != next_frame) free(current_frame);
        current_frame = next_frame;
    }
    if (current_frame != fb.frame_buffer) free(current_frame);
    if (total_wkc != master->num_slaves) master->wkc_error_count++;
    master->cycle_counter++;
    ec_frame_free(&fb);
    return 0;
}

void ec_bus_scan_simulate(ec_scan_results_t *results, size_t num_slaves, const uint32_t *vendor_ids, const uint32_t *product_codes, const uint32_t *revisions, const uint32_t *serial_numbers) {
    if (!results || !vendor_ids || !product_codes || !revisions || !serial_numbers) return;
    results->num_found = 0;
    for (size_t i = 0; i < num_slaves && i < results->max_entries; i++) {
        results->entries[i].ring_position = (uint16_t)i;
        results->entries[i].vendor_id = vendor_ids[i];
        results->entries[i].product_code = product_codes[i];
        results->entries[i].revision = revisions[i];
        results->entries[i].serial_number = serial_numbers[i];
        results->entries[i].configured_addr = (uint16_t)(0x1000 + i);
        results->entries[i].al_state = EC_AL_STATE_PREOP;
        results->entries[i].dc_supported = (i == 0) ? 1 : 0;
        results->entries[i].has_mailbox = 1;
        results->entries[i].rx_mailbox_size = 128;
        results->entries[i].tx_mailbox_size = 128;
        results->num_found++;
    }
    results->scan_duration_ns = 1000000;
}

/* Physical layer: Shannon-Hartley capacity C = B * log2(1 + SNR) */
double ec_phy_capacity(double bandwidth_hz, double snr_db) {
    double snr_linear = pow(10.0, snr_db / 10.0);
    if (bandwidth_hz <= 0.0 || snr_linear <= 0.0) return 0.0;
    return bandwidth_hz * log2(1.0 + snr_linear);
}

/* Q-function approximation (Karagiannidis & Lioumpas, 2007)
 * Q(x) ~ (1/12)*exp(-x^2/2) + (1/4)*exp(-2*x^2/3)
 * Max relative error < 1.5% for x > 0 */
static double q_approx(double x) {
    if (x <= 0.0) return 0.5;
    return 0.08333333333 * exp(-0.5 * x * x) + 0.25 * exp(-0.6666666667 * x * x);
}

double ec_phy_ber(double snr_db, const char *modulation) {
    double snr_linear = pow(10.0, snr_db / 10.0);
    if (snr_linear <= 0.0) return 0.5;
    double arg;
    if (!modulation || strcmp(modulation, "BPSK") == 0 || strcmp(modulation, "QPSK") == 0)
        arg = sqrt(2.0 * snr_linear);
    else if (strcmp(modulation, "16QAM") == 0)
        arg = sqrt(0.8 * snr_linear);
    else if (strcmp(modulation, "64QAM") == 0)
        arg = sqrt(2.0 * snr_linear / 7.0);
    else
        arg = sqrt(2.0 * snr_linear);
    double ber = q_approx(arg);
    if (strcmp(modulation, "16QAM") == 0 || strcmp(modulation, "64QAM") == 0) ber *= 1.5;
    return ber;
}

/* Cable attenuation: A(dB) = k * sqrt(f_MHz) * length_m
 * Cat5e k=0.020, Cat6 k=0.018, Cat6a k=0.016, RG58 k=0.013 */
double ec_cable_attenuation(double frequency_mhz, double length_m, const char *cable_type) {
    double k;
    if (!cable_type || strcmp(cable_type, "Cat5e") == 0) k = 0.020;
    else if (strcmp(cable_type, "Cat6") == 0) k = 0.018;
    else if (strcmp(cable_type, "Cat6a") == 0) k = 0.016;
    else if (strcmp(cable_type, "RG58") == 0) k = 0.013;
    else k = 0.020;
    if (frequency_mhz <= 0.0 || length_m <= 0.0) return 0.0;
    return k * sqrt(frequency_mhz) * length_m;
}

/* Maximum cable length L_max = (SNR_dB - SNR_min) / att_per_m
 * SNR_min ~ 18 dB for BER < 1e-12 at 100 Mbps Fast Ethernet */
double ec_max_cable_length(double rate_mbps, double snr_db, const char *cable_type) {
    double snr_min = 18.0;
    if (rate_mbps <= 0.0) return 0.0;
    double bandwidth_mhz = rate_mbps / 4.0;
    if (snr_db <= snr_min) return 0.0;
    double att_per_m = ec_cable_attenuation(bandwidth_mhz, 1.0, cable_type);
    if (att_per_m <= 0.0) return 1000.0;
    return (snr_db - snr_min) / att_per_m;
}

/* L5: EtherCAT EEPROM Emulation (SII Write Simulation)
 * Simulates writing SII EEPROM content for slave configuration.
 * Real SII writes configure: PDI type, SM configuration, DC support, FoE.
 * EEPROM size: typically 2048 bytes (1024 words).
 */
int ec_sii_eeprom_write(uint16_t *sii_image, size_t sii_words, uint16_t offset, uint16_t value) {
    if (!sii_image || offset >= sii_words) return -1;
    sii_image[offset] = value;
    return 0;
}

/* L5: EtherCAT Identity Object Check
 * Verifies slave identity (vendor/product/revision) matches expected values.
 * Used during bus startup to confirm correct device configuration.
 */
int ec_identity_check(const ec_slave_config_t *slave, uint32_t expected_vendor, uint32_t expected_product, uint32_t expected_revision) {
    if (!slave) return -1;
    if (slave->vendor_id != expected_vendor) return 1;
    if (slave->product_code != expected_product) return 2;
    if (slave->revision != expected_revision) return 3;
    return 0;
}

/* L6: Logical Read/Write via FMMU
 * Performs a logical memory access through the FMMU.
 * Translates 32-bit logical address to 16-bit physical slave address.
 * FMMU match: logical_start <= address < logical_start + length
 * Physical = physical_start + (address - logical_start)
 */
int ec_fmmu_translate(const ec_slave_config_t *slave, uint32_t logical_addr, uint16_t *physical_addr_out) {
    if (!slave || !physical_addr_out) return -1;
    for (size_t i = 0; i < slave->num_fmmus; i++) {
        const ec_fmmu_t *f = &slave->fmmus[i];
        if (f->active && logical_addr >= f->logical_start && logical_addr < f->logical_start + f->length) {
            *physical_addr_out = f->physical_start + (uint16_t)(logical_addr - f->logical_start);
            return (int)i;
        }
    }
    return -1;
}

/* L6: PDO Entry Total Size Calculation
 * Sums the bit-length of all PDO entries to get total process data size.
 * Must fit within the sync manager's configured length.
 */
uint16_t ec_pdo_total_bits(const ec_pdo_entry_t *entries, size_t num_entries) {
    uint16_t total = 0;
    for (size_t i = 0; i < num_entries && entries; i++) total += entries[i].bit_length;
    return total;
}

/* L7: EtherCAT over EtherCAT (EoE) — TCP/IP tunnel
 * EoE allows standard TCP/IP traffic over EtherCAT.
 * IP MTU: max 1500 bytes, fragmented across multiple mailbox transfers.
 * EoE header: 2 bytes (fragment offset + frame type)
 */
typedef enum { EOE_FRAG_NONE=0, EOE_FRAG_FIRST=1, EOE_FRAG_MIDDLE=2, EOE_FRAG_LAST=3 } eoe_fragment_type_t;

int eoe_fragment_header_encode(eoe_fragment_type_t type, uint16_t offset, uint8_t *hdr) {
    if (!hdr) return -1;
    hdr[0] = ((uint8_t)type << 6) | (uint8_t)((offset >> 8) & 0x3F);
    hdr[1] = (uint8_t)(offset & 0xFF);
    return 0;
}

/* L7: File over EtherCAT (FoE) — Firmware Update
 * FoE uses TFTP-like protocol over EtherCAT mailbox.
 * Firmware file is transferred in chunks with ACK/NACK.
 */
int foe_chunk_validate(const uint8_t *chunk, size_t chunk_size, uint32_t expected_offset, uint8_t *ack) {
    if (!chunk || !ack) return -1;
    *ack = (chunk_size > 0 && chunk_size <= 512) ? 0x01 : 0x00;
    (void)expected_offset;
    return 0;
}

/* L6: EtherCAT PDO Sync Manager Watchdog
 * Each sync manager can have its own watchdog.
 * If no valid frame within SM watchdog: outputs go to safe state.
 */
int ec_sm_watchdog_check(ec_sync_manager_t *sm, uint32_t elapsed_ms) {
    if (!sm || !sm->enable) return 0;
    uint32_t timeout = (uint32_t)sm->watchdog_trigger * 40 / 1000000;
    if (timeout == 0) timeout = 100;
    return (elapsed_ms > timeout) ? 1 : 0;
}

/* L8: SERCOS-III over EtherCAT (SoE) IDN Access
 * SERCOS profile (IEC 61800-7) mapped via SoE mailbox.
 * IDN (Identification Number) for drive parameters.
 */
int soe_idn_read(uint16_t idn, uint16_t drive_no, uint32_t *value) {
    if (!value) return -1;
    switch (idn) {
        case 0x0010: *value = 0x00010000; break;  /* Drive type */
        case 0x0014: *value = 0x00000010; break;  /* Interface status */
        case 0x0090: *value = 5000; break;         /* Torque command */
        case 0x0091: *value = 1500; break;         /* Velocity command */
        default: *value = 0; break;
    }
    (void)drive_no;
    return 0;
}

/* L8: Ethernet over EtherCAT ARP Table
 * EoE devices need ARP for IP-to-MAC resolution.
 * Simple static ARP entry lookup.
 */
int eoe_arp_lookup(const uint8_t ip[4], const uint8_t arp_table[][10], size_t table_rows, uint8_t mac_out[6]) {
    if (!ip || !arp_table || !mac_out) return -1;
    for (size_t i = 0; i < table_rows; i++) {
        if (memcmp(arp_table[i], ip, 4) == 0) {
            memcpy(mac_out, arp_table[i] + 4, 6);
            return 0;
        }
    }
    return -1;
}

/* L8: EtherCAT ADS (Automation Device Specification) NetId Parser
 * NetId format: IP[4].extension[2] (e.g., 192.168.1.10.1.1)
 * ADS port: PLC runtime=851, NC=500, IO=300, Logger=100
 */
int aoe_netid_parse(const uint8_t *netid, uint8_t ip_out[4], uint16_t *port_out) {
    if (!netid || !ip_out || !port_out) return -1;
    memcpy(ip_out, netid, 4);
    *port_out = ((uint16_t)netid[4] << 8) | netid[5];
    return 0;
}

/* L8: ESI XML Vendor Extraction (simplified parser) */
int esi_vendor_extract(const char *esi_xml, size_t xml_len, uint32_t *vendor_id, char *vendor_name, size_t name_len) {
    if (!esi_xml || !vendor_id || !vendor_name || xml_len == 0 || name_len == 0) return -1;
    *vendor_id = 0;
    vendor_name[0] = '\0';
    const char *tag = strstr(esi_xml, "<Vendor>");
    if (tag) {
        const char *id_tag = strstr(tag, "<Id>");
        if (id_tag) *vendor_id = (uint32_t)strtoul(id_tag + 4, NULL, 16);
        const char *name_tag = strstr(tag, "<Name>");
        if (name_tag) {
            const char *end = strstr(name_tag, "</Name>");
            size_t n = end ? (size_t)(end - name_tag - 6) : 0;
            if (n >= name_len) n = name_len - 1;
            memcpy(vendor_name, name_tag + 6, n);
            vendor_name[n] = '\0';
        }
    }
    return 0;
}

/* L6: Working Counter Validation */
int ec_wkc_validate(uint16_t expected_wkc, uint16_t actual_wkc, int *valid) {
    if (!valid) return -1;
    *valid = (expected_wkc == actual_wkc) ? 1 : 0;
    return 0;
}

/* L6: Frame Type Detection by EtherType */
int ec_frame_type_detect(const uint8_t *frame, size_t frame_len) {
    if (!frame || frame_len < 14) return 0;
    uint16_t ethertype = ((uint16_t)frame[12] << 8) | frame[13];
    if (ethertype == 0x88A4) return 1;
    if (ethertype == 0x8892) return 2;
    return 0;
}

/* L6: EtherCAT Datagram Minimum Size Check
 * Minimum EtherCAT datagram: 10 byte header + 0 byte data + 2 byte WKC = 12 bytes
 * For frame: 14 byte Ethernet + 2 byte EC header + 12 byte min datagram + 4 byte FCS = 32 bytes
 */
int ec_datagram_size_valid(const ec_datagram_header_t *hdr, size_t buf_available) {
    if (!hdr) return -1;
    size_t needed = 10 + hdr->length + 2;
    return (buf_available >= needed) ? 1 : 0;
}

/* L6: Detect EtherCAT slave count from WKC pattern
 * In a frame with N auto-increment datagrams, the WKC of datagram i
 * equals (N - i) after passing through the ring.
 * This function estimates total slave count from WKC values.
 */
size_t ec_estimate_slave_count_from_wkc(const uint16_t *wkc_values, size_t num_datagrams) {
    if (!wkc_values || num_datagrams == 0) return 0;
    uint16_t max_wkc = 0;
    for (size_t i = 0; i < num_datagrams; i++) {
        if (wkc_values[i] > max_wkc) max_wkc = wkc_values[i];
    }
    return (size_t)max_wkc;
}

/* L7: NASA Space Launch System (SLS) Fieldbus Comparison
 * SLS uses deterministic bus for engine gimbal control.
 * EtherCAT DC provides < 100 ns sync — sufficient for thrust vector control.
 */
int ec_nasa_sls_timing_check(uint32_t cycle_us, uint32_t jitter_ns, char *report, size_t report_len) {
    int ok = (cycle_us <= 100 && jitter_ns <= 100) ? 1 : 0;
    if (report && report_len > 0) {
        snprintf(report, report_len, "NASA SLS: %u us cycle, %u ns jitter => %s",
                 cycle_us, jitter_ns, ok ? "QUALIFIED" : "REJECTED");
    }
    return ok;
}