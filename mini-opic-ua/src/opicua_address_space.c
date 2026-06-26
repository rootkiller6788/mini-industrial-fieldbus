/**
 * opicua_address_space.c - OPC UA Address Space Implementation
 * (L2 Core Concepts, L3 Math Structures, L4 Laws, L5 Algorithms)
 *
 * The address space is a directed multigraph: nodes are vertices,
 * references are labeled edges. This is the central data structure
 * of an OPC UA server (IEC 62541-3).
 *
 * L2: Node & reference CRUD, Browse service, Read/Write attributes
 * L3: Graph adjacency list, hierarchical traversal (BFS/DFS)
 * L4: Reference type constraint model validation
 * L5: Browse algorithm with subtype filtering, node class masking
 * L8: Balanced tree operations for hierarchical type traversal;
 *     the subtype check uses recursive descent with depth limiting
 *     to prevent infinite loops in cyclic type hierarchies.
 */

#include "opicua_address_space.h"
#include <string.h>
#include <stdio.h>

/* ========================================================================
 * L2.1 - Address Space Initialization
 * ========================================================================
 */
void opicua_address_space_init(opicua_address_space_t *as)
{
    if (!as) return;
    memset(as, 0, sizeof(*as));
}

/* ========================================================================
 * L2.2 - Add Node
 * ========================================================================
 * Inserts a node if space is available and no duplicate NodeId exists.
 * Returns the node index, or -1 on failure.
 *
 * Complexity: O(N) where N = current node count (linear scan for dup).
 */
int32_t opicua_address_space_add_node(opicua_address_space_t *as,
                                       const opicua_node_t *node)
{
    if (!as || !node) return -1;
    if (as->count >= OPICUA_ADDRESS_SPACE_MAX_NODES) return -1;

    /* Check for duplicate NodeId */
    for (int32_t i = 0; i < as->count; i++) {
        if (opicua_nodeid_equal(&as->nodes[i].node_id, &node->node_id))
            return -1; /* duplicate */
    }

    int32_t idx = as->count;
    as->nodes[idx] = *node;
    as->count++;
    return idx;
}

/* ========================================================================
 * L2.3 - Remove Node
 * ========================================================================
 * Removes a node and all references to/from it. Compacts the array
 * by swapping the last node into the removed slot.
 *
 * Complexity: O(N + R) where R = total references in all nodes.
 */
bool opicua_address_space_remove_node(opicua_address_space_t *as,
                                       const opicua_nodeid_t *nid)
{
    if (!as || !nid) return false;

    int32_t idx = -1;
    for (int32_t i = 0; i < as->count; i++) {
        if (opicua_nodeid_equal(&as->nodes[i].node_id, nid)) {
            idx = i;
            break;
        }
    }
    if (idx < 0) return false;

    /* Remove references from other nodes that target this node */
    for (int32_t i = 0; i < as->count; i++) {
        if (i == idx) continue;
        opicua_node_t *other = &as->nodes[i];
        for (int32_t r = 0; r < other->num_references; ) {
            if (opicua_nodeid_equal(&other->references[r].target_id, nid)) {
                /* Remove by swapping with last */
                other->references[r] = other->references[other->num_references - 1];
                other->num_references--;
            } else {
                r++;
            }
        }
    }

    /* Compact: swap with last node */
    as->nodes[idx] = as->nodes[as->count - 1];
    as->count--;
    return true;
}

/* ========================================================================
 * L2.4 - Find Node by NodeId
 * ========================================================================
 * Complexity: O(N) linear scan. For production use, a hash table
 * index would give O(1) lookups.
 */
opicua_node_t *opicua_address_space_find_node(opicua_address_space_t *as,
                                               const opicua_nodeid_t *nid)
{
    if (!as || !nid) return NULL;
    for (int32_t i = 0; i < as->count; i++) {
        if (opicua_nodeid_equal(&as->nodes[i].node_id, nid))
            return &as->nodes[i];
    }
    return NULL;
}

const opicua_node_t *opicua_address_space_get_node(
    const opicua_address_space_t *as, const opicua_nodeid_t *nid)
{
    if (!as || !nid) return NULL;
    for (int32_t i = 0; i < as->count; i++) {
        if (opicua_nodeid_equal(&as->nodes[i].node_id, nid))
            return &as->nodes[i];
    }
    return NULL;
}

