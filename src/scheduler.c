#include "scheduler.h"

#include "util.h"

#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdalign.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

volatile int bt_cancel_flag = 0;

static void bt_on_signal(int sig)
{
        (void)sig;
        bt_cancel_flag = 1;
}

void bt_install_signal_handlers(void)
{
        struct sigaction sa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_handler = bt_on_signal;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = 0;
        sigaction(SIGINT, &sa, NULL);
        sigaction(SIGTERM, &sa, NULL);
}

typedef struct worker_arg {
        bt_clock *clock;
        const bt_score *score;
        bt_work_fn work;
        void *work_user;
        double duty;
        size_t batch_iters;
        volatile int *cancel;
        uint64_t epoch_ticks;
        uint64_t approach_ns;
        bt_worker_stats *stats;
        uint64_t seed;
        int result;
} worker_arg;

/* Period as q + r/den ticks; rem carries so long runs stay within <1 tick. */
typedef struct period_acc {
        uint64_t q;
        uint64_t r;
        uint64_t den;
        uint64_t rem;
        uint64_t edge;
} period_acc;

static int period_init(period_acc *pa, bt_clock *clk, double freq_hz,
                       uint64_t onset_ticks)
{
        uint64_t period_ns;
        uint64_t ticks;
        uint64_t t2;
        uint64_t two_ns;
        double period_ns_f;

        if (freq_hz <= 0.0) {
                return -1;
        }
        period_ns_f = 1e9 / freq_hz;
        if (period_ns_f < 1.0 || period_ns_f > 1e12) {
                return -1;
        }
        period_ns = (uint64_t)(period_ns_f + 0.5);
        if (clk->ns_to_ticks(clk, period_ns, &ticks) != 0 || ticks == 0) {
                return -1;
        }
        two_ns = period_ns * 2ULL;
        if (clk->ns_to_ticks(clk, two_ns, &t2) != 0) {
                return -1;
        }
        /* Derive q/r from two-period conversion to keep rounding consistent. */
        pa->q = t2 / 2ULL;
        pa->r = t2 % 2ULL;
        pa->den = 2;
        pa->rem = 0;
        pa->edge = onset_ticks;
        return 0;
}

static void period_advance(period_acc *pa)
{
        pa->edge += pa->q;
        pa->rem += pa->r;
        if (pa->rem >= pa->den) {
                pa->rem -= pa->den;
                pa->edge += 1;
        }
}

static void record_lateness(bt_worker_stats *st, uint64_t late_ns)
{
        if (st->lateness_count < BT_MAX_LATENESS_SAMPLES) {
                st->onset_lateness_ns[st->lateness_count++] = late_ns;
        }
}

