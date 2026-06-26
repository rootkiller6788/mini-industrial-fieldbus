/**
 * @file example_can_traffic.c
 * @brief CAN Bus Traffic Simulation Example
 *
 * L6 Canonical Problem: Demonstrates CAN bus arbitration, error handling,
 * and fault confinement in a simulated multi-node CAN network.
 *
 * Simulates 4 CAN nodes on a bus with mixed-priority traffic:
 *   Node 1: High-priority emergency stop (ID=0x010)
 *   Node 2: Motor speed feedback (ID=0x180)
 *   Node 3: Temperature sensor (ID=0x280)
 *   Node 4: Diagnostic messages (ID=0x500)
 */

#include "../include/can_core.h"
#include <stdio.h>
#include <string.h>

int main(void)
{
    printf("========================================\n");
    printf("  CAN Bus Traffic Simulation\n");
    printf("========================================\n\n");

    /* Initialize 4 CAN nodes */
    can_node_t nodes[4];
    can_node_init(&nodes[0], 1, 8000000, 500000);  /* 500 kbps */
    can_node_init(&nodes[1], 2, 8000000, 500000);
    can_node_init(&nodes[2], 3, 8000000, 500000);
    can_node_init(&nodes[3], 4, 8000000, 500000);

    printf("Bus: 500 kbps, 4 nodes\n");
    printf("Timing: prescaler=%u, sync=%u, prop=%u, ps1=%u, ps2=%u\n",
           nodes[0].timing.prescaler, nodes[0].timing.sync_seg,
           nodes[0].timing.prop_seg, nodes[0].timing.phase_seg1,
           nodes[0].timing.phase_seg2);

    /* Calculate actual bit rate */
    uint32_t actual_rate = can_bit_rate_from_timing(
        8000000, nodes[0].timing.prescaler,
        nodes[0].timing.prop_seg + nodes[0].timing.phase_seg1,
        nodes[0].timing.phase_seg2, nodes[0].timing.sync_seg);
    printf("Actual bit rate: %u bps\n\n", (unsigned int)actual_rate);

    /* Step 1: Arbitration — which message wins? */
    printf("=== Arbitration Example ===\n");
    can_message_t messages[4];
    memset(messages, 0, sizeof(messages));

    /* Emergency stop (highest priority) */
    messages[0].id = 0x010;
    messages[0].id_format = CAN_ID_STANDARD;
    messages[0].type = CAN_FRAME_DATA;
    messages[0].dlc = 1;
    messages[0].data[0] = 0x01;

    /* Motor speed */
    messages[1].id = 0x180;
    messages[1].id_format = CAN_ID_STANDARD;
    messages[1].type = CAN_FRAME_DATA;
    messages[1].dlc = 2;
    messages[1].data[0] = 0x0B;
    messages[1].data[1] = 0xB8;

    /* Temperature */
    messages[2].id = 0x280;
    messages[2].id_format = CAN_ID_STANDARD;
    messages[2].type = CAN_FRAME_DATA;
    messages[2].dlc = 2;
    messages[2].data[0] = 0x01;
    messages[2].data[1] = 0x2C;

    /* Diagnostics (lowest priority) */
    messages[3].id = 0x500;
    messages[3].id_format = CAN_ID_STANDARD;
    messages[3].type = CAN_FRAME_DATA;
    messages[3].dlc = 8;
    for (int i = 0; i < 8; i++) messages[3].data[i] = (uint8_t)(0xA0 + i);

    printf("Contending messages:\n");
    for (int i = 0; i < 4; i++) {
        printf("  [%d] ID=0x%03X, DLC=%u, Priority=%u\n",
               i, (unsigned int)messages[i].id, messages[i].dlc,
               (unsigned int)can_message_priority(&messages[i]));
    }

    uint32_t winner;
    can_arbitration(messages, 4, &winner);
    printf("Winner: message[%u] with ID=0x%03X (lowest ID = highest priority)\n\n",
           (unsigned int)winner, (unsigned int)messages[winner].id);

    /* Step 2: Error detection simulation */
    printf("=== Error Detection Simulation ===\n");

    /* Node 1 experiences a bit error during transmission */
    printf("Node 1 transmits, detects bit error...\n");
    can_update_error_counters(&nodes[0], true, CAN_ERR_BIT);
    printf("  TEC=%u, REC=%u, State=%s\n",
           nodes[0].tec, nodes[0].rec,
           can_error_state_name(nodes[0].error_state));

    /* Node 2 receives a corrupted frame (CRC error) */
    printf("Node 2 receives frame, CRC mismatch...\n");
    for (int i = 0; i < 5; i++) {
        can_update_error_counters(&nodes[1], false, CAN_ERR_CRC);
    }
    printf("  TEC=%u, REC=%u, State=%s\n",
           nodes[1].tec, nodes[1].rec,
           can_error_state_name(nodes[1].error_state));

    /* Simulate Node 3 entering error passive */
    printf("\nSimulating Node 3 degradation:\n");
    for (int i = 0; i < 130; i++) {
        can_update_error_counters(&nodes[2], false, CAN_ERR_STUFF);
    }
    printf("  After 130 stuff errors: REC=%u, State=%s\n",
           nodes[2].rec, can_error_state_name(nodes[2].error_state));

    /* Successful reception: decrement REC */
    printf("  Successful reception...\n");
    can_update_error_counters(&nodes[2], false, CAN_ERR_NONE);
    printf("  REC=%u, State=%s\n",
           nodes[2].rec, can_error_state_name(nodes[2].error_state));

    /* Simulate Node 4 entering bus-off */
    printf("\nSimulating Node 4 bus-off:\n");
    for (int i = 0; i < 32; i++) {
        can_update_error_counters(&nodes[3], true, CAN_ERR_BIT);
    }
    printf("  After 32 TX errors: TEC=%u, State=%s (BUS OFF)\n",
           nodes[3].tec, can_error_state_name(nodes[3].error_state));

    /* Step 3: Throughput analysis */
    printf("\n=== Throughput Analysis ===\n");
    printf("Classic CAN at 500 kbps:\n");
    for (uint8_t dlc = 1; dlc <= 8; dlc++) {
        double tp = can_effective_throughput(500000, dlc, CAN_ID_STANDARD);
        double efficiency = 100.0 * tp / 500000.0;
        printf("  DLC=%u: %.0f data bps (%.1f%% efficiency)\n",
               dlc, tp, efficiency);
    }

    /* Step 4: Bus length constraint */
    printf("\n=== Physical Layer (500 kbps) ===\n");
    double max_len = can_max_bus_length(500000, 4, 250.0);
    printf("  Max bus length: %.0f m\n", max_len);
    printf("  Propagation delay: 5 ns/m\n");

    uint8_t prop_for_25m = can_prop_seg_for_length(25.0, 250.0);
    printf("  PROP_SEG for 25m bus: %u TQ\n", prop_for_25m);

    printf("\n=== Simulation Complete ===\n");
    return 0;
}
