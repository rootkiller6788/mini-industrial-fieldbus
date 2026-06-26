/**
 * @file fbg_queue.h
 * @brief Frame Queue / Buffer Management with Priority (L3/L4/L5)
 *
 * Implements queuing disciplines for fieldbus gateways:
 *
 * L3 (Math Structures): Queue data structures (FIFO, priority queue, circular buffer)
 * L4 (Fundamental Laws): Little''s Law L = λW, M/M/1 and M/D/1 models
 * L5 (Algorithms):       Priority scheduling, leaky bucket rate limiting,
 *                        token bucket shaping, deadline-aware queuing
 *
 * Queuing theory for industrial gateways:
 *   - Deterministic traffic (cyclic I/O data) → M/D/1 model
 *   - Aperiodic traffic (configuration, alarms) → M/M/1 model
 *   - Real-time traffic → Earliest Deadline First (EDF)
 *   - Rate limiting → Leaky Bucket for traffic shaping
 *
 * Reference: Kleinrock, "Queueing Systems", Vol.1-2
 *            Kurose & Ross, "Computer Networking", Ch.7
 *            IEC 62439 (Industrial network redundancy)
 */

#ifndef FBG_QUEUE_H
#define FBG_QUEUE_H

#include "fbg_core.h"
#include "fbg_frame.h"

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Queue Types (L3: data structures)
 *===========================================================================*/

/** Maximum number of frames that can be queued */
#define FBG_QUEUE_CAPACITY  256

/** Queue discipline (L5: scheduling policy) */
typedef enum {
    FBG_QDISC_FIFO      = 0,  /**< First-In-First-Out (simple, fair) */
    FBG_QDISC_PRIORITY  = 1,  /**< Strict priority: higher priority first */
    FBG_QDISC_WFQ       = 2,  /**< Weighted Fair Queuing (proportional sharing) */
    FBG_QDISC_EDF       = 3,  /**< Earliest Deadline First (real-time) */
    FBG_QDISC_ROUND_ROBIN = 4 /**< Round-Robin (equal time slices per class) */
} fbg_queue_discipline_t;

/** Frame priority levels (L2: industrial priority classes) */
typedef enum {
    FBG_PRIO_URGENT     = 0,  /**< Urgent: safety-related, emergency stop */
    FBG_PRIO_HIGH       = 1,  /**< High: real-time cyclic I/O data */
    FBG_PRIO_NORMAL     = 2,  /**< Normal: acyclic configuration, diagnostics */
    FBG_PRIO_LOW        = 3,  /**< Low: best-effort, logging, monitoring */
    FBG_PRIO_COUNT      = 4
} fbg_priority_t;

/** Queued frame descriptor */
typedef struct {
    uint8_t            data[FBG_MAX_FRAME_SIZE];
    uint16_t           data_len;
    fbg_priority_t     priority;
    fbg_timestamp_t    enqueue_time;
    fbg_timestamp_t    deadline;
    uint8_t            src_port;
    uint8_t            dst_port;
    uint32_t           sequence_number;
    bool               valid;           /**< If false, slot is empty */
} fbg_queued_frame_t;

/** Frame queue statistics */
typedef struct {
    uint32_t  enqueue_count;     /**< Total frames enqueued (all time) */
    uint32_t  dequeue_count;     /**< Total frames dequeued (all time) */
    uint32_t  drop_count;        /**< Total frames dropped (overflow) */
    uint32_t  current_depth;     /**< Current number of frames in queue */
    uint32_t  max_depth_ever;    /**< Peak queue depth observed */
    double    avg_sojourn_us;    /**< Average sojourn time (queue wait + service) */
    double    avg_service_us;    /**< Average service time per frame */
    double    arrival_rate;      /**< Estimated arrival rate λ (fps) */
    double    service_rate;      /**< Estimated service rate μ (fps) */
    double    utilization;       /**< ρ = λ/μ (0.0 to 1.0) */
} fbg_queue_stats_t;

/** Frame queue */
typedef struct {
    fbg_queued_frame_t    slots[FBG_QUEUE_CAPACITY];
    uint32_t              head;          /**< Dequeue position */
    uint32_t              tail;          /**< Enqueue position */
    uint32_t              count;         /**< Current frame count */
    fbg_queue_discipline_t discipline;
    fbg_queue_stats_t     stats;
    uint32_t              max_depth;     /**< Configured max depth (before drop) */
    bool                  drop_on_full;  /**< If true, drop oldest on overflow */
} fbg_frame_queue_t;

