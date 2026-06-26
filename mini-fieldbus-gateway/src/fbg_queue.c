/**
 * @file fbg_queue.c
 * @brief Frame Queue, Token Bucket, Leaky Bucket, Queueing Theory (L3/L4/L5)
 *
 * L3: Circular buffer queue data structure
 * L4: M/M/1, M/D/1, priority queue metrics (Kleinrock)
 * L5: Token bucket rate limiting (RFC 2697), leaky bucket policing
 *
 * Reference: Kleinrock, "Queueing Systems", Vol.1-2
 *            RFC 2697 — Single Rate Three Color Marker
 *            Gross & Harris, "Fundamentals of Queueing Theory"
 */

#include "fbg_queue.h"
#include <string.h>
#include <math.h>

/*===========================================================================
 * L3: Frame Queue — Circular Buffer Implementation
 *===========================================================================*/

void fbg_queue_init(fbg_frame_queue_t *queue, fbg_queue_discipline_t disc,
                     uint32_t max_depth, bool drop_on_full)
{
    if (!queue) return;
    memset(queue, 0, sizeof(*queue));
    queue->discipline  = disc;
    queue->max_depth   = (max_depth > FBG_QUEUE_CAPACITY) ?
                          FBG_QUEUE_CAPACITY : max_depth;
    queue->drop_on_full = drop_on_full;
    queue->head = 0;
    queue->tail = 0;
    queue->count = 0;
    memset(&queue->stats, 0, sizeof(queue->stats));
}

fbg_error_t fbg_queue_enqueue(fbg_frame_queue_t *queue,
                               const fbg_queued_frame_t *frame)
{
    if (!queue || !frame) return FBG_ERR_PARAM_INVALID;
    if (queue->count >= queue->max_depth) {
        if (queue->drop_on_full) {
            /* Drop oldest frame (head) to make room */
            queue->head = (queue->head + 1) % FBG_QUEUE_CAPACITY;
            queue->count--;
            queue->stats.drop_count++;
        } else {
            queue->stats.drop_count++;
            return FBG_ERR_BUFFER_OVERFLOW;
        }
    }

    /* Insert at tail position */
    queue->slots[queue->tail] = *frame;
    queue->slots[queue->tail].valid = true;
    queue->tail = (queue->tail + 1) % FBG_QUEUE_CAPACITY;
    queue->count++;

    /* Update statistics */
    queue->stats.enqueue_count++;
    if (queue->count > queue->stats.max_depth_ever) {
        queue->stats.max_depth_ever = queue->count;
    }

    return FBG_OK;
}

fbg_error_t fbg_queue_dequeue(fbg_frame_queue_t *queue,
                               fbg_queued_frame_t *frame)
{
    if (!queue || !frame) return FBG_ERR_PARAM_INVALID;
    if (queue->count == 0) return FBG_ERR_BUFFER_OVERFLOW;

    if (queue->discipline == FBG_QDISC_FIFO) {
        /* FIFO: take from head */
        *frame = queue->slots[queue->head];
        queue->slots[queue->head].valid = false;
        queue->head = (queue->head + 1) % FBG_QUEUE_CAPACITY;
        queue->count--;
    } else if (queue->discipline == FBG_QDISC_PRIORITY) {
        /* Priority: find highest priority (lowest numerical value) frame */
        uint32_t best_idx = queue->head;
        uint8_t  best_prio = 0xFF;
        uint32_t idx = queue->head;
        for (uint32_t i = 0; i < queue->count; i++) {
            if (queue->slots[idx].valid &&
                queue->slots[idx].priority < best_prio) {
                best_prio = queue->slots[idx].priority;
                best_idx = idx;
            }
            idx = (idx + 1) % FBG_QUEUE_CAPACITY;
        }

        *frame = queue->slots[best_idx];
        queue->slots[best_idx].valid = false;

        /* Compact: shift remaining elements */
        uint32_t next = (best_idx + 1) % FBG_QUEUE_CAPACITY;
        uint32_t write = best_idx;
        for (uint32_t i = 0; i < queue->count - 1; i++) {
            queue->slots[write] = queue->slots[next];
            next = (next + 1) % FBG_QUEUE_CAPACITY;
            write = (write + 1) % FBG_QUEUE_CAPACITY;
        }
        queue->tail = (queue->tail > 0) ? queue->tail - 1 : FBG_QUEUE_CAPACITY - 1;
        queue->count--;
    } else {
        /* EDF and other disciplines: fallback to FIFO */
        *frame = queue->slots[queue->head];
        queue->slots[queue->head].valid = false;
        queue->head = (queue->head + 1) % FBG_QUEUE_CAPACITY;
        queue->count--;
    }

    queue->stats.dequeue_count++;
    return FBG_OK;
}