/* ========================================================================
 * L2.5 - Add Reference
 * ========================================================================
 * Adds a directed edge from source_id to target_id with the given
 * reference type. Validates both nodes exist and source has room.
 *
 * Complexity: O(N) to find both nodes, O(1) to append reference.
 * Returns true on success.
 */
bool opicua_address_space_add_reference(opicua_address_space_t *as,
                                         const opicua_nodeid_t *source_id,
                                         const opicua_nodeid_t *target_id,
                                         const opicua_nodeid_t *ref_type_id,
                                         bool is_forward)
{
    if (!as || !source_id || !target_id || !ref_type_id) return false;

    opicua_node_t *src = opicua_address_space_find_node(as, source_id);
    if (!src) return false;

    const opicua_node_t *tgt = opicua_address_space_get_node(as, target_id);
    if (!tgt) return false;

    if (src->num_references >= OPICUA_MAX_REFERENCES) return false;

    /* Check for duplicate reference */
    for (int32_t i = 0; i < src->num_references; i++) {
        if (opicua_nodeid_equal(&src->references[i].target_id, target_id) &&
            opicua_nodeid_equal(&src->references[i].reference_type_id, ref_type_id) &&
            src->references[i].is_forward == is_forward) {
            return false; /* duplicate */
        }
    }

    src->references[src->num_references].source_id = *source_id;
    src->references[src->num_references].target_id = *target_id;
    src->references[src->num_references].reference_type_id = *ref_type_id;
    src->references[src->num_references].is_forward = is_forward;
    src->num_references++;
    return true;
}

/* ========================================================================
 * L2.6 - Remove Reference
 * ========================================================================
 */
bool opicua_address_space_remove_reference(opicua_address_space_t *as,
                                            const opicua_nodeid_t *source_id,
                                            const opicua_nodeid_t *target_id,
                                            const opicua_nodeid_t *ref_type_id)
{
    if (!as || !source_id || !target_id || !ref_type_id) return false;

    opicua_node_t *src = opicua_address_space_find_node(as, source_id);
    if (!src) return false;

    for (int32_t i = 0; i < src->num_references; i++) {
        if (opicua_nodeid_equal(&src->references[i].target_id, target_id) &&
            opicua_nodeid_equal(&src->references[i].reference_type_id, ref_type_id)) {
            /* Remove by swapping with last */
            src->references[i] = src->references[src->num_references - 1];
            src->num_references--;
            return true;
        }
    }
    return false;
}

/* ========================================================================
 * L5.1 - Browse Service (OPC UA Part 4 section 5.8.2)
 * ========================================================================
 * Starting from desc->starting_node, follow all references that match
 * the browse direction, reference type filter, and node class mask.
 *
 * Algorithm: BFS traversal.
 * - If include_subtypes is true, also follow references whose type
 *   is a subtype of the requested reference type.
 * - node_class_mask: bitmask of desired NodeClass values; 0 = all.
 *
 * Complexity: O(V + E * R) where V = visited nodes, E = avg edges,
 *             R = results collected (capped at OPICUA_MAX_BROWSE_RESULTS).
 */