static int play_note(worker_arg *wa, const bt_event *ev, uint64_t onset_ticks,
                     uint64_t gate_ticks)
{
        bt_clock *clk = wa->clock;
        period_acc pa;
        uint64_t gate_end = onset_ticks + gate_ticks;
        uint64_t on_ticks;
        double duty = wa->duty;
        uint64_t checksum = wa->stats->checksum;

        if (ev->is_rest || ev->freq_hz <= 0.0 || gate_ticks == 0) {
                if (clk->wait_until(clk, gate_end) != 0) {
                        return BT_ERR_CANCEL;
                }
                return BT_OK;
        }

        if (period_init(&pa, clk, ev->freq_hz, onset_ticks) != 0) {
                wa->stats->missed_windows++;
                if (clk->wait_until(clk, gate_end) != 0) {
                        return BT_ERR_CANCEL;
                }
                return BT_OK;
        }

        on_ticks = (uint64_t)((double)pa.q * duty);
        if (on_ticks == 0) {
                on_ticks = 1;
        }
        if (on_ticks >= pa.q && pa.q > 1) {
                on_ticks = pa.q - 1;
        }

        if (pa.q < 2) {
                wa->stats->missed_windows++;
                if (clk->wait_until(clk, gate_end) != 0) {
                        return BT_ERR_CANCEL;
                }
                return BT_OK;
        }

        while (pa.edge < gate_end) {
                uint64_t now;
                uint64_t burst_end;
                uint64_t late_ns = 0;

                if (wa->cancel != NULL && *wa->cancel) {
                        return BT_ERR_CANCEL;
                }

                /* Block most of the off-window; short approach spin absorbs wake jitter. */
                {
                        uint64_t approach_ns =
                            wa->approach_ns > 0 ? wa->approach_ns : 250000ULL;
                        uint64_t approach_ticks = 0;
                        uint64_t sleep_until = pa.edge;
                        if (pa.q > 2) {
                                uint64_t half = pa.q / 2ULL;
                                uint64_t half_ns = 0;
                                if (clk->ticks_to_ns(clk, half, &half_ns) ==
                                        0 &&
                                    approach_ns > half_ns && half_ns > 0) {
                                        approach_ns = half_ns;
                                }
                        }
                        if (clk->ns_to_ticks(clk, approach_ns,
                                             &approach_ticks) == 0 &&
                            approach_ticks > 0 && pa.edge > approach_ticks) {
                                sleep_until = pa.edge - approach_ticks;
                        }
                        if (clk->now(clk) < sleep_until) {
                                if (clk->wait_until(clk, sleep_until) != 0) {
                                        return BT_ERR_CANCEL;
                                }
                        }
                        {
                                uint64_t spin0 = clk->now(clk);
                                uint64_t spins = 0;
                                while (clk->now(clk) < pa.edge) {
                                        if (wa->cancel != NULL && *wa->cancel) {
                                                return BT_ERR_CANCEL;
                                        }
                                        spins++;
                                        if (spins == 1000ULL &&
                                            clk->now(clk) <= spin0) {
                                                if (clk->wait_until(clk,
                                                                    pa.edge) !=
                                                    0) {
                                                        return BT_ERR_CANCEL;
                                                }
                                                break;
                                        }
                                        if (spins > 100000000ULL) {
                                                break;
                                        }
                                }
                        }
                }
                now = clk->now(clk);

                /* Late: drop expired pulses, keep next note deadline. No catch-up. */
                if (now >= gate_end) {
                        wa->stats->missed_windows++;
                        break;
                }
                if (now > pa.edge) {
                        uint64_t skipped = 0;
                        while (pa.edge + on_ticks <= now && pa.edge < gate_end) {
                                period_advance(&pa);
                                wa->stats->missed_windows++;
                                skipped++;
                                if (skipped > 100000ULL) {
                                        break;
                                }
                        }
                        if (pa.edge >= gate_end) {
                                break;
                        }
                        if (now > pa.edge && now < pa.edge + on_ticks) {
                                burst_end = pa.edge + on_ticks;
                                if (burst_end > gate_end) {
                                        burst_end = gate_end;
                                }
                        } else {
                                continue;
                        }
                } else {
                        burst_end = pa.edge + on_ticks;
                        if (burst_end > gate_end) {
                                burst_end = gate_end;
                        }
                }

                if (clk->ticks_to_ns(clk, now > pa.edge ? now - pa.edge : 0,
                                     &late_ns) == 0) {
                        record_lateness(wa->stats, late_ns);
                }

                wa->stats->scheduled_windows++;
                while (clk->now(clk) < burst_end) {
                        uint64_t before;
                        uint64_t after;
                        if (wa->cancel != NULL && *wa->cancel) {
                                wa->stats->checksum = checksum;
                                return BT_ERR_CANCEL;
                        }
                        before = clk->now(clk);
                        checksum = wa->work(wa->seed ^ checksum, wa->batch_iters,
                                            wa->work_user);
                        after = clk->now(clk);
                        /* Instant/virtual work: finish the on-window with a wait. */
                        if (after <= before) {
                                if (clk->wait_until(clk, burst_end) != 0) {
                                        wa->stats->checksum = checksum;
                                        return BT_ERR_CANCEL;
                                }
                                break;
                        }
                        if (after >= burst_end) {
                                break;
                        }
                }
                {
                        uint64_t after = clk->now(clk);
                        if (after > burst_end) {
                                uint64_t over_ns = 0;
                                if (clk->ticks_to_ns(clk, after - burst_end,
                                                     &over_ns) == 0) {
                                        if (over_ns >
                                            wa->stats->worst_burst_overrun_ns) {
                                                wa->stats->worst_burst_overrun_ns =
                                                    over_ns;
                                        }
                                }
                        }
                }
                wa->stats->completed_bursts++;
                period_advance(&pa);
        }

        if (clk->wait_until(clk, gate_end) != 0) {
                wa->stats->checksum = checksum;
                return BT_ERR_CANCEL;
        }
        wa->stats->checksum = checksum;
        return BT_OK;
}

