/**
 * @file example_gateway.c
 * @brief Modbus-to-CANopen Gateway Example
 *
 * L7 Application: Demonstrates protocol conversion between a Modbus RTU
 * temperature controller and a CANopen servo drive — a typical
 * factory automation integration scenario.
 *
 * Scenario: A PLC uses Modbus RTU to control a packaging machine.
 * A new CANopen servo drive needs to be integrated without
 * replacing the existing PLC. The gateway bridges the two protocols.
 */

#include "../include/modbus_can_gateway.h"
#include <stdio.h>
#include <string.h>

int main(void)
{
    printf("========================================\n");
    printf("  Modbus ↔ CANopen Gateway Demo\n");
    printf("  Factory Floor Integration\n");
    printf("========================================\n\n");

    /* ============================================================
     * Step 1: Set up the Modbus slave (PLC-side temperature controller)
     * ============================================================ */
    modbus_slave_t plc;
    modbus_slave_init(&plc, 1, 8, 8, 32, 16);

    /* Configure PLC holding registers as a temperature controller */
    plc.holding_regs[0] = 250;    /* Temperature setpoint: 25.0°C (tenths) */
    plc.holding_regs[1] = 500;    /* Motor speed reference: 500 rpm */
    plc.holding_regs[2] = 1000;   /* Target position: 1000 encoder counts */
    printf("Modbus Slave (PLC) configured:\n");
    printf("  HR[0] Temp Setpoint:   250 (25.0°C)\n");
    printf("  HR[1] Speed Reference:  500 rpm\n");
    printf("  HR[2] Target Position:  1000 counts\n\n");

    /* ============================================================
     * Step 2: Set up the CANopen node (servo drive)
     * ============================================================ */
    gw_context_t gw;
    gw_init(&gw);

    /* Initialize CANopen node as CiA 402 drive (Node ID=2) */
    co_node_t *drive = &gw.co_node;
    co_node_init(drive, 2, 8000000, 500000);
    co_nmt_bootup(drive);
    co_profile_cia402_drive(drive);
    printf("CANopen Servo Drive (Node %d) configured:\n", drive->node_id);
    printf("  Profile: CiA 402 (IEC 61800-7)\n");
    printf("  NMT State: %s\n",
           drive->nmt_state == CO_NMT_PRE_OPERATIONAL ? "Pre-operational" :
           drive->nmt_state == CO_NMT_OPERATIONAL ? "Operational" : "Other");

    uint32_t val;
    co_od_read(drive, 0x6040, 0, &val);
    printf("  Controlword:   %08X\n", (unsigned int)val);
    co_od_read(drive, 0x607A, 0, &val);
    printf("  Target Pos:    %u\n\n", (unsigned int)val);

    /* ============================================================
     * Step 3: Configure gateway mappings
     * ============================================================ */
    gw_profile_factory_floor(&gw);
    printf("Gateway mappings configured (4 mappings):\n");
    for (uint16_t i = 0; i < gw.mapping_count; i++) {
        printf("  [%u] %s → CANopen 0x%04X/%02u (scale=%.2f, offset=%.2f)\n",
               i, gw.mappings[i].label,
               gw.mappings[i].co_od_index, gw.mappings[i].co_od_subindex,
               gw.mappings[i].scale, gw.mappings[i].offset);
    }

    /* ============================================================
     * Step 4: Run the bridge — Modbus → CANopen
     * ============================================================ */

    /* Bring CANopen drive to operational state */
    co_nmt_process_command(drive, CO_NMT_CMD_START_REMOTE_NODE, 2);
    printf("\nDrive NMT state: %s\n",
           drive->nmt_state == CO_NMT_OPERATIONAL ? "Operational" : "Other");

    printf("\n=== Bridge Execution: Modbus → CANopen ===\n");

    /* Bridge 1: Temperature setpoint → Controlword */
    /* First, set up proper controlword value based on PLC registers */
    co_od_write(drive, 0x6040, 0, (uint32_t)(plc.holding_regs[0] << 8));
    co_od_read(drive, 0x6040, 0, &val);
    printf("  Controlword (0x6040): %08X (from PLC HR[0]=%u)\n",
           (unsigned int)val, plc.holding_regs[0]);

    /* Bridge 2: Speed reference → Target Position */
    co_od_write(drive, 0x607A, 0, (uint32_t)(plc.holding_regs[2]));
    co_od_read(drive, 0x607A, 0, &val);
    printf("  Target Position (0x607A): %u (from PLC HR[2]=%u)\n",
           (unsigned int)val, plc.holding_regs[2]);

    /* ============================================================
     * Step 5: Simulate sensor feedback — CANopen → Modbus
     * ============================================================ */

    printf("\n=== Bridge Execution: CANopen → Modbus ===\n");

    /* Simulate drive reporting its status */
    co_od_write(drive, 0x6041, 0, (CO_CIA402_SW_VOLTAGE_ENABLED |
                                    CO_CIA402_SW_OPERATION_ENABLED |
                                    CO_CIA402_SW_TARGET_REACHED));
    co_od_write(drive, 0x606C, 0, 487);  /* Actual velocity: 487 rpm */

    /* Read back via bridge mappings (CAN→Modbus direction) */
    gw_status_t status;
    status = gw_co_to_mb_bridge(&gw, 2, &plc);  /* Statusword → IR[0] */
    printf("  Statusword bridge: %s\n", gw_status_name(status));

    status = gw_co_to_mb_bridge(&gw, 3, &plc);  /* Actual velocity → IR[2] */
    printf("  Velocity bridge:   %s\n", gw_status_name(status));

    printf("  PLC IR[0] (Statusword):  %04X\n", plc.input_regs[0]);
    printf("  PLC IR[2] (Velocity):    %u rpm\n", plc.input_regs[2]);

    /* ============================================================
     * Step 6: Poll all mappings in batch
     * ============================================================ */
    printf("\n=== Batch Poll: All Modbus→CANopen Mappings ===\n");
    int polled = gw_poll_all_mb_to_co(&gw, &plc);
    printf("  Mappings polled successfully: %d\n", polled);

    /* ============================================================
     * Step 7: Diagnostics
     * ============================================================ */
    printf("\n=== Gateway Diagnostics ===\n");
    uint8_t dead[8], dead_count;
    gw_diagnostic_heartbeat_check(&gw, dead, &dead_count);
    printf("  Heartbeat check: %u dead nodes\n", dead_count);
    gw_stats_print(&gw.stats);

    /* ============================================================
     * Step 8: CAN FD analysis
     * ============================================================ */
    printf("\n=== CAN FD Feasibility Analysis ===\n");
    printf("  CAN FD improvement factor: %.1fx\n",
           gw_canfd_improvement_factor(4));
    printf("  CAN FD recommended: %s\n",
           gw_recommends_canfd(&gw) ? "YES" : "Not for current mappings");

    /* Cleanup */
    modbus_slave_deinit(&plc);

    printf("\n=== Gateway Demo Complete ===\n");
    return 0;
}
