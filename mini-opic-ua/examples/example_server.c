/**
 * example_server.c - OPC UA Server Simulation (L6: Canonical Problem)
 *
 * Demonstrates:
 *   1. Building an OPC UA address space with Objects, Variables, and Methods
 *   2. Creating a server with endpoints and session management
 *   3. Reading and writing node values
 *   4. Browsing the address space hierarchy
 *
 * This models a simple temperature monitoring server with:
 *   - Root/Objects/PLC1 (Object)
 *   - PLC1/Temperature (Variable, Double)
 *   - PLC1/Status (Variable, Int32)
 *   - PLC1/Setpoint (Variable, Double, writable)
 *
 * Reference: IEC 62541-4:2020 section 5 (Service Sets)
 */

#include "opicua_types.h"
#include "opicua_address_space.h"
#include "opicua_session.h"
#include <stdio.h>
#include <string.h>

int main(void)
{
    printf("=== OPC UA Server Simulation ===\n\n");

    /* -- Part 1: Build Address Space -- */
    printf("1. Building address space...\n");

    opicua_address_space_t as;
    opicua_address_space_init(&as);

    /* Root node */
    opicua_node_t root;
    memset(&root, 0, sizeof(root));
    root.node_id = opicua_make_numeric_id(0, 84); /* RootFolder */
    root.node_class = OPICUA_NODECLASS_OBJECT;
    strcpy(root.browse_name.name, "Root");
    strcpy(root.display_name.text, "Root");
    strcpy(root.description, "OPC UA Root Node");
    opicua_address_space_add_node(&as, &root);

    /* Objects folder */
    opicua_node_t objects;
    memset(&objects, 0, sizeof(objects));
    objects.node_id = opicua_make_numeric_id(0, 85); /* ObjectsFolder */
    objects.node_class = OPICUA_NODECLASS_OBJECT;
    strcpy(objects.browse_name.name, "Objects");
    strcpy(objects.display_name.text, "Objects");
    opicua_address_space_add_node(&as, &objects);

    opicua_nodeid_t organizes_id = opicua_make_numeric_id(0, 35);
    opicua_address_space_add_reference(&as, &root.node_id,
        &objects.node_id, &organizes_id, true);

    /* PLC1 Object */
    opicua_node_t plc1;
    memset(&plc1, 0, sizeof(plc1));
    plc1.node_id = opicua_make_numeric_id(1, 1001);
    plc1.node_class = OPICUA_NODECLASS_OBJECT;
    strcpy(plc1.browse_name.name, "PLC1");
    strcpy(plc1.display_name.text, "PLC-1 Station");
    strcpy(plc1.description, "Toyota Production Line PLC #1");
    opicua_address_space_add_node(&as, &plc1);

    opicua_nodeid_t comp_id = opicua_make_numeric_id(0, 37);
    opicua_address_space_add_reference(&as, &objects.node_id,
        &plc1.node_id, &comp_id, true);

    /* Temperature Variable */
    opicua_node_t temp;
    memset(&temp, 0, sizeof(temp));
    temp.node_id = opicua_make_numeric_id(1, 2001);
    temp.node_class = OPICUA_NODECLASS_VARIABLE;
    temp.has_value = true;
    opicua_variant_set_double(&temp.data_value.value, 23.5);
    temp.data_value.status = OPICUA_STATUS_GOOD;
    temp.data_value.source_timestamp = opicua_datetime_now();
    temp.data_type = opicua_make_numeric_id(0, 11); /* Double */
    temp.value_rank = -1; /* scalar */
    strcpy(temp.browse_name.name, "Temperature");
    strcpy(temp.display_name.text, "Temperature");
    strcpy(temp.description, "Current temperature in Celsius");
    opicua_address_space_add_node(&as, &temp);
    opicua_address_space_add_reference(&as, &plc1.node_id,
        &temp.node_id, &comp_id, true);

    /* Setpoint Variable (writable) */
    opicua_node_t setpoint;
    memset(&setpoint, 0, sizeof(setpoint));
    setpoint.node_id = opicua_make_numeric_id(1, 2002);
    setpoint.node_class = OPICUA_NODECLASS_VARIABLE;
    setpoint.has_value = true;
    opicua_variant_set_double(&setpoint.data_value.value, 22.0);
    setpoint.data_value.status = OPICUA_STATUS_GOOD;
    setpoint.data_type = opicua_make_numeric_id(0, 11);
    setpoint.value_rank = -1;
    strcpy(setpoint.browse_name.name, "Setpoint");
    strcpy(setpoint.display_name.text, "Setpoint");
    opicua_address_space_add_node(&as, &setpoint);
    opicua_address_space_add_reference(&as, &plc1.node_id,
        &setpoint.node_id, &comp_id, true);

    /* Status Variable */
    opicua_node_t status;
    memset(&status, 0, sizeof(status));
    status.node_id = opicua_make_numeric_id(1, 2003);
    status.node_class = OPICUA_NODECLASS_VARIABLE;
    status.has_value = true;
    opicua_variant_set_int32(&status.data_value.value, 1); /* 1=RUNNING */
    status.data_value.status = OPICUA_STATUS_GOOD;
    status.data_type = opicua_make_numeric_id(0, 6); /* Int32 */
    strcpy(status.browse_name.name, "Status");
    strcpy(status.display_name.text, "Status");
    opicua_address_space_add_node(&as, &status);
    opicua_address_space_add_reference(&as, &plc1.node_id,
        &status.node_id, &comp_id, true);

    printf("   Address space: %d nodes, %d references\n",
        opicua_address_space_node_count(&as),
        opicua_address_space_reference_count(&as));

    /* Dump address space */
    char dump_buf[4096];
    opicua_address_space_dump(&as, dump_buf, sizeof(dump_buf));
    printf("%s\n", dump_buf);

    /* -- Part 2: Read Values -- */
    printf("2. Reading node values...\n");

    opicua_read_value_id_t rid;
    memset(&rid, 0, sizeof(rid));
    rid.attribute_id = OPICUA_ATTR_VALUE;

    /* Read Temperature */
    rid.node_id = opicua_make_numeric_id(1, 2001);
    opicua_datavalue_t dv = opicua_address_space_read(&as, &rid);
    double val;
    if (opicua_variant_get_double(&dv.value, &val)) {
        printf("   Temperature: %.1f C\n", val);
    }

    /* Read Status */
    rid.node_id = opicua_make_numeric_id(1, 2003);
    dv = opicua_address_space_read(&as, &rid);
    int32_t istat;
    if (opicua_variant_get_int32(&dv.value, &istat)) {
        printf("   Status: %d (%s)\n", istat,
               istat == 1 ? "RUNNING" : "STOPPED");
    }

    /* -- Part 3: Write Value -- */
    printf("3. Writing setpoint...\n");

    opicua_write_value_t wv;
    memset(&wv, 0, sizeof(wv));
    wv.node_id = opicua_make_numeric_id(1, 2002);
    wv.attribute_id = OPICUA_ATTR_VALUE;
    opicua_variant_set_double(&wv.value.value, 25.5);
    opicua_statuscode_t sc = opicua_address_space_write(&as, &wv);
    printf("   Write result: %s\n",
           opicua_status_is_good(sc) ? "GOOD" : "FAILED");

    /* Verify */
    rid.node_id = opicua_make_numeric_id(1, 2002);
    dv = opicua_address_space_read(&as, &rid);
    if (opicua_variant_get_double(&dv.value, &val)) {
        printf("   Setpoint now: %.1f C\n", val);
    }

    /* -- Part 4: Browse -- */
    printf("4. Browsing Objects folder...\n");

    opicua_browse_description_t bdesc;
    memset(&bdesc, 0, sizeof(bdesc));
    bdesc.starting_node = opicua_make_numeric_id(0, 85);
    bdesc.browse_forward = true;

    opicua_browse_response_t resp = opicua_address_space_browse(&as, &bdesc);
    printf("   Browse results: %d\n", resp.count);
    for (int32_t i = 0; i < resp.count; i++) {
        char nid_str[64];
        opicua_nodeid_to_string(&resp.results[i].node_id, nid_str, sizeof(nid_str));
        printf("     [%d] %s (%s)\n", i,
               resp.results[i].display_name.text, nid_str);
    }

    /* -- Part 5: Session Management -- */
    printf("\n5. Session management...\n");

    opicua_server_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.default_session_timeout_ms = 60000.0;
    cfg.allow_anonymous = true;

    opicua_server_t srv;
    opicua_server_init(&srv, &cfg);

    opicua_app_description_t client;
    memset(&client, 0, sizeof(client));
    strcpy(client.application_uri, "urn:example:client");

    opicua_statuscode_t sess_st;
    uint32_t sid = opicua_server_create_session(&srv, &client,
        "ExampleSession", 30000.0, &sess_st);

    if (opicua_status_is_good(sess_st)) {
        printf("   Session created: ID=%u\n", sid);
        sess_st = opicua_server_activate_session(&srv, sid,
            OPICUA_USERTOKEN_ANONYMOUS, NULL, 0);
        printf("   Session activated: %s\n",
               opicua_status_is_good(sess_st) ? "OK" : "FAILED");

        opicua_session_t *s = opicua_server_find_session(&srv, sid);
        if (s) {
            printf("   Session state: %d\n", (int)s->state);
            printf("   Timeout: %.0f ms\n", s->revised_session_timeout_ms);
        }

        opicua_server_close_session(&srv, sid);
        printf("   Session closed\n");
    }

    opicua_server_shutdown(&srv);

    printf("\n=== Server simulation complete ===\n");
    return 0;
}
