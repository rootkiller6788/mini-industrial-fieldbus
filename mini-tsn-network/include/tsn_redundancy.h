/**
 * tsn_redundancy.h — IEEE 802.1CB Frame Replication & Elimination
 *
 * Implements FRER (Frame Replication and Elimination for Reliability)
 * for seamless redundancy in TSN networks.
 *
 * Knowledge Coverage:
 *   L1: Sequence number, sequence history, recovery functions
 *   L2: Replication at talker, elimination at listener
 *   L3: Sequence number arithmetic modulo 65536
 *   L4: Seamless redundancy theorem — failure recovery ≤ 1 lost frame
 *   L5: Individual Recovery Function (sequence history + timer)
 *   L6: FRER sequence recovery problem
 *
 * Reference: IEEE 802.1CB-2017
 */

#ifndef TSN_REDUNDANCY_H
#define TSN_REDUNDANCY_H

#include "tsn_core.h"
#include <stdint.h>

/* ────────────────────────────────────────────────────────────
 * L1: FRER Data Structures
 * ──────────────────────────────────────────────────────────── */

/** FRER sequence number arithmetic (16-bit wrapping) */
#define TSN_FRER_SEQ_WRAP   65536
#define TSN_FRER_SEQ_MASK   0xFFFF

/** Sequence recovery history entry */
typedef struct {
    uint32_t         sequence_number;
    tsn_timestamp_t  arrival_time;
    bool             received;
} tsn_frer_seq_entry_t;

/** FRER Sequence Generation state (talker side) */
typedef struct {
    uint64_t stream_id;
    uint32_t next_sequence_number;  /* Monotonically increasing */
} tsn_frer_talker_t;

/** FRER Sequence Recovery state (listener side) */
#define TSN_FRER_HISTORY_LEN 256  /* Per 802.1CB, typical window */

typedef struct {
    uint64_t            stream_id;
    tsn_frer_seq_entry_t history[TSN_FRER_HISTORY_LEN];
    uint32_t            history_head;        /* Index of newest entry */
    uint32_t            history_count;       /* Number of valid entries */
    uint32_t            next_expected_seq;   /* Next expected sequence number */
    uint32_t            max_lost_tolerance;  /* Max consecutive losses tolerated */
    uint64_t            reset_timeout_ns;    /* History reset timeout */
    tsn_timestamp_t     last_pass_time;     /* Last successful pass time */
    uint32_t            passed_count;        /* Count of passed frames */
    uint32_t            eliminated_count;    /* Count of duplicate eliminations */
    uint32_t            lost_count;          /* Count of frames deemed lost */
} tsn_frer_listener_t;

/** FRER compound stream (one recovery per stream) */
typedef struct {
    tsn_frer_talker_t   talker;
    tsn_frer_listener_t listener;
    bool                active;
} tsn_frer_stream_t;

/* ────────────────────────────────────────────────────────────
 * L2: Replication & Elimination Functions
 * ──────────────────────────────────────────────────────────── */

/**
 * Initialize a FRER talker for a stream.
 */
void tsn_frer_talker_init(tsn_frer_talker_t *talker, uint64_t stream_id);

/**
 * Generate next sequence number (talker side).
 * Increments the internal counter and returns the new value.
 * Wraps at 2^32 (but only lower 16 bits used in R-TAG).
 *
 * @return Next sequence number (lower 16 bits = R-TAG value)
 */
uint32_t tsn_frer_next_sequence(tsn_frer_talker_t *talker);

/**
 * Initialize a FRER listener for a stream.
 */
void tsn_frer_listener_init(tsn_frer_listener_t *listener,
                            uint64_t stream_id,
                            uint32_t max_lost_tolerance,
                            uint64_t reset_timeout_ns);

/**
 * Process an incoming frame at the listener.
 * Implements the Individual Recovery Function (802.1CB §7.4):
 *   1. If sequence_number == next_expected: pass frame, increment
 *   2. If sequence_number > next_expected but in history window:
 *      buffer frame, do not pass yet
 *   3. If sequence_number is a duplicate (< next_expected and
 *      within history window): eliminate frame
 *   4. If sequence_number too old: eliminate frame
 *   5. After passing, check history for next contiguous sequence
 *
 * @return true if frame should be passed, false if eliminated
 */
bool tsn_frer_process_frame(tsn_frer_listener_t *listener,
                            uint32_t sequence_number,
                            const tsn_timestamp_t *arrival_time);

/**
 * Sequence reset: move next_expected forward by reset_count.
 * Used on timeout when frames are deemed permanently lost.
 */
void tsn_frer_sequence_reset(tsn_frer_listener_t *listener,
                             uint32_t reset_count);