static void *worker_main(void *arg)
{
        worker_arg *wa = (worker_arg *)arg;
        bt_clock *clk = wa->clock;
        const bt_score *score = wa->score;
        size_t i;
        uint64_t t0_cont;
        uint64_t t0_up;
        uint64_t ceiling_ticks = 0;
        uint64_t ceiling_ns = BT_RUN_CEILING_NS;

        if (clk->wait_until(clk, wa->epoch_ticks) != 0) {
                wa->result = BT_ERR_CANCEL;
                return NULL;
        }

        t0_cont = clk->now(clk);
        t0_up = clk->uptime(clk);
        if (clk->ns_to_ticks(clk, ceiling_ns, &ceiling_ticks) != 0) {
                wa->result = BT_ERR;
                return NULL;
        }

        for (i = 0; i < score->count; i++) {
                const bt_event *ev = &score->events[i];
                uint64_t onset_ticks;
                uint64_t gate_ticks;
                uint64_t onset_from_epoch;
                uint64_t now;
                uint64_t up;
                uint64_t cont_elapsed;
                uint64_t up_elapsed;
                int rc;

                if (wa->cancel != NULL && *wa->cancel) {
                        wa->result = BT_ERR_CANCEL;
                        return NULL;
                }

                if (clk->ns_to_ticks(clk, ev->onset_ns, &onset_from_epoch) !=
                    0) {
                        wa->result = BT_ERR;
                        return NULL;
                }
                onset_ticks = wa->epoch_ticks + onset_from_epoch;
                if (clk->ns_to_ticks(clk, ev->gate_ns, &gate_ticks) != 0) {
                        wa->result = BT_ERR;
                        return NULL;
                }

                now = clk->now(clk);
                up = clk->uptime(clk);
                if (now >= t0_cont) {
                        cont_elapsed = now - t0_cont;
                } else {
                        cont_elapsed = 0;
                }
                if (up >= t0_up) {
                        up_elapsed = up - t0_up;
                } else {
                        up_elapsed = 0;
                }
                if (up_elapsed > cont_elapsed + (cont_elapsed / 10ULL) +
                                       1000000ULL) {
                        wa->result = BT_ERR_SUSPEND;
                        if (wa->cancel) {
                                *wa->cancel = 1;
                        }
                        return NULL;
                }
                if (now > wa->epoch_ticks + ceiling_ticks) {
                        wa->result = BT_ERR_LIMIT;
                        if (wa->cancel) {
                                *wa->cancel = 1;
                        }
                        return NULL;
                }

                rc = play_note(wa, ev, onset_ticks, gate_ticks);
                if (rc != BT_OK) {
                        wa->result = rc;
                        return NULL;
                }
        }
        wa->result = BT_OK;
        return NULL;
}

static void aggregate(bt_run_report *rep, bt_worker_stats *stats, int workers,
                      bt_clock *clk, uint64_t t0, uint64_t u0, uint64_t t1,
                      uint64_t u1, double duty, int cancelled, int suspended)
{
        int w;
        uint64_t lateness[BT_MAX_LATENESS_SAMPLES * BT_MAX_WORKERS];
        size_t ln = 0;
        uint64_t checksum = 0;

        memset(rep, 0, sizeof(*rep));
        rep->workers = workers;
        rep->duty = duty;
        rep->cancelled = cancelled;
        rep->suspended = suspended;
        if (clk->ticks_to_ns(clk, t1 - t0, &rep->elapsed_ns) != 0) {
                rep->elapsed_ns = 0;
        }
        if (clk->ticks_to_ns(clk, u1 - u0, &rep->elapsed_uptime_ns) != 0) {
                rep->elapsed_uptime_ns = 0;
        }

        for (w = 0; w < workers; w++) {
                size_t i;
                rep->scheduled_windows += stats[w].scheduled_windows;
                rep->missed_windows += stats[w].missed_windows;
                if (stats[w].worst_burst_overrun_ns >
                    rep->worst_burst_overrun_ns) {
                        rep->worst_burst_overrun_ns =
                            stats[w].worst_burst_overrun_ns;
                }
                checksum ^= stats[w].checksum;
                for (i = 0; i < stats[w].lateness_count &&
                            ln < sizeof(lateness) / sizeof(lateness[0]);
                     i++) {
                        lateness[ln++] = stats[w].onset_lateness_ns[i];
                }
        }
        rep->final_checksum = checksum;
        if (ln > 0) {
                bt_sort_u64(lateness, ln);
                rep->p50_onset_lateness_ns = bt_percentile_u64(lateness, ln, 0.50);
                rep->p95_onset_lateness_ns = bt_percentile_u64(lateness, ln, 0.95);
                rep->p99_onset_lateness_ns = bt_percentile_u64(lateness, ln, 0.99);
        }
}