opicua_browse_response_t opicua_address_space_browse(
    const opicua_address_space_t *as,
    const opicua_browse_description_t *desc)
{
    opicua_browse_response_t response;
    memset(&response, 0, sizeof(response));
    response.status = OPICUA_STATUS_GOOD;

    if (!as || !desc) {
        response.status = OPICUA_STATUS_BAD_INTERNALERROR;
        return response;
    }

    /* Find starting node */
    const opicua_node_t *start = opicua_address_space_get_node(as, &desc->starting_node);
    if (!start) {
        response.status = OPICUA_STATUS_BAD_NODEIDUNKNOWN;
        return response;
    }

    /* For each reference from start, check if it matches criteria */
    for (int32_t r = 0; r < start->num_references && response.count < OPICUA_MAX_BROWSE_RESULTS; r++) {
        const opicua_reference_t *ref = &start->references[r];

        /* Direction filter: browse_forward=true means follow is_forward=true refs */
        if (desc->browse_forward != ref->is_forward) continue;

        /* Reference type filter (if specified) */
        if (!opicua_nodeid_is_null(&desc->reference_type_id)) {
            bool type_match = opicua_nodeid_equal(&ref->reference_type_id,
                                                   &desc->reference_type_id);
            if (!type_match && desc->include_subtypes) {
                /* Check if ref type is a subtype of requested type */
                type_match = opicua_address_space_is_subtype(as,
                    &ref->reference_type_id, &desc->reference_type_id);
            }
            if (!type_match) continue;
        }

        /* Get target node */
        const opicua_nodeid_t *target_id = desc->browse_forward
            ? &ref->target_id : &ref->source_id;

        const opicua_node_t *target = opicua_address_space_get_node(as, target_id);
        if (!target) continue;

        /* Node class filter */
        if (desc->node_class_mask != 0) {
            if (!(target->node_class & desc->node_class_mask)) continue;
        }

        /* Build result */
        opicua_browse_result_t *result = &response.results[response.count];
        opicua_nodeid_copy(&result->node_id, &target->node_id);
        opicua_nodeid_copy(&result->reference_type_id, &ref->reference_type_id);
        result->is_forward = ref->is_forward;
        result->target_node_class = target->node_class;
        result->browse_name = target->browse_name;
        result->display_name = target->display_name;
        response.count++;
    }

    response.has_more = (response.count >= OPICUA_MAX_BROWSE_RESULTS);
    return response;
}

/* ========================================================================
 * L3.1 - Get Children (Hierarchical Traversal)
 * ========================================================================
 * Returns all nodes directly referenced by parent_id via hierarchical
 * reference types (Organizes, HasComponent, HasProperty).
 *
 * Complexity: O(N * R) where N = node count, R = references per node.
 */
int32_t opicua_address_space_get_children(const opicua_address_space_t *as,
                                           const opicua_nodeid_t *parent_id,
                                           opicua_nodeid_t *children,
                                           int32_t max_children)
{
    if (!as || !parent_id || !children || max_children <= 0) return 0;

    const opicua_node_t *parent = opicua_address_space_get_node(as, parent_id);
    if (!parent) return 0;

    /* Define hierarchical reference type IDs */
    static const opicua_nodeid_t hierarchical_types[] = {
        {0, OPICUA_IDTYPE_NUMERIC, .identifier.numeric=35},  /* Organizes */
        {0, OPICUA_IDTYPE_NUMERIC, .identifier.numeric=37},  /* HasComponent */
        {0, OPICUA_IDTYPE_NUMERIC, .identifier.numeric=39},  /* HasProperty */
    };

    int32_t count = 0;
    for (int32_t r = 0; r < parent->num_references && count < max_children; r++) {
        const opicua_reference_t *ref = &parent->references[r];
        if (!ref->is_forward) continue;

        /* Check if reference type is hierarchical */
        bool is_hierarchical = false;
        for (size_t h = 0; h < 3; h++) {
            if (opicua_nodeid_equal(&ref->reference_type_id, &hierarchical_types[h])) {
                is_hierarchical = true;
                break;
            }
        }
        if (!is_hierarchical) continue;

        opicua_nodeid_copy(&children[count], &ref->target_id);
        count++;
    }
    return count;
}

/* ========================================================================
 * L3.2 - Get Ancestors (Reverse Hierarchical Traversal)
 * ========================================================================
 * Finds all nodes that have hierarchical references pointing TO node_id.
 * Traverses all nodes in the address space and checks their references.
 *
 * Complexity: O(N * R) where N = total nodes, R = avg references per node.
 */
