/**
 * tsn_redundancy.c — IEEE 802.1CB FRER Implementation
 *
 * Frame Replication and Elimination for Reliability.
 * Sequence generation, recovery, duplicate detection,
 * and reliability analysis.
 *
 * Reference: IEEE 802.1CB-2017
 */

#include "tsn_redundancy.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

/* ────────────────────────────────────────────────────────────
 * L2: Talker Replication
 * ──────────────────────────────────────────────────────────── */

void tsn_frer_talker_init(tsn_frer_talker_t *talker, uint64_t stream_id)
{
    if (!talker) return;
    talker->stream_id = stream_id;
    talker->next_sequence_number = 0;
}

uint32_t tsn_frer_next_sequence(tsn_frer_talker_t *talker)
{
    if (!talker) return 0;

    uint32_t seq = talker->next_sequence_number;
    talker->next_sequence_number++;

    /* 32-bit counter wraps at 2^32 (but R-TAG uses lower 16 bits) */
    return seq;
}

/* ────────────────────────────────────────────────────────────
 * L2: Listener Elimination — Individual Recovery Function
 * ──────────────────────────────────────────────────────────── */

void tsn_frer_listener_init(tsn_frer_listener_t *listener,
                             uint64_t stream_id,
                             uint32_t max_lost_tolerance,
                             uint64_t reset_timeout_ns)
{
    if (!listener) return;

    memset(listener, 0, sizeof(tsn_frer_listener_t));
    listener->stream_id = stream_id;
    listener->history_head = 0;
    listener->history_count = 0;
    listener->next_expected_seq = 0;
    listener->max_lost_tolerance = max_lost_tolerance;
    listener->reset_timeout_ns = reset_timeout_ns;
    listener->passed_count = 0;
    listener->eliminated_count = 0;
    listener->lost_count = 0;
}

bool tsn_frer_process_frame(tsn_frer_listener_t *listener,
                             uint32_t sequence_number,
                             const tsn_timestamp_t *arrival_time)
{
    if (!listener || !arrival_time) return false;

    uint16_t seq16 = (uint16_t)(sequence_number & TSN_FRER_SEQ_MASK);
    uint16_t expected16 = (uint16_t)(listener->next_expected_seq & TSN_FRER_SEQ_MASK);

    /* Case 1: sequence == next_expected → pass */
    if (seq16 == expected16) {
        listener->next_expected_seq++;
        listener->passed_count++;
        listener->last_pass_time = *arrival_time;

        /* Flush any contiguous frames from history */
        /* (simplified: just advance past buffered) */
        return true;
    }

    /* Case 2: sequence in future window → buffer */
    else if (tsn_frer_seq_in_window(seq16, expected16,
                                     (uint16_t)TSN_FRER_HISTORY_LEN)) {
        /* Buffer for later reordering */
        tsn_frer_history_insert(listener, sequence_number, arrival_time);
        return false; /* Do not pass yet — wait for reorder */
    }

    /* Case 3: sequence in past → duplicate, eliminate */
    else {
        /* Check if it's within history window (duplicate) or too old */
        if (listener->history_count > 0) {
            /* Could be a duplicate — eliminate */
            listener->eliminated_count++;
        } else {
            /* Too old — eliminate */
            listener->eliminated_count++;
        }
        return false;
    }
}

void tsn_frer_sequence_reset(tsn_frer_listener_t *listener,
                              uint32_t reset_count)
{
    if (!listener) return;

    listener->next_expected_seq += reset_count;
    listener->lost_count += reset_count;
    listener->history_head = 0;
    listener->history_count = 0;
}

void tsn_frer_get_stats(const tsn_frer_listener_t *listener,
                         uint32_t *passed, uint32_t *eliminated,
                         uint32_t *lost)
{
    if (!listener) {
        if (passed) *passed = 0;
        if (eliminated) *eliminated = 0;
        if (lost) *lost = 0;
        return;
    }
    if (passed) *passed = listener->passed_count;
    if (eliminated) *eliminated = listener->eliminated_count;
    if (lost) *lost = listener->lost_count;
}

/* ────────────────────────────────────────────────────────────
 * L3: 16-bit Sequence Number Arithmetic (RFC 1982)
 * ──────────────────────────────────────────────────────────── */

int tsn_frer_seq_cmp16(uint16_t a, uint16_t b)
{
    /* RFC 1982 Serial Number Arithmetic:
     *   s1 < s2 iff (s1 < s2 and s2 - s1 < 2^(SERIAL_BITS-1))
     *               or (s1 > s2 and s1 - s2 > 2^(SERIAL_BITS-1))
     */
    if (a == b) return 0;

    if (a < b) {
        return ((b - a) < 32768) ? -1 : 1;
    } else {
        return ((a - b) > 32768) ? -1 : 1;
    }
}

bool tsn_frer_seq_in_window(uint16_t seq, uint16_t next_expected,
                             uint16_t window_size)
{
    /* seq is in window if next_expected <= seq < next_expected + window_size
     * with 16-bit wrap. This means seq is "newer" or equal in sequence space
     * but not too far ahead. */

    if (seq == next_expected) return true;

    if (tsn_frer_seq_cmp16(seq, next_expected) <= 0) {
        return false; /* seq is older than or equal to next_expected */
    }

    uint16_t dist = tsn_frer_seq_distance(next_expected, seq);
    return (dist <= window_size);
}

