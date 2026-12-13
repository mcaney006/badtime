#ifndef BADTIME_SCHEDULER_H
#define BADTIME_SCHEDULER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "clock.h"
#include "score.h"
#include "util.h"
#include "work.h"

#define BT_RUN_CEILING_NS (240ULL * 1000000000ULL) /* 4 minutes */

enum {
        BT_MAX_WORKERS = 2,
        BT_MAX_LATENESS_SAMPLES = 4096,
        BT_DUTY_DEFAULT = 25,
        BT_DUTY_CAP = 50
};

typedef struct bt_worker_stats {
        uint64_t scheduled_windows;
        uint64_t missed_windows;
        uint64_t completed_bursts;
        uint64_t checksum;
        uint64_t worst_burst_overrun_ns;
        uint64_t onset_lateness_ns[BT_MAX_LATENESS_SAMPLES];
        size_t lateness_count;
        uint8_t _pad[BT_CACHELINE];
} bt_worker_stats;

typedef struct bt_run_report {
        uint64_t elapsed_ns;
        uint64_t elapsed_uptime_ns;
        uint64_t scheduled_windows;
        uint64_t missed_windows;
        uint64_t p50_onset_lateness_ns;
        uint64_t p95_onset_lateness_ns;
        uint64_t p99_onset_lateness_ns;
        uint64_t worst_burst_overrun_ns;
        uint64_t wake_latency_ns;
        uint64_t batch_duration_ns;
        size_t unschedulable_notes;
        uint64_t final_checksum;
        int cancelled;
        int suspended;
        int workers;
        double duty;
} bt_run_report;

typedef struct bt_sched_config {
        bt_clock *clock;
        bt_work_fn work;
        void *work_user;
        int workers;
        double duty;
        size_t batch_iters; /* 0 = calibrate */
        volatile int *cancel;
} bt_sched_config;

int bt_scheduler_run(const bt_score *score, const bt_sched_config *cfg,
                     bt_run_report *report);

void bt_report_print(const bt_run_report *r, bool acoustic_unverified);

extern volatile int bt_cancel_flag;
void bt_install_signal_handlers(void);

#endif /* BADTIME_SCHEDULER_H */