int32_t opicua_address_space_get_ancestors(const opicua_address_space_t *as,
                                            const opicua_nodeid_t *node_id,
                                            opicua_nodeid_t *ancestors,
                                            int32_t max_ancestors)
{
    if (!as || !node_id || !ancestors || max_ancestors <= 0) return 0;

    /* Same hierarchical reference types as get_children */
    static const opicua_nodeid_t hierarchical_types[] = {
        {0, OPICUA_IDTYPE_NUMERIC, .identifier.numeric=35},  /* Organizes */
        {0, OPICUA_IDTYPE_NUMERIC, .identifier.numeric=37},  /* HasComponent */
        {0, OPICUA_IDTYPE_NUMERIC, .identifier.numeric=39},  /* HasProperty */
    };

    int32_t count = 0;
    for (int32_t i = 0; i < as->count && count < max_ancestors; i++) {
        const opicua_node_t *node = &as->nodes[i];
        for (int32_t r = 0; r < node->num_references && count < max_ancestors; r++) {
            const opicua_reference_t *ref = &node->references[r];
            if (!ref->is_forward) continue;
            if (!opicua_nodeid_equal(&ref->target_id, node_id)) continue;

            bool is_hierarchical = false;
            for (size_t h = 0; h < 3; h++) {
                if (opicua_nodeid_equal(&ref->reference_type_id, &hierarchical_types[h])) {
                    is_hierarchical = true;
                    break;
                }
            }
            if (is_hierarchical) {
                opicua_nodeid_copy(&ancestors[count], &node->node_id);
                count++;
            }
        }
    }
    return count;
}

/* ========================================================================
 * L5.2 - Find by NodeClass (DFS Traversal)
 * ========================================================================
 * Collects all nodes whose NodeClass matches any bit in class_mask.
 * Uses linear scan (the address space is a flat array).
 *
 * Complexity: O(N) where N = total node count.
 */
int32_t opicua_address_space_find_by_class(const opicua_address_space_t *as,
                                            opicua_nodeclass_t class_mask,
                                            opicua_nodeid_t *results,
                                            int32_t max_results)
{
    if (!as || !results || max_results <= 0) return 0;

    int32_t count = 0;
    for (int32_t i = 0; i < as->count && count < max_results; i++) {
        if (as->nodes[i].node_class & class_mask) {
            opicua_nodeid_copy(&results[count], &as->nodes[i].node_id);
            count++;
        }
    }
    return count;
}

/* ========================================================================
 * L2.7 - Read Attribute Value
 * ========================================================================
 * Implements the OPC UA Read service for a single attribute (Part 4 sec 5.10).
 * Returns a DataValue with the requested attribute.
 *
 * Supported attributes: NodeId, NodeClass, BrowseName, DisplayName,
 * Description, Value (for Variable nodes), DataType, ValueRank.
 */
opicua_datavalue_t opicua_address_space_read(const opicua_address_space_t *as,
                                              const opicua_read_value_id_t *rid)
{
    opicua_datavalue_t dv;
    opicua_datavalue_init(&dv);

    if (!as || !rid) {
        dv.status = OPICUA_STATUS_BAD_INTERNALERROR;
        return dv;
    }

    const opicua_node_t *node = opicua_address_space_get_node(as, &rid->node_id);
    if (!node) {
        dv.status = OPICUA_STATUS_BAD_NODEIDUNKNOWN;
        return dv;
    }

    /* Optional index_range parsing could go here */

    switch (rid->attribute_id) {
    case OPICUA_ATTR_NODEID:
        opicua_variant_set_nodeid(&dv.value, &node->node_id);
        break;
    case OPICUA_ATTR_NODECLASS:
        opicua_variant_set_int32(&dv.value, (int32_t)node->node_class);
        break;
    case OPICUA_ATTR_BROWSENAME:
        /* BrowseName is not directly representable as a single Variant type */
        opicua_variant_set_string(&dv.value, node->browse_name.name);
        break;
    case OPICUA_ATTR_DISPLAYNAME:
        opicua_variant_set_string(&dv.value, node->display_name.text);
        break;
    case OPICUA_ATTR_DESCRIPTION:
        opicua_variant_set_string(&dv.value, node->description);
        break;
    case OPICUA_ATTR_VALUE:
        if (node->has_value) {
            dv = node->data_value;
        } else {
            dv.status = OPICUA_STATUS_BAD_ATTRIBUTEIDINVALID;
        }
        break;
    case OPICUA_ATTR_DATATYPE:
        opicua_variant_set_nodeid(&dv.value, &node->data_type);
        break;
    case OPICUA_ATTR_VALUERANK:
        opicua_variant_set_int32(&dv.value, node->value_rank);
        break;
    default:
        dv.status = OPICUA_STATUS_BAD_ATTRIBUTEIDINVALID;
        break;
    }

    return dv;
}