int bt_scheduler_run(const bt_score *score, const bt_sched_config *cfg,
                     bt_run_report *report)
{
        worker_arg args[BT_MAX_WORKERS];
        alignas(BT_CACHELINE) bt_worker_stats stats_raw[BT_MAX_WORKERS];
        pthread_t threads[BT_MAX_WORKERS];
        int workers;
        int i;
        int rc = BT_OK;
        uint64_t now;
        uint64_t epoch;
        uint64_t lead_ns = 50000000ULL;
        uint64_t lead_ticks;
        uint64_t t0, u0, t1, u1;
        size_t batch;
        double duty;
        int started = 0;

        if (score == NULL || cfg == NULL || report == NULL ||
            cfg->clock == NULL || cfg->work == NULL) {
                return BT_ERR_ARGS;
        }

        workers = cfg->workers;
        if (workers < 1) {
                workers = 1;
        }
        if (workers > (int)BT_MAX_WORKERS) {
                workers = (int)BT_MAX_WORKERS;
        }
        duty = bt_clamp_duty(cfg->duty <= 0.0 ? 0.25 : cfg->duty);
        memset(stats_raw, 0, sizeof(stats_raw));

        batch = cfg->batch_iters;
        if (batch == 0) {
                batch = bt_work_calibrate(cfg->clock, cfg->work, cfg->work_user,
                                          10000ULL);
                if (batch == 0) {
                        batch = 64;
                }
        }

        {
                uint64_t a, b, target, wns = 0;
                a = cfg->clock->now(cfg->clock);
                if (cfg->clock->ns_to_ticks(cfg->clock, 1000000ULL, &target) ==
                    0) {
                        target += a;
                        (void)cfg->clock->wait_until(cfg->clock, target);
                        b = cfg->clock->now(cfg->clock);
                        if (b >= target) {
                                (void)cfg->clock->ticks_to_ns(cfg->clock,
                                                              b - target, &wns);
                        }
                }
                report->wake_latency_ns = wns;
        }

        {
                uint64_t a = cfg->clock->now(cfg->clock);
                uint64_t sink = cfg->work(0xDEADULL, batch, cfg->work_user);
                uint64_t b = cfg->clock->now(cfg->clock);
                uint64_t dns = 0;
                (void)sink;
                if (b > a) {
                        (void)cfg->clock->ticks_to_ns(cfg->clock, b - a, &dns);
                }
                report->batch_duration_ns = dns;
        }

        {
                size_t n;
                size_t uns = 0;
                double min_period =
                    2.0 * (double)report->batch_duration_ns +
                    (double)report->wake_latency_ns * 0.25 + 250000.0;
                for (n = 0; n < score->count; n++) {
                        const bt_event *ev = &score->events[n];
                        if (ev->is_rest || ev->freq_hz <= 0.0) {
                                continue;
                        }
                        {
                                double period_ns = 1e9 / ev->freq_hz;
                                double on_ns = period_ns * duty;
                                if (on_ns < (double)report->batch_duration_ns ||
                                    period_ns < min_period) {
                                        uns++;
                                }
                        }
                }
                report->unschedulable_notes = uns;
        }

        now = cfg->clock->now(cfg->clock);
        if (cfg->clock->ns_to_ticks(cfg->clock, lead_ns, &lead_ticks) != 0) {
                return BT_ERR;
        }
        epoch = now + lead_ticks;

        for (i = 0; i < workers; i++) {
                memset(&args[i], 0, sizeof(args[i]));
                args[i].clock = cfg->clock;
                args[i].score = score;
                args[i].work = cfg->work;
                args[i].work_user = cfg->work_user;
                args[i].duty = duty;
                args[i].batch_iters = batch;
                args[i].cancel = cfg->cancel != NULL ? cfg->cancel
                                                     : &bt_cancel_flag;
                args[i].epoch_ticks = epoch;
                {
                        uint64_t ap = report->wake_latency_ns * 2ULL;
                        if (ap < 250000ULL) {
                                ap = 250000ULL;
                        }
                        if (ap > 3000000ULL) {
                                ap = 3000000ULL;
                        }
                        args[i].approach_ns = ap;
                }
                args[i].stats = &stats_raw[i];
                args[i].seed = 0xA5A5A5A5ULL ^
                               ((uint64_t)i * 0x10001ULL) ^
                               (uint64_t)getpid();
                args[i].result = BT_OK;
        }

        t0 = cfg->clock->now(cfg->clock);
        u0 = cfg->clock->uptime(cfg->clock);

        if (workers == 1) {
                worker_main(&args[0]);
                rc = args[0].result;
                started = 1;
        } else {
                for (i = 0; i < workers; i++) {
                        int pr = pthread_create(&threads[i], NULL, worker_main,
                                                &args[i]);
                        if (pr != 0) {
                                bt_cancel_flag = 1;
                                if (cfg->cancel) {
                                        *cfg->cancel = 1;
                                }
                                while (i > 0) {
                                        i--;
                                        pthread_join(threads[i], NULL);
                                }
                                aggregate(report, stats_raw, 0, cfg->clock, t0,
                                          u0, t0, u0, duty, 1, 0);
                                return BT_ERR;
                        }
                        started++;
                }
                for (i = 0; i < started; i++) {
                        pthread_join(threads[i], NULL);
                        if (args[i].result != BT_OK && rc == BT_OK) {
                                rc = args[i].result;
                        }
                }
        }

        t1 = cfg->clock->now(cfg->clock);
        u1 = cfg->clock->uptime(cfg->clock);

        {
                int cancelled = (rc == BT_ERR_CANCEL) || bt_cancel_flag;
                int suspended = (rc == BT_ERR_SUSPEND);
                uint64_t wake = report->wake_latency_ns;
                uint64_t batch_d = report->batch_duration_ns;
                size_t uns = report->unschedulable_notes;
                aggregate(report, stats_raw, workers, cfg->clock, t0, u0, t1, u1,
                          duty, cancelled, suspended);
                report->wake_latency_ns = wake;
                report->batch_duration_ns = batch_d;
                report->unschedulable_notes = uns;
        }
        return rc;
}