/** Token bucket for rate limiting (L5: traffic shaping) */
typedef struct {
    double      rate;           /**< Sustained rate (tokens per second) */
    double      burst_size;     /**< Maximum burst size (tokens) */
    double      tokens;         /**< Current token count */
    double      last_update;    /**< Last token update timestamp (seconds) */
} fbg_token_bucket_t;

/** Leaky bucket for traffic policing (L5: rate enforcement) */
typedef struct {
    double      rate;           /**< Output rate (frames per second) */
    double      buffer_capacity;/**< Bucket capacity (frames) */
    double      water_level;    /**< Current water level */
    double      last_drain;     /**< Last drain time (seconds) */
} fbg_leaky_bucket_t;

/*===========================================================================
 * Queue API (L5: queue algorithms)
 *===========================================================================*/

/** Initialize frame queue with given discipline and depth. O(n). */
void fbg_queue_init(fbg_frame_queue_t *queue, fbg_queue_discipline_t disc,
                     uint32_t max_depth, bool drop_on_full);

/** Enqueue a frame into the queue. Returns FBG_ERR_BUFFER_OVERFLOW if full. O(1). */
fbg_error_t fbg_queue_enqueue(fbg_frame_queue_t *queue,
                               const fbg_queued_frame_t *frame);

/** Dequeue the next frame according to queue discipline. O(1) for FIFO,
 *  O(log n) for priority. Returns FBG_ERR_BUFFER_OVERFLOW if empty. */
fbg_error_t fbg_queue_dequeue(fbg_frame_queue_t *queue,
                               fbg_queued_frame_t *frame);

/** Peek at next frame without removing. O(1). */
fbg_error_t fbg_queue_peek(const fbg_frame_queue_t *queue,
                            fbg_queued_frame_t *frame);

/** Check if queue is empty. O(1). */
bool fbg_queue_is_empty(const fbg_frame_queue_t *queue);

/** Check if queue is full. O(1). */
bool fbg_queue_is_full(const fbg_frame_queue_t *queue);

/** Get current queue depth. O(1). */
uint32_t fbg_queue_depth(const fbg_frame_queue_t *queue);

/** Update queue statistics (call periodically). O(1). */
void fbg_queue_update_stats(fbg_frame_queue_t *queue, double elapsed_sec);

/** Reset queue to empty state. O(1). */
void fbg_queue_reset(fbg_frame_queue_t *queue);

/** Get current queue statistics. O(1). */
void fbg_queue_get_stats(const fbg_frame_queue_t *queue,
                          fbg_queue_stats_t *stats);

/*===========================================================================
 * Token Bucket API (L5: traffic shaping algorithm)
 *===========================================================================*/

/**
 * Initialize token bucket for rate limiting.
 *
 * The token bucket algorithm (L5):
 *   - Tokens are added at constant rate (tokens/sec)
 *   - Bucket has maximum capacity (burst_size)
 *   - Each frame consumes 1 token
 *   - If bucket has enough tokens, frame passes; else it''s delayed/dropped
 *
 * This implements the RFC 2697 single-rate three-color marker.
 *
 * @param tb          Token bucket to initialize
 * @param rate        Token refill rate (tokens/second)
 * @param burst_size  Maximum burst size (tokens)
 *
 * Complexity: O(1)
 * Reference: RFC 2697, "A Single Rate Three Color Marker"
 */
void fbg_token_bucket_init(fbg_token_bucket_t *tb, double rate,
                            double burst_size);

/**
 * Try to consume tokens from the bucket.
 * Returns true if enough tokens available, false otherwise.
 * Updates token count based on elapsed time since last update.
 *
 * Complexity: O(1)
 */
bool fbg_token_bucket_consume(fbg_token_bucket_t *tb, double now_sec,
                               uint32_t token_count);

/**
 * Get number of tokens currently available. O(1).
 */
double fbg_token_bucket_available(const fbg_token_bucket_t *tb, double now_sec);

/*===========================================================================
 * Leaky Bucket API (L5: traffic policing algorithm)
 *===========================================================================*/

/**
 * Initialize leaky bucket for traffic policing.
 *
 * The leaky bucket algorithm (L5):
 *   - Water (frames) flows into bucket at variable rate
 *   - Water leaks out at constant rate
 *   - If bucket overflows, excess frames are dropped (policing)
 *
 * This enforces a hard rate limit: output rate ≤ configured rate.
 *
 * Complexity: O(1)
 */