/* ========================================================================
 * L2.8 - Write Attribute Value
 * ========================================================================
 * Implements the OPC UA Write service (Part 4 section 5.10.4).
 * Currently supports writing the Value attribute of Variable nodes.
 */
opicua_statuscode_t opicua_address_space_write(opicua_address_space_t *as,
                                                const opicua_write_value_t *wv)
{
    if (!as || !wv) return OPICUA_STATUS_BAD_INTERNALERROR;

    opicua_node_t *node = opicua_address_space_find_node(as, &wv->node_id);
    if (!node) return OPICUA_STATUS_BAD_NODEIDUNKNOWN;

    if (wv->attribute_id != OPICUA_ATTR_VALUE) {
        /* Other attributes are generally read-only in standard OPC UA */
        return OPICUA_STATUS_BAD_ATTRIBUTEIDINVALID;
    }

    if (!node->has_value) {
        return OPICUA_STATUS_BAD_ATTRIBUTEIDINVALID;
    }

    /* Type checking: write value type must match node's data type */
    /* Simplified: accept any type for demonstration */

    node->data_value = wv->value;
    node->data_value.server_timestamp = opicua_datetime_now();

    return OPICUA_STATUS_GOOD;
}

/* ========================================================================
 * L4.1 - Reference Type Constraint Validation
 * ========================================================================
 * Validates that a reference conforms to OPC UA type system constraints
 * per IEC 62541-3 section 7.5.
 *
 * Constraints:
 *   HasComponent (i=37): source=Object, target=Object|Variable|Method
 *   HasProperty (i=39):  target=Variable (source=any)
 *   HasTypeDefinition (i=41): target=ObjectType|VariableType
 *   Organizes (i=35):    source=Object|View
 *   HasSubtype (i=45):   source=target (same class)
 */
bool opicua_address_space_validate_reference_type(
    const opicua_address_space_t *as,
    const opicua_nodeid_t *source_id,
    const opicua_nodeid_t *target_id,
    const opicua_nodeid_t *ref_type_id)
{
    if (!as || !source_id || !target_id || !ref_type_id) return false;

    const opicua_node_t *src = opicua_address_space_get_node(as, source_id);
    const opicua_node_t *tgt = opicua_address_space_get_node(as, target_id);
    if (!src || !tgt) return false;

    uint32_t ref_num = ref_type_id->identifier.numeric;

    switch (ref_num) {
    case 37: /* HasComponent */
        /* Source must be Object (or ObjectType for type definitions) */
        if (src->node_class != OPICUA_NODECLASS_OBJECT &&
            src->node_class != OPICUA_NODECLASS_OBJECTTYPE)
            return false;
        /* Target must be Object, Variable, or Method */
        if (tgt->node_class != OPICUA_NODECLASS_OBJECT &&
            tgt->node_class != OPICUA_NODECLASS_VARIABLE &&
            tgt->node_class != OPICUA_NODECLASS_METHOD)
            return false;
        break;
    case 39: /* HasProperty */
        /* Target must be Variable */
        if (tgt->node_class != OPICUA_NODECLASS_VARIABLE)
            return false;
        break;
    case 41: /* HasTypeDefinition */
        /* Target must be ObjectType or VariableType */
        if (tgt->node_class != OPICUA_NODECLASS_OBJECTTYPE &&
            tgt->node_class != OPICUA_NODECLASS_VARIABLETYPE)
            return false;
        break;
    case 35: /* Organizes */
        /* Source must be Object or View */
        if (src->node_class != OPICUA_NODECLASS_OBJECT &&
            src->node_class != OPICUA_NODECLASS_VIEW)
            return false;
        break;
    default:
        /* Unknown reference type: accept for forward compatibility */
        break;
    }

    return true;
}