fbg_error_t fbg_queue_peek(const fbg_frame_queue_t *queue,
                            fbg_queued_frame_t *frame)
{
    if (!queue || !frame) return FBG_ERR_PARAM_INVALID;
    if (queue->count == 0) return FBG_ERR_BUFFER_OVERFLOW;

    *frame = queue->slots[queue->head];
    return FBG_OK;
}

bool fbg_queue_is_empty(const fbg_frame_queue_t *queue)
{
    return queue ? (queue->count == 0) : true;
}

bool fbg_queue_is_full(const fbg_frame_queue_t *queue)
{
    return queue ? (queue->count >= queue->max_depth) : true;
}

uint32_t fbg_queue_depth(const fbg_frame_queue_t *queue)
{
    return queue ? queue->count : 0;
}

void fbg_queue_update_stats(fbg_frame_queue_t *queue, double elapsed_sec)
{
    if (!queue || elapsed_sec <= 0.0) return;

    /* Estimate arrival rate λ = enqueue_count / elapsed_time */
    queue->stats.arrival_rate = (double)queue->stats.enqueue_count / elapsed_sec;

    /* Estimate service rate μ = dequeue_count / elapsed_time */
    queue->stats.service_rate = (double)queue->stats.dequeue_count / elapsed_sec;

    /* Utilization ρ = λ / μ */
    if (queue->stats.service_rate > 0.0) {
        queue->stats.utilization = queue->stats.arrival_rate /
                                    queue->stats.service_rate;
    } else {
        queue->stats.utilization = 0.0;
    }

    /* Average sojourn time via Little''s Law: W = L / λ */
    if (queue->stats.arrival_rate > 0.0) {
        queue->stats.avg_sojourn_us = (double)queue->count /
                                       queue->stats.arrival_rate * 1e6;
    }
}

void fbg_queue_reset(fbg_frame_queue_t *queue)
{
    if (!queue) return;
    queue->head = 0;
    queue->tail = 0;
    queue->count = 0;
    memset(queue->slots, 0, sizeof(queue->slots));
}

void fbg_queue_get_stats(const fbg_frame_queue_t *queue,
                          fbg_queue_stats_t *stats)
{
    if (!queue || !stats) return;
    *stats = queue->stats;
    stats->current_depth = queue->count;
}

/*===========================================================================
 * L5: Token Bucket — Rate Limiting / Traffic Shaping (RFC 2697)
 *
 * Token Bucket algorithm:
 *   - Tokens accumulate at constant rate (CIR = Committed Information Rate)
 *   - Bucket capacity = Committed Burst Size (CBS)
 *   - Each frame consumes tokens equal to its size (or 1 token per frame)
 *   - If insufficient tokens, frame is delayed or marked "excess"
 *
 * Parameters:
 *   rate: tokens per second (CIR)
 *   burst_size: maximum tokens (CBS)
 *
 * Token update: tokens += rate * (now - last_update)
 *               tokens = min(tokens, burst_size)
 *
 * Consumption: if tokens >= needed → tokens -= needed, return true
 *              else → return false (excess/burst)
 *
 * This implements a single-rate two-color marker:
 *   - Conformant: tokens >= frame_size
 *   - Non-conformant: tokens < frame_size
 *===========================================================================*/

void fbg_token_bucket_init(fbg_token_bucket_t *tb, double rate,
                            double burst_size)
{
    if (!tb) return;
    tb->rate       = rate;
    tb->burst_size = burst_size;
    tb->tokens     = burst_size;  /* Start with full bucket */
    tb->last_update = 0.0;
}

bool fbg_token_bucket_consume(fbg_token_bucket_t *tb, double now_sec,
                               uint32_t token_count)
{
    if (!tb || tb->rate <= 0.0) return true;  /* No rate limiting */

    /* Refill tokens based on elapsed time */
    double elapsed = now_sec - tb->last_update;
    if (elapsed > 0.0) {
        tb->tokens += tb->rate * elapsed;
        if (tb->tokens > tb->burst_size) {
            tb->tokens = tb->burst_size;
        }
        tb->last_update = now_sec;
    }

    /* Try to consume tokens */
    if (tb->tokens >= (double)token_count) {
        tb->tokens -= (double)token_count;
        return true;
    }

    return false;  /* Not enough tokens — frame is non-conformant */
}

double fbg_token_bucket_available(const fbg_token_bucket_t *tb, double now_sec)
{
    if (!tb) return 0.0;

    double elapsed = now_sec - tb->last_update;
    double tokens = tb->tokens + tb->rate * elapsed;
    if (tokens > tb->burst_size) tokens = tb->burst_size;
    return tokens;
}