void fbg_leaky_bucket_init(fbg_leaky_bucket_t *lb, double rate,
                            double buffer_capacity);

/**
 * Try to add water to the leaky bucket.
 * Returns true if accepted (within capacity), false if overflow (dropped).
 *
 * Complexity: O(1)
 */
bool fbg_leaky_bucket_add(fbg_leaky_bucket_t *lb, double now_sec,
                           double amount);

/**
 * Get current water level. O(1).
 */
double fbg_leaky_bucket_level(const fbg_leaky_bucket_t *lb, double now_sec);

/*===========================================================================
 * L4: Queueing Theory Computations
 *===========================================================================*/

/**
 * Compute M/M/1 queue metrics (L4: fundamental queueing theory).
 *
 * Assumptions:
 *   - Poisson arrival process (rate λ)
 *   - Exponential service time distribution (rate μ)
 *   - Single server (the gateway output port)
 *   - Infinite buffer (or bounded with drop analysis)
 *
 * M/M/1 key formulas (L4):
 *   Utilization:        ρ = λ / μ
 *   Avg queue length:   L = ρ / (1 - ρ)       [frames]
 *   Avg sojourn time:   W = 1 / (μ - λ)        [seconds]
 *   Avg wait time:      W_q = ρ / (μ - λ)      [seconds]
 *   P(n frames in sys): P_n = (1 - ρ) * ρ^n
 *   P(overflow):        P_overflow = ρ^(K+1) for buffer size K
 *
 * @param arrival_rate  λ: arrival rate (frames/sec)
 * @param service_rate  μ: service rate (frames/sec)
 * @param avg_queue_len [out] Average number of frames in system
 * @param avg_sojourn   [out] Average time in system (seconds)
 * @param utilization   [out] ρ = λ/μ
 * @return              FBG_OK, or error if λ ≥ μ (system unstable)
 *
 * Complexity: O(1)
 * Reference: Kleinrock, Queueing Systems, Vol.1, Ch.3
 */
fbg_error_t fbg_queue_mm1_metrics(double arrival_rate, double service_rate,
                                   double *avg_queue_len, double *avg_sojourn,
                                   double *utilization);

/**
 * Compute M/D/1 queue metrics (L4: deterministic service time).
 *
 * M/D/1 = Poisson arrivals + Deterministic service time.
 * More realistic for cyclic I/O data in fieldbus where frame sizes are fixed.
 *
 * M/D/1 key formula (L4: Pollaczek-Khinchine):
 *   Avg queue length: L = ρ + ρ^2 / (2 * (1 - ρ))
 *   Avg wait time:    W_q = ρ / (2 * μ * (1 - ρ))
 *   Avg sojourn time: W = (2 - ρ) / (2 * μ * (1 - ρ))
 *
 * Note: M/D/1 has lower average wait time than M/M/1 for same ρ
 *       because deterministic service eliminates service time variance.
 *
 * Complexity: O(1)
 * Reference: Gross & Harris, "Fundamentals of Queueing Theory", Ch.5
 */
fbg_error_t fbg_queue_md1_metrics(double arrival_rate, double service_rate,
                                   double *avg_queue_len, double *avg_sojourn,
                                   double *utilization);

/**
 * Compute priority queue metrics (L4: non-preemptive priority).
 *
 * For K priority classes, class i has arrival rate λ_i and service rate μ_i.
 * Higher priority classes experience lower average wait time.
 *
 * Wait time for class k:
 *   W_k = (∑ ρ_i / μ_i) / (2 * (1 - ∑_{i<k} ρ_i) * (1 - ∑_{i≤k} ρ_i))
 *
 * @param arrival_rates  Array of arrival rates per priority class
 * @param service_rate   μ: service rate (same for all classes in fieldbus)
 * @param num_classes    Number of priority classes
 * @param avg_waits      [out] Average wait time per class (seconds)
 * @return               FBG_OK
 *
 * Complexity: O(K^2)
 * Reference: Kleinrock, Queueing Systems, Vol.2, Ch.3
 */
fbg_error_t fbg_queue_priority_metrics(const double *arrival_rates,
                                        double service_rate,
                                        uint32_t num_classes,
                                        double *avg_waits);

#ifdef __cplusplus
}
#endif

#endif /* FBG_QUEUE_H */
