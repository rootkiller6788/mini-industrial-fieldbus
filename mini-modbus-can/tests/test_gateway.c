/**
 * @file test_gateway.c
 * @brief Modbus-CAN Gateway integration tests
 */

#include "../include/modbus_can_gateway.h"
#include <stdio.h>
#include <string.h>
#include <assert.h>

static int passed = 0, failed = 0;
#define TEST(n) printf("  TEST: %s ... ", n)
#define PASS() do { printf("PASS\n"); passed++; } while(0)
#define FAIL(m) do { printf("FAIL: %s\n", m); failed++; } while(0)
#define ASSERT_EQ(a,b,m) do { if((a)!=(b)){FAIL(m);return;} } while(0)
#define ASSERT_TRUE(c,m) do { if(!(c)){FAIL(m);return;} } while(0)
#define ASSERT_FALSE(c,m) do { if(c){FAIL(m);return;} } while(0)

static void test_gw_init(void)
{
    TEST("Gateway initialization");
    gw_context_t gw;
    gw_init(&gw);
    ASSERT_EQ(gw.mapping_count, 0, "Empty mapping table");
    ASSERT_EQ(gw.status, GW_STATUS_IDLE, "Should be idle");
    PASS();
}

static void test_address_translation(void)
{
    TEST("Modbus→CANopen address translation");
    uint16_t co_idx;
    uint8_t co_sub;
    int rc = gw_translate_mb_to_co(MODBUS_TABLE_HOLDING_REGS, 5, &co_idx, &co_sub);
    ASSERT_EQ(rc, 0, "Translation should succeed");
    ASSERT_EQ(co_idx, 0x2005, "HR 5 maps to 0x2005");
    ASSERT_EQ(co_sub, 0, "Default sub-index is 0");
    PASS();
}

static void test_coil_translation(void)
{
    TEST("Coil to digital output translation");
    uint16_t co_idx;
    uint8_t co_sub;
    int rc = gw_translate_mb_to_co(MODBUS_TABLE_COILS, 9, &co_idx, &co_sub);
    ASSERT_EQ(rc, 0, "Translation should succeed");
    ASSERT_EQ(co_idx, 0x6200, "Coils map to 0x6200 (digital outputs)");
    ASSERT_EQ(co_sub, 2, "Coil 9 → sub-index (9/8+1)=2");
    PASS();
}

static void test_scale_value(void)
{
    TEST("Value scaling: Modbus→CANopen");
    uint32_t scaled = gw_scale_value(1000, 0.1, 50.0);
    ASSERT_EQ(scaled, 150, "1000*0.1+50 = 150");
    PASS();
}

static void test_unscale_value(void)
{
    TEST("Value unscaling: CANopen→Modbus");
    uint16_t unscaled = gw_unscale_value(150, 0.1, 50.0);
    ASSERT_EQ(unscaled, 1000, "(150-50)/0.1 = 1000");
    PASS();
}

static void test_add_and_find_mapping(void)
{
    TEST("Add and find mapping entry");
    gw_context_t gw;
    gw_init(&gw);

    gw_mapping_entry_t entry;
    memset(&entry, 0, sizeof(entry));
    entry.mb_table = MODBUS_TABLE_HOLDING_REGS;
    entry.mb_addr = 0x0010;
    entry.mb_count = 4;
    entry.co_od_index = 0x2000;
    entry.scale = 1.0;
    entry.direction = GW_DIR_MODBUS_TO_CAN;

    int rc = gw_add_mapping(&gw, &entry);
    ASSERT_EQ(rc, 0, "Add mapping should succeed");
    ASSERT_EQ(gw.mapping_count, 1, "Mapping count should be 1");

    int idx = gw_find_mapping(&gw, MODBUS_TABLE_HOLDING_REGS, 0x0010);
    ASSERT_EQ(idx, 0, "Should find mapping at index 0");

    idx = gw_find_mapping(&gw, MODBUS_TABLE_HOLDING_REGS, 0x0013);
    ASSERT_EQ(idx, 0, "Should find mapping for addr within range");
    PASS();
}