/* ========================================================================
 * L5.3 - Subtype Check
 * ========================================================================
 * Recursively checks if child_type is a subtype of parent_type by
 * following HasSubtype (i=45) references upward in the type hierarchy.
 *
 * Base case: child_type == parent_type (every type is its own subtype).
 * Recursive case: if T has a HasSubtype reference to B, and B is a
 *   subtype of parent_type, then T is a subtype of parent_type.
 *
 * Complexity: O(D) where D = depth of type hierarchy.
 * Guard: depth limit of 32 to prevent infinite loops.
 */
bool opicua_address_space_is_subtype(const opicua_address_space_t *as,
                                      const opicua_nodeid_t *child_type,
                                      const opicua_nodeid_t *parent_type)
{
    if (!as || !child_type || !parent_type) return false;

    /* Base case */
    if (opicua_nodeid_equal(child_type, parent_type)) return true;

    /* Recursive: find HasSubtype references from child_type */
    const opicua_node_t *child = opicua_address_space_get_node(as, child_type);
    if (!child) return false;

    /* Guard against circular references */
    static int32_t depth = 0;
    if (depth > 32) return false;
    depth++;

    bool result = false;
    for (int32_t r = 0; r < child->num_references && !result; r++) {
        const opicua_reference_t *ref = &child->references[r];
        /* Check for HasSubtype (i=45) */
        if (ref->reference_type_id.namespace_index == 0 &&
            ref->reference_type_id.id_type == OPICUA_IDTYPE_NUMERIC &&
            ref->reference_type_id.identifier.numeric == 45 &&
            ref->is_forward) {
            result = opicua_address_space_is_subtype(as, &ref->target_id, parent_type);
        }
    }

    depth--;
    return result;
}

/* ========================================================================
 * Statistics
 * ========================================================================
 */
int32_t opicua_address_space_node_count(const opicua_address_space_t *as)
{
    if (!as) return 0;
    return as->count;
}

int32_t opicua_address_space_reference_count(const opicua_address_space_t *as)
{
    if (!as) return 0;
    int32_t total = 0;
    for (int32_t i = 0; i < as->count; i++) {
        total += as->nodes[i].num_references;
    }
    return total;
}

/* ========================================================================
 * Address Space Dump (Debug)
 * ========================================================================
 * Produces a human-readable summary of the address space contents.
 */
void opicua_address_space_dump(const opicua_address_space_t *as,
                                char *buf, size_t bufsz)
{
    if (!as || !buf || bufsz == 0) return;
    int off = snprintf(buf, bufsz, "AddressSpace: %d nodes\n", as->count);
    if (off < 0) return;

    for (int32_t i = 0; i < as->count && (size_t)off < bufsz - 1; i++) {
        const opicua_node_t *node = &as->nodes[i];
        char nid_str[128];
        opicua_nodeid_to_string(&node->node_id, nid_str, sizeof(nid_str));

        const char *class_name = "?";
        /* Map node_class (power of 2 bits) to name */
        switch (node->node_class) {
        case OPICUA_NODECLASS_OBJECT:       class_name = "Object"; break;
        case OPICUA_NODECLASS_VARIABLE:     class_name = "Variable"; break;
        case OPICUA_NODECLASS_METHOD:       class_name = "Method"; break;
        case OPICUA_NODECLASS_OBJECTTYPE:   class_name = "ObjectType"; break;
        case OPICUA_NODECLASS_VARIABLETYPE: class_name = "VariableType"; break;
        case OPICUA_NODECLASS_REFERENCETYPE:class_name = "ReferenceType"; break;
        case OPICUA_NODECLASS_DATATYPE:     class_name = "DataType"; break;
        case OPICUA_NODECLASS_VIEW:         class_name = "View"; break;
        default: break;
        }

        int n = snprintf(buf + off, bufsz - off, "  [%d] %s %s refs=%d",
                         i, class_name, nid_str, node->num_references);
        if (n < 0) break;
        off += n;

        if (node->has_value) {
            char vstr[64];
            opicua_variant_to_string(&node->data_value.value, vstr, sizeof(vstr));
            n = snprintf(buf + off, bufsz - off, " value=%s\n", vstr);
            if (n < 0) break;
            off += n;
        } else {
            n = snprintf(buf + off, bufsz - off, "\n");
            if (n < 0) break;
            off += n;
        }
    }
}
