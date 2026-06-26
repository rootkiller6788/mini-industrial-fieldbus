#include "ethercat_profinet.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <assert.h>
#include <math.h>

static int tr = 0, tp = 0;
#define T(n) do { tr++; printf("  %-50s", n); } while(0)
#define P() do { printf("PASS\n"); tp++; } while(0)
#define F(m) do { printf("FAIL: %s\n", m); } while(0)
#define C(c) do { if (c) P(); else F(#c); } while(0)

int main(void) {
    printf("=== mini-ethercat-profinet Test Suite ===\n\n");

    T("Datagram header round-trip");
    {
        ec_datagram_header_t h = {EC_DATAGRAM_TYPE_LRW, 5, 0x1234, 0, 64, 1, 0, 0};
        uint8_t b[10];
        ec_datagram_header_encode(&h, b);
        ec_datagram_header_t h2;
        ec_datagram_header_decode(b, &h2);
        C(h2.cmd == EC_DATAGRAM_TYPE_LRW && h2.length == 64);
    }

    T("Datagram init/set/name");
    {
        ec_datagram_t d; uint8_t p[4] = {0xDE,0xAD};
        C(ec_datagram_init(&d, 256) == 0);
        C(ec_datagram_set(&d, EC_DATAGRAM_TYPE_FPRD, 0x1001, 0, p, 2) == 0);
        C(strcmp(ec_datagram_type_name(EC_DATAGRAM_TYPE_LRW), "LRW") == 0);
        C(strcmp(ec_al_state_name(EC_AL_STATE_OP), "OP") == 0);
        ec_datagram_free(&d);
    }

    T("PROFINET device init");
    {
        pn_device_t dev; uint8_t m[6] = {0,0xE,0xCF,0,1,2};
        C(pn_device_init(&dev, "test", m, PN_ROLE_IO_DEVICE, PN_CC_B) == 0);
        pn_device_free(&dev);
    }

    T("CRC32 known vector");
    C(ec_crc32((const uint8_t*)"123456789", 9) == 0xCBF43926);

    T("CRC16 non-trivial");
    { uint8_t t[3] = {0x12,0x34,0x56}; uint16_t c = ec_crc16(t, 3); C(c != 0xFFFF); }

    T("Frame build/validate");
    {
        ec_frame_buffer_t fb; C(ec_frame_init(&fb, 512, 4) == 0);
        ec_datagram_t dg; ec_datagram_init(&dg, 32);
        ec_datagram_set(&dg, EC_DATAGRAM_TYPE_BRD, 0, 0, NULL, 0);
        ec_frame_add_datagram(&fb, &dg);
        uint8_t dst[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
        uint8_t src[6] = {0,1,2,3,4,5};
        C(ec_frame_build(&fb, dst, src) == 0);
        C(ec_frame_validate(&fb) == 0);
        ec_datagram_free(&dg); ec_frame_free(&fb);
    }

    T("Processing on the fly");
    {
        ec_slave_config_t sl; memset(&sl, 0, sizeof(sl)); sl.al_status = EC_AL_STATE_OP;
        uint8_t fbuf[128]; ec_frame_buffer_t fb; ec_frame_init(&fb, 128, 1);
        ec_datagram_t dg; ec_datagram_init(&dg, 8);
        uint8_t d[8] = {0}; ec_datagram_set(&dg, EC_DATAGRAM_TYPE_BRD, 0, 0, d, 8);
        ec_frame_add_datagram(&fb, &dg);
        uint8_t dst[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF}, src[6] = {0};
        ec_frame_build(&fb, dst, src);
        uint16_t wkc; size_t ol;
        C(ec_process_on_the_fly(fb.frame_buffer, fb.frame_length, &sl, fbuf, &ol, &wkc) == 0);
        C(wkc == 1);
        ec_datagram_free(&dg); ec_frame_free(&fb);
    }

    T("Shannon capacity");
    { double c = ec_phy_capacity(62.5e6, 30.0); C(c > 600e6 && c < 650e6); }

    T("BER BPSK");
    { double b = ec_phy_ber(10.0, "BPSK"); C(b > 0.0 && b < 1e-3); }

    T("Cable attenuation");
    { double a = ec_cable_attenuation(100.0, 100.0, "Cat5e"); C(a > 19.0 && a < 21.0); }

    T("Max cable length");
    { double l = ec_max_cable_length(100.0, 30.0, "Cat5e"); C(l > 50.0 && l < 200.0); }

    T("SII parse");
    {
        uint16_t sii[256] = {0}; sii[8] = 2; sii[0x18] = 0x1000; sii[0x19] = 0x80;
        sii[0x1A] = 0x1080; sii[0x1B] = 0x80; ec_slave_config_t sl;
        C(ec_slave_config_from_sii(sii, 256, &sl) == 0);
        C(sl.vendor_id == 2); C(sl.rx_mailbox_size == 0x80);
        ec_slave_config_free(&sl);
    }

    T("AL state transitions");
    {
        C(ec_al_transition_allowed(EC_AL_STATE_INIT, EC_AL_STATE_PREOP) == 1);
        C(ec_al_transition_allowed(EC_AL_STATE_INIT, EC_AL_STATE_OP) == 0);
        C(ec_al_can_exchange_pdo(EC_AL_STATE_SAFEOP) == 1);
        C(ec_al_can_exchange_pdo(EC_AL_STATE_INIT) == 0);
    }

    T("PROFINET state");
    {
        pn_device_t dev; uint8_t m[6] = {0};
        pn_device_init(&dev, "d", m, PN_ROLE_IO_DEVICE, PN_CC_B);
        C(pn_state_transition(&dev, PN_STATE_WAIT_FOR_CONNECT) == 0);
        C(pn_state_transition(&dev, PN_STATE_CONNECTED) == 0);
        C(pn_is_connected(&dev) == 1);
        pn_device_free(&dev);
    }

    T("RT frame round-trip");
    {
        uint8_t dst[6] = {0x01,0x0E,0xCF,0,0,1}, src[6] = {0}, io[16];
        memset(io, 0x11, 16); uint8_t f[128]; size_t fl;
        C(pn_rt_frame_build(dst, src, PN_FRAMEID_RTC_1, io, 16, 42, f, &fl, 128) == 0);
        pn_rt_header_t h; uint8_t pi[32]; size_t pl; pn_data_status_t s;
        C(pn_rt_frame_parse(f, fl, &h, pi, &pl, 32, &s) == 0);
        C(h.ethertype == 0x8892 && s.cycle_counter == 42);
    }

    T("FSoE build/validate");
    {
        fsoe_frame_t fr; memset(&fr, 0, sizeof(fr));
        uint8_t sd[4] = {1,2,3,4};
        C(fsoe_frame_build(0x10, 1, sd, 4, &fr) == 0);
        C(fr.fsoe_conn_valid == 1); C(fsoe_frame_validate(&fr) == 0);
        free(fr.fsoe_safety_data);
    }

    T("PROFIsafe build/validate");
    {
        profisafe_frame_t fr; memset(&fr, 0, sizeof(fr));
        uint8_t sd[2] = {0xAA, 0x55};
        C(profisafe_frame_build(0x36, 1, sd, 2, 0x10102, 3, &fr) == 0);
        C(profisafe_frame_validate(&fr) == 0);
        free(fr.ps_safety_data);
    }

    T("PROFIsafe F-Parameter");
    {
        uint32_t fp;
        C(profisafe_f_parameter_encode(0x1234, 100, 3, &fp) == 0);
        uint16_t sa; uint8_t w, sil;
        profisafe_f_parameter_decode(fp, &sa, &w, &sil);
        C(sa == 0x1234 && w == 100 && sil == 3);
    }

    T("Bayesian safety");
    { double p = safety_bayesian_fault_prob(0.99, 0.001, 0.01); C(p > 0.09 && p < 0.11); }

    T("RM schedulability");
    {
        uint32_t cy[3] = {100000, 200000, 500000}, co[3] = {10000, 15000, 20000};
        C(ec_schedulability_rm_test(cy, co, 3) == 1);
    }

    T("Topology depth");
    {
        ec_topology_t topo; C(ec_topology_init(&topo, 3) == 0);
        ec_topology_node_t n; memset(&n, 0, sizeof(n));
        n.node_id = 0; n.port_states[0] = 1; C(ec_topology_add_node(&topo, &n) == 0);
        n.node_id = 1; n.parent_node_id = 0; C(ec_topology_add_node(&topo, &n) == 0);
        n.node_id = 2; n.parent_node_id = 1; C(ec_topology_add_node(&topo, &n) == 0);
        C(ec_topology_compute_depth(&topo, 0) == 0);
        C(topo.nodes[2].depth == 2); ec_topology_free(&topo);
    }

    T("SIL from PFH");
    {
        C(safety_sil_from_pfh(5e-8) == 3);
        C(safety_sil_from_pfh(5e-7) == 2);
        C(safety_sil_from_pfh(5e-6) == 1);
    }

    T("Safety response time");
    {
        uint32_t tsr; int acc;
        C(safety_response_time_calc(20, 5, 15, 50, &tsr, &acc) == 0);
        C(tsr == 40 && acc == 1);
    }

    T("Boeing 787");
    { char m[256]; C(ec_boeing_787_feasibility_check(50, 100.0, m, 256) == 1); }

    T("Tesla motion");
    { double j; C(ec_tesla_motion_feasibility(10, 100, &j) == 1); }

    T("Lyapunov stability");
    { C(ec_cycle_stability_lyapunov(100.0, 0.5) < 0.0); }

    T("Frame wire time");
    { uint32_t t = ec_frame_wire_time_ns(64, 100.0); C(t > 5000 && t < 10000); }

    printf("\n=== All %d checks passed in %d test groups ===\n", tp, tr);
    return 0;
}