uint16_t tsn_frer_seq_distance(uint16_t from, uint16_t to)
{
    /* Forward distance in 16-bit wrapping space */
    if (to >= from) {
        return to - from;
    } else {
        /* Wrap: distance = (65536 - from) + to */
        return (uint16_t)((65536UL - from) + to);
    }
}

/* ────────────────────────────────────────────────────────────
 * L4: Seamless Redundancy Reliability Theorem
 * ──────────────────────────────────────────────────────────── */

uint8_t tsn_frer_replicas_for_reliability(double p_loss,
                                           double reliability_target)
{
    if (p_loss <= 0.0) return 1;
    if (p_loss >= 1.0) return 255; /* Impossible */
    if (reliability_target <= 0.0) return 0;
    if (reliability_target >= 1.0) reliability_target = 0.999999;

    /* R = 1 - p^n → n = log(1 - R) / log(p) */
    double n = log(1.0 - reliability_target) / log(p_loss);
    uint8_t result = (uint8_t)ceil(n);
    return (result < 1) ? 1 : result;
}

double tsn_frer_recovery_probability(double p_loss, uint8_t num_replicas)
{
    if (num_replicas == 0) return 0.0;
    if (p_loss <= 0.0) return 1.0;
    if (p_loss >= 1.0) return 0.0;

    return 1.0 - pow(p_loss, (double)num_replicas);
}

double tsn_frer_mtbf(double p_loss, uint8_t num_replicas,
                      double frame_rate_hz)
{
    if (frame_rate_hz <= 0.0) return INFINITY;

    double unreliability = pow(p_loss, (double)num_replicas);
    if (unreliability <= 0.0) return INFINITY;

    return 1.0 / (unreliability * frame_rate_hz);
}

/* ────────────────────────────────────────────────────────────
 * L5: Sequence Recovery Algorithms
 * ──────────────────────────────────────────────────────────── */

void tsn_frer_history_insert(tsn_frer_listener_t *listener,
                              uint32_t seq, const tsn_timestamp_t *ts)
{
    if (!listener || !ts) return;

    /* Insert into circular buffer at head */
    tsn_frer_seq_entry_t *entry = &listener->history[listener->history_head];
    entry->sequence_number = seq;
    entry->arrival_time = *ts;
    entry->received = true;

    listener->history_head = (listener->history_head + 1) % TSN_FRER_HISTORY_LEN;
    if (listener->history_count < TSN_FRER_HISTORY_LEN) {
        listener->history_count++;
    }
}

int tsn_frer_history_find(const tsn_frer_listener_t *listener,
                           uint32_t seq)
{
    if (!listener || listener->history_count == 0) return -1;

    uint32_t i;
    uint32_t idx;
    for (i = 0; i < listener->history_count; i++) {
        /* Search backwards from head */
        idx = (listener->history_head + TSN_FRER_HISTORY_LEN - 1 - i) %
              TSN_FRER_HISTORY_LEN;
        if (listener->history[idx].sequence_number == seq &&
            listener->history[idx].received) {
            return (int)idx;
        }
    }
    return -1;
}

uint32_t tsn_frer_flush_contiguous(tsn_frer_listener_t *listener,
                                    uint32_t *output_seqs,
                                    uint32_t max_output)
{
    if (!listener || !output_seqs || max_output == 0) return 0;

    uint32_t flushed = 0;
    uint32_t next = listener->next_expected_seq;

    while (flushed < max_output) {
        int found = tsn_frer_history_find(listener, next);
        if (found < 0) break;

        /* Mark as consumed */
        listener->history[found].received = false;
        output_seqs[flushed] = next;
        flushed++;
        next++;
    }

    listener->next_expected_seq = next;
    listener->passed_count += flushed;
    return flushed;
}

uint32_t tsn_frer_timeout_check(tsn_frer_listener_t *listener,
                                 const tsn_timestamp_t *current_time)
{
    if (!listener || !current_time) return 0;

    /* Check if the last received frame is too old */
    if (listener->passed_count == 0 && listener->history_count == 0) {
        return 0;
    }

    int64_t elapsed = tsn_timestamp_diff_ns(current_time,
                                             &listener->last_pass_time);
    if (elapsed > (int64_t)listener->reset_timeout_ns) {
        /* Timeout: advance past gap */
        uint32_t gap = listener->history_count; /* All buffered */
        listener->next_expected_seq += gap;
        listener->lost_count += gap;
        listener->history_head = 0;
        listener->history_count = 0;
        listener->last_pass_time = *current_time;
        return gap;
    }

    return 0;
}

/* ────────────────────────────────────────────────────────────
 * FRER Stream Management
 * ──────────────────────────────────────────────────────────── */

void tsn_frer_stream_init(tsn_frer_stream_t *stream,
                           uint64_t stream_id,
                           uint32_t max_lost_tolerance,
                           uint64_t reset_timeout_ns)
{
    if (!stream) return;

    memset(stream, 0, sizeof(tsn_frer_stream_t));
    tsn_frer_talker_init(&stream->talker, stream_id);
    tsn_frer_listener_init(&stream->listener, stream_id,
                            max_lost_tolerance, reset_timeout_ns);
    stream->active = true;
}