void bt_report_print(const bt_run_report *r, bool acoustic_unverified)
{
        printf("--- run report ---\n");
        printf("elapsed_ns=%llu  (denominator: mach/virt continuous ticks converted to ns)\n",
               (unsigned long long)r->elapsed_ns);
        printf("elapsed_uptime_ns=%llu\n",
               (unsigned long long)r->elapsed_uptime_ns);
        printf("workers=%d duty=%.2f\n", r->workers, r->duty);
        printf("scheduled_windows=%llu missed_windows=%llu\n",
               (unsigned long long)r->scheduled_windows,
               (unsigned long long)r->missed_windows);
        printf("onset_lateness_ns p50=%llu p95=%llu p99=%llu\n",
               (unsigned long long)r->p50_onset_lateness_ns,
               (unsigned long long)r->p95_onset_lateness_ns,
               (unsigned long long)r->p99_onset_lateness_ns);
        printf("worst_burst_overrun_ns=%llu\n",
               (unsigned long long)r->worst_burst_overrun_ns);
        printf("wake_latency_ns=%llu batch_duration_ns=%llu\n",
               (unsigned long long)r->wake_latency_ns,
               (unsigned long long)r->batch_duration_ns);
        printf("unschedulable_notes=%zu final_checksum=0x%016llx\n",
               r->unschedulable_notes,
               (unsigned long long)r->final_checksum);
        if (r->cancelled) {
                printf("cancelled=1\n");
        }
        if (r->suspended) {
                printf("suspended=1 (sleep/wake detected; stopped)\n");
        }
        if (acoustic_unverified) {
                printf("Acoustic output unverified.\n");
        }
}