/*===========================================================================
 * L5: Leaky Bucket — Traffic Policing
 *
 * Leaky Bucket algorithm:
 *   - Frames pour in at variable rate (add water)
 *   - Frames leak out at constant rate (drain water)
 *   - If bucket overflows, excess frames are dropped (policing)
 *
 * This enforces a hard maximum rate: output rate ≤ configured rate.
 *
 * Parameters:
 *   rate: output rate (frames per second)
 *   buffer_capacity: maximum water level (frames)
 *
 * Algorithm:
 *   drain: water = max(0, water - rate * elapsed)
 *   add:   if water + amount ≤ capacity → water += amount, return true
 *          else → return false (drop)
 *===========================================================================*/

void fbg_leaky_bucket_init(fbg_leaky_bucket_t *lb, double rate,
                            double buffer_capacity)
{
    if (!lb) return;
    lb->rate            = rate;
    lb->buffer_capacity = buffer_capacity;
    lb->water_level     = 0.0;
    lb->last_drain       = 0.0;
}

bool fbg_leaky_bucket_add(fbg_leaky_bucket_t *lb, double now_sec,
                           double amount)
{
    if (!lb) return true;

    /* Drain water based on elapsed time */
    double elapsed = now_sec - lb->last_drain;
    if (elapsed > 0.0) {
        lb->water_level -= lb->rate * elapsed;
        if (lb->water_level < 0.0) {
            lb->water_level = 0.0;
        }
        lb->last_drain = now_sec;
    }

    /* Check if enough capacity remains */
    if (lb->water_level + amount <= lb->buffer_capacity) {
        lb->water_level += amount;
        return true;
    }

    return false;  /* Overflow — frame is dropped (policed) */
}

double fbg_leaky_bucket_level(const fbg_leaky_bucket_t *lb, double now_sec)
{
    if (!lb) return 0.0;

    double elapsed = now_sec - lb->last_drain;
    double level = lb->water_level - lb->rate * elapsed;
    if (level < 0.0) level = 0.0;
    return level;
}

/*===========================================================================
 * L4: M/M/1 Queue Metrics (Fundamental Queueing Theory)
 *
 * Assumptions:
 *   - Poisson arrival process (memoryless inter-arrival times)
 *   - Exponential service time distribution (memoryless)
 *   - Single server
 *   - Infinite buffer
 *   - FCFS (First-Come-First-Served) discipline
 *
 * Key formulas:
 *   ρ = λ / μ                          (utilization, must be < 1 for stability)
 *   L = ρ / (1 - ρ)                    (avg number in system, Little''s Law)
 *   W = 1 / (μ - λ)                    (avg sojourn time in seconds)
 *   W_q = ρ / (μ - λ)                  (avg waiting time in queue)
 *   P_n = (1 - ρ) * ρ^n               (probability of n in system)
 *   P_overflow = ρ^(K+1)              (blocking probability for buffer size K)
 *
 * The M/M/1 model is the simplest but least accurate for industrial traffic
 * where arrivals are often deterministic (cyclic I/O) rather than Poisson.
 * Use M/D/1 for more accurate fieldbus modeling.
 *===========================================================================*/

fbg_error_t fbg_queue_mm1_metrics(double arrival_rate, double service_rate,
                                   double *avg_queue_len, double *avg_sojourn,
                                   double *utilization)
{
    if (!avg_queue_len || !avg_sojourn || !utilization) {
        return FBG_ERR_PARAM_INVALID;
    }
    if (arrival_rate <= 0.0 || service_rate <= 0.0) {
        return FBG_ERR_PARAM_INVALID;
    }
    if (arrival_rate >= service_rate) {
        /* System unstable */
        *avg_queue_len = INFINITY;
        *avg_sojourn   = INFINITY;
        *utilization   = 1.0;
        return FBG_ERR_GATEWAY_OVERLOAD;
    }

    double rho = arrival_rate / service_rate;
    *utilization = rho;
    *avg_queue_len = rho / (1.0 - rho);  /* L = ρ/(1-ρ) */
    *avg_sojourn   = 1.0 / (service_rate - arrival_rate);  /* W = 1/(μ-λ) */

    return FBG_OK;
}