static void test_bridge_mb_to_co(void)
{
    TEST("Bridge: Modbus → CANopen");
    gw_context_t gw;
    gw_init(&gw);

    modbus_slave_t slave;
    modbus_slave_init(&slave, 1, 0, 0, 64, 0);
    slave.holding_regs[10] = 250;

    gw_mapping_entry_t entry;
    memset(&entry, 0, sizeof(entry));
    entry.mb_table = MODBUS_TABLE_HOLDING_REGS;
    entry.mb_addr = 10;
    entry.mb_count = 1;
    entry.co_od_index = 0x2000;
    entry.co_od_subindex = 0;
    entry.scale = 2.0;
    entry.offset = 100.0;
    entry.direction = GW_DIR_MODBUS_TO_CAN;
    gw_add_mapping(&gw, &entry);

    co_od_add_entry(&gw.co_node, 0x2000, 0, CO_TYPE_UNSIGNED32, 0, false, "Mapped");

    gw_status_t status = gw_mb_to_co_bridge(&gw, 0, &slave);
    ASSERT_EQ(status, GW_STATUS_SUCCESS, "Bridge should succeed");

    uint32_t co_val;
    co_od_read(&gw.co_node, 0x2000, 0, &co_val);
    /* 250 * 2.0 + 100 = 600 */
    ASSERT_EQ(co_val, 600, "Scaled CANopen value mismatch");

    ASSERT_EQ(gw.stats.modbus_to_can_count, 1, "MB→CAN count = 1");
    modbus_slave_deinit(&slave);
    PASS();
}

static void test_factory_floor_profile(void)
{
    TEST("Factory floor profile configuration");
    gw_context_t gw;
    gw_init(&gw);
    int rc = gw_profile_factory_floor(&gw);
    ASSERT_EQ(rc, 0, "Profile config should succeed");
    ASSERT_EQ(gw.mapping_count, 4, "Should have 4 mappings");
    ASSERT_EQ(gw.mappings[0].co_od_index, 0x6040, "First mapping: Controlword");
    ASSERT_EQ(gw.mappings[1].co_od_index, 0x607A, "Second mapping: Target Position");
    PASS();
}

static void test_building_automation_profile(void)
{
    TEST("Building automation profile configuration");
    gw_context_t gw;
    gw_init(&gw);
    int rc = gw_profile_building_automation(&gw);
    ASSERT_EQ(rc, 0, "Profile config should succeed");
    ASSERT_EQ(gw.mapping_count, 4, "Should have 4 mappings");
    PASS();
}

static void test_canfd_improvement(void)
{
    TEST("CAN FD improvement factor");
    /* 8 registers: classic CAN needs 2 frames, CAN FD needs 1 */
    double factor = gw_canfd_improvement_factor(8);
    ASSERT_TRUE(factor > 1.0, "CAN FD should improve throughput");
    PASS();
}

static void test_canfd_recommendation(void)
{
    TEST("CAN FD recommendation");
    gw_context_t gw;
    gw_init(&gw);
    ASSERT_FALSE(gw_recommends_canfd(&gw), "Empty gateway should not recommend CAN FD");

    gw_profile_factory_floor(&gw);
    ASSERT_FALSE(gw_recommends_canfd(&gw), "Factory floor (small mappings) not needed");
    PASS();
}

int main(void)
{
    printf("=== Modbus-CAN Gateway Tests ===\n\n");

    test_gw_init();
    test_address_translation();
    test_coil_translation();
    test_scale_value();
    test_unscale_value();
    test_add_and_find_mapping();
    test_bridge_mb_to_co();
    test_factory_floor_profile();
    test_building_automation_profile();
    test_canfd_improvement();
    test_canfd_recommendation();

    printf("\n=== Results: %d passed, %d failed ===\n", passed, failed);
    return failed > 0 ? 1 : 0;
}