/**
 * Get FRER statistics: passed/eliminated/lost counts.
 */
void tsn_frer_get_stats(const tsn_frer_listener_t *listener,
                        uint32_t *passed, uint32_t *eliminated,
                        uint32_t *lost);

/* ────────────────────────────────────────────────────────────
 * L3: Sequence Number Arithmetic (16-bit modulo)
 * ──────────────────────────────────────────────────────────── */

/**
 * Compare two 16-bit sequence numbers with wrap-around.
 * Returns:
 *   < 0 if a < b (a is older)
 *   = 0 if a == b
 *   > 0 if a > b (a is newer)
 *
 * 16-bit sequence comparison per RFC 1982 (Serial Number Arithmetic):
 *   s1 < s2 if (s1 < s2 and s2 - s1 < 32768) or
 *              (s1 > s2 and s1 - s2 > 32768)
 */
int tsn_frer_seq_cmp16(uint16_t a, uint16_t b);

/**
 * Check if a sequence number is within the recovery window.
 * seq is in window if: next_expected <= seq < next_expected + window_size
 * (with 16-bit wrap-around)
 */
bool tsn_frer_seq_in_window(uint16_t seq, uint16_t next_expected,
                            uint16_t window_size);

/**
 * Compute the distance between two 16-bit sequence numbers.
 * Distance from `from` to `to` (forward direction).
 */
uint16_t tsn_frer_seq_distance(uint16_t from, uint16_t to);

/* ────────────────────────────────────────────────────────────
 * L4: Seamless Redundancy Theorem
 * ──────────────────────────────────────────────────────────── */

/**
 * Calculate the number of replicas needed for a given reliability target.
 *
 * Theorem (FRER reliability):
 * For n independent paths, each with packet loss probability p,
 * the probability that all replicas are lost is p^n.
 * The reliability is R = 1 - p^n.
 *
 * To achieve target reliability R_target, the minimum number of
 * replicas is: n = ceil(log(1 - R_target) / log(p))
 *
 * @param p_loss         Per-path packet loss probability [0, 1]
 * @param reliability_target Target end-to-end reliability [0, 1]
 * @return               Minimum number of replicas needed
 */
uint8_t tsn_frer_replicas_for_reliability(double p_loss,
                                          double reliability_target);

/**
 * Compute the recovery probability with the given number of replicas.
 * R = 1 - p^n
 */
double tsn_frer_recovery_probability(double p_loss, uint8_t num_replicas);

/**
 * Compute the mean time between undetected failures.
 * This is the inverse of (1 - R) times the frame rate:
 *   MTBF = 1 / ((1 - R) * frame_rate)
 */
double tsn_frer_mtbf(double p_loss, uint8_t num_replicas,
                     double frame_rate_hz);

/* ────────────────────────────────────────────────────────────
 * L5: Sequence Recovery Algorithms
 * ──────────────────────────────────────────────────────────── */

/**
 * Insert a sequence entry into the recovery history buffer.
 * Maintains the ordered circular buffer.
 */
void tsn_frer_history_insert(tsn_frer_listener_t *listener,
                             uint32_t seq, const tsn_timestamp_t *ts);

/**
 * Search the history for a sequence number.
 * @return index into history, or -1 if not found
 */
int tsn_frer_history_find(const tsn_frer_listener_t *listener,
                          uint32_t seq);

/**
 * Flush contiguous sequences from history to output.
 * After frame N is passed, check if N+1, N+2, ... are already
 * in the history buffer (previously buffered out of order).
 * Pass all contiguous frames.
 *
 * @param listener      Listener state
 * @param output_seqs   Output array of passed sequence numbers
 * @param max_output    Max entries to output
 * @return              Number of frames flushed
 */
uint32_t tsn_frer_flush_contiguous(tsn_frer_listener_t *listener,
                                   uint32_t *output_seqs,
                                   uint32_t max_output);

/**
 * Check for timeout and advance the expected sequence if needed.
 * If a gap exists for longer than reset_timeout_ns, assume the
 * missing frames are permanently lost and advance next_expected.
 *
 * @param listener       Listener state
 * @param current_time   Current time
 * @return               Number of frames that timed out
 */
uint32_t tsn_frer_timeout_check(tsn_frer_listener_t *listener,
                                const tsn_timestamp_t *current_time);

/**
 * Initialize a complete FRER stream (talker + listener pair).
 */
void tsn_frer_stream_init(tsn_frer_stream_t *stream,
                          uint64_t stream_id,
                          uint32_t max_lost_tolerance,
                          uint64_t reset_timeout_ns);

#endif /* TSN_REDUNDANCY_H */