/*===========================================================================
 * L4: M/D/1 Queue Metrics
 *
 * M/D/1 = Poisson arrivals + Deterministic service time.
 *
 * This is a more realistic model for cyclic fieldbus I/O where
 * frame sizes are fixed and service time is deterministic.
 *
 * Pollaczek-Khinchine (P-K) formula for M/G/1:
 *   L = ρ + (ρ^2 * (1 + C_s^2)) / (2 * (1 - ρ))
 *
 * For M/D/1, service time variance = 0, so C_s^2 = 0:
 *   L = ρ + ρ^2 / (2 * (1 - ρ))
 *   W = (2 - ρ) / (2 * μ * (1 - ρ))
 *   W_q = ρ / (2 * μ * (1 - ρ))
 *
 * Note: M/D/1 avg wait is exactly half of M/M/1 wait for same ρ.
 *       This is because deterministic service eliminates service time variance.
 *===========================================================================*/

fbg_error_t fbg_queue_md1_metrics(double arrival_rate, double service_rate,
                                   double *avg_queue_len, double *avg_sojourn,
                                   double *utilization)
{
    if (!avg_queue_len || !avg_sojourn || !utilization) {
        return FBG_ERR_PARAM_INVALID;
    }
    if (arrival_rate <= 0.0 || service_rate <= 0.0) {
        return FBG_ERR_PARAM_INVALID;
    }
    if (arrival_rate >= service_rate) {
        *avg_queue_len = INFINITY;
        *avg_sojourn   = INFINITY;
        *utilization   = 1.0;
        return FBG_ERR_GATEWAY_OVERLOAD;
    }

    double rho = arrival_rate / service_rate;
    *utilization = rho;

    /* P-K formula for M/D/1: L = ρ + ρ^2 / (2*(1-ρ)) */
    *avg_queue_len = rho + (rho * rho) / (2.0 * (1.0 - rho));

    /* W = (2 - ρ) / (2 * μ * (1 - ρ)) */
    *avg_sojourn = (2.0 - rho) / (2.0 * service_rate * (1.0 - rho));

    return FBG_OK;
}

/*===========================================================================
 * L4: Non-Preemptive Priority Queue Metrics
 *
 * For K priority classes with arrival rates λ_i and service rate μ:
 *
 * Class i experiences lower wait if i has higher priority (smaller index).
 *
 * Average wait time for class k (Cobham''s formula):
 *   W_k = (∑ ρ_i / μ_i) / (2 * (1 - σ_{k-1}) * (1 - σ_k))
 *
 * Where:
 *   ρ_i = λ_i / μ             (utilization of class i)
 *   σ_k = ∑_{i=1}^{k} ρ_i     (cumulative utilization up to class k)
 *   σ_0 = 0
 *
 * Constraint: σ_K < 1 (total utilization must be < 1 for stability)
 *
 * This formula shows that higher-priority traffic experiences
 * significantly lower delay when the system is heavily loaded.
 *===========================================================================*/

fbg_error_t fbg_queue_priority_metrics(const double *arrival_rates,
                                        double service_rate,
                                        uint32_t num_classes,
                                        double *avg_waits)
{
    if (!arrival_rates || !avg_waits) return FBG_ERR_PARAM_INVALID;
    if (num_classes == 0 || num_classes > FBG_PRIO_COUNT) {
        return FBG_ERR_PARAM_INVALID;
    }
    if (service_rate <= 0.0) return FBG_ERR_PARAM_INVALID;

    /* Compute per-class utilization ρ_i */
    double rho[FBG_PRIO_COUNT];
    double rho_total = 0.0;
    for (uint32_t i = 0; i < num_classes; i++) {
        rho[i] = arrival_rates[i] / service_rate;
        rho_total += rho[i];
    }

    if (rho_total >= 1.0) {
        /* System unstable */
        for (uint32_t i = 0; i < num_classes; i++) {
            avg_waits[i] = INFINITY;
        }
        return FBG_ERR_GATEWAY_OVERLOAD;
    }

    /* Compute cumulative utilization σ_k */
    double sigma[FBG_PRIO_COUNT + 1];
    sigma[0] = 0.0;
    for (uint32_t i = 0; i < num_classes; i++) {
        sigma[i + 1] = sigma[i] + rho[i];
    }

    /* Average wait for each class (Cobham''s formula) */
    for (uint32_t k = 0; k < num_classes; k++) {
        /* Sum of second moments: for exponential service, E[S^2] = 2/μ^2 */
        double sum_second_moment = 0.0;
        for (uint32_t i = 0; i < num_classes; i++) {
            sum_second_moment += rho[i] * (2.0 / (service_rate * service_rate));
        }

        double numerator = sum_second_moment / 2.0;
        double denom = (1.0 - sigma[k]) * (1.0 - sigma[k + 1]);

        avg_waits[k] = numerator / denom;
    }

    return FBG_OK;
}
