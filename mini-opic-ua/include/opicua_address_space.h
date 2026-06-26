/**
 * opicua_address_space.h - OPC UA Address Space API (L2 Core Concepts, L3 Math)
 *
 * The address space is the central data structure of an OPC UA server.
 * It is a directed multigraph where nodes are vertices and references
 * are labeled edges. This module implements:
 *
 *   L2: Address space model, node management, reference management
 *   L3: Graph theory (adjacency representation, BFS/DFS traversal)
 *   L4: Reference type constraint model (HasComponent, HasProperty rules)
 *   L5: Browse algorithm, address space graph traversal
 *
 * Reference: IEC 62541-3:2020 "Address Space Model"
 */

#ifndef OPICUA_ADDRESS_SPACE_H
#define OPICUA_ADDRESS_SPACE_H

#include "opicua_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OPICUA_ADDRESS_SPACE_MAX_NODES 512

/* Directed multigraph address space */
typedef struct {
    opicua_node_t nodes[OPICUA_ADDRESS_SPACE_MAX_NODES];
    int32_t count;
} opicua_address_space_t;

/* BrowseResult: OPC UA Part 4 section 7.5 */
#define OPICUA_MAX_BROWSE_RESULTS 64

typedef struct {
    opicua_nodeid_t node_id;
    opicua_nodeid_t reference_type_id;
    bool is_forward;
    opicua_nodeclass_t target_node_class;
    opicua_qualifiedname_t browse_name;
    opicua_localizedtext_t display_name;
} opicua_browse_result_t;

typedef struct {
    opicua_browse_result_t results[OPICUA_MAX_BROWSE_RESULTS];
    int32_t count;
    opicua_statuscode_t status;
    bool has_more;
} opicua_browse_response_t;

/* BrowseDescription: Part 4 section 7.6 */
typedef struct {
    opicua_nodeid_t starting_node;
    opicua_nodeid_t reference_type_id;
    bool include_subtypes;
    uint32_t node_class_mask;
    bool browse_forward;
} opicua_browse_description_t;

/* Attribute IDs: Part 4 section 7.17 */
typedef enum {
    OPICUA_ATTR_NODEID           = 1,
    OPICUA_ATTR_NODECLASS        = 2,
    OPICUA_ATTR_BROWSENAME       = 3,
    OPICUA_ATTR_DISPLAYNAME      = 4,
    OPICUA_ATTR_DESCRIPTION      = 5,
    OPICUA_ATTR_VALUE            = 13,
    OPICUA_ATTR_DATATYPE         = 14,
    OPICUA_ATTR_VALUERANK        = 15,
    OPICUA_ATTR_ACCESSLEVEL      = 16,
    OPICUA_ATTR_USERACCESSLEVEL  = 17,
    OPICUA_ATTR_MINIMUMSAMPLINGINTERVAL = 18,
    OPICUA_ATTR_HISTORIZING      = 19
} opicua_attribute_id_t;

/* ReadValueId / WriteValue */
typedef struct {
    opicua_nodeid_t node_id;
    opicua_attribute_id_t attribute_id;
    char index_range[32];
} opicua_read_value_id_t;

typedef struct {
    opicua_nodeid_t node_id;
    opicua_attribute_id_t attribute_id;
    opicua_datavalue_t value;
} opicua_write_value_t;

/* ---- API ---- */

void opicua_address_space_init(opicua_address_space_t *as);

int32_t opicua_address_space_add_node(opicua_address_space_t *as, const opicua_node_t *node);
bool opicua_address_space_remove_node(opicua_address_space_t *as, const opicua_nodeid_t *nid);
opicua_node_t *opicua_address_space_find_node(opicua_address_space_t *as,
                                               const opicua_nodeid_t *nid);
const opicua_node_t *opicua_address_space_get_node(const opicua_address_space_t *as,
                                                    const opicua_nodeid_t *nid);

bool opicua_address_space_add_reference(opicua_address_space_t *as,
                                         const opicua_nodeid_t *source_id,
                                         const opicua_nodeid_t *target_id,
                                         const opicua_nodeid_t *ref_type_id,
                                         bool is_forward);
bool opicua_address_space_remove_reference(opicua_address_space_t *as,
                                            const opicua_nodeid_t *source_id,
                                            const opicua_nodeid_t *target_id,
                                            const opicua_nodeid_t *ref_type_id);

/* L5.1 - Browse Service: OPC UA Part 4 section 5.8.2
 * Complexity: O(V + E*R) - BFS with depth limit */
opicua_browse_response_t opicua_address_space_browse(
    const opicua_address_space_t *as,
    const opicua_browse_description_t *desc);

/* L3: Directed browse - follow hierarchical references */
int32_t opicua_address_space_get_children(const opicua_address_space_t *as,
                                           const opicua_nodeid_t *parent_id,
                                           opicua_nodeid_t *children,
                                           int32_t max_children);

/* L3: Find ancestors via reverse hierarchical traversal */
int32_t opicua_address_space_get_ancestors(const opicua_address_space_t *as,
                                            const opicua_nodeid_t *node_id,
                                            opicua_nodeid_t *ancestors,
                                            int32_t max_ancestors);

/* L5.2 - Graph traversal: DFS for node class filter */
int32_t opicua_address_space_find_by_class(const opicua_address_space_t *as,
                                            opicua_nodeclass_t class_mask,
                                            opicua_nodeid_t *results,
                                            int32_t max_results);

/* Read/Write attributes */
opicua_datavalue_t opicua_address_space_read(const opicua_address_space_t *as,
                                              const opicua_read_value_id_t *rid);
opicua_statuscode_t opicua_address_space_write(opicua_address_space_t *as,
                                                const opicua_write_value_t *wv);

/* L4.1 - Reference Type Constraint Validation */
bool opicua_address_space_validate_reference_type(
    const opicua_address_space_t *as,
    const opicua_nodeid_t *source_id,
    const opicua_nodeid_t *target_id,
    const opicua_nodeid_t *ref_type_id);

/* L5.3 - Subtype check */
bool opicua_address_space_is_subtype(const opicua_address_space_t *as,
                                      const opicua_nodeid_t *child_type,
                                      const opicua_nodeid_t *parent_type);

int32_t opicua_address_space_node_count(const opicua_address_space_t *as);
int32_t opicua_address_space_reference_count(const opicua_address_space_t *as);
void opicua_address_space_dump(const opicua_address_space_t *as, char *buf, size_t bufsz);

#ifdef __cplusplus
}
#endif

#endif /* OPICUA_ADDRESS_SPACE_H */
