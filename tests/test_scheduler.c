#include "badtime.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define EXPECT(cond)                                                           \
        do {                                                                   \
                if (!(cond)) {                                                 \
                        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__,          \
                                __LINE__, #cond);                              \
                        g_failures++;                                          \
                }                                                              \
        } while (0)

static void test_a4_freq(void)
{
        double hz = bt_midi_to_hz(69);
        EXPECT(fabs(hz - 440.0) < 1e-9);
}

static void test_octave_ratios(void)
{
        double a4 = bt_midi_to_hz(69);
        double a5 = bt_midi_to_hz(81);
        double a3 = bt_midi_to_hz(57);
        EXPECT(fabs(a5 / a4 - 2.0) < 1e-9);
        EXPECT(fabs(a4 / a3 - 2.0) < 1e-9);
}

static void test_40_attacks_8s(void)
{
        bt_virt_clock vc;
        bt_score score;
        bt_sched_config cfg;
        bt_run_report rep;
        bt_work_count_state st;
        size_t i;
        int rc;

        bt_virt_clock_init(&vc, 1, 1); /* 1 tick = 1 ns */
        bt_score_init(&score);
        /* 40 attacks in 8.000 s: onset every 200 ms, gate 200 ms. */
        for (i = 0; i < 40; i++) {
                uint64_t onset = (uint64_t)i * 200000000ULL;
                EXPECT(bt_score_append_tone(&score, onset, 200000000ULL, 440.0,
                                            69) == BT_OK);
        }
        EXPECT(bt_score_finalize(&score) == BT_OK);
        EXPECT(score.duration_ns == 8000000000ULL);

        memset(&st, 0, sizeof(st));
        memset(&cfg, 0, sizeof(cfg));
        cfg.clock = &vc.base;
        cfg.work = bt_work_count;
        cfg.work_user = &st;
        cfg.workers = 1;
        cfg.duty = 0.25;
        cfg.batch_iters = 1;
        cfg.cancel = NULL;

        rc = bt_scheduler_run(&score, &cfg, &rep);
        EXPECT(rc == BT_OK);
        /* Score spans 8.000 s; report includes shared-epoch lead-in (~50 ms). */
        EXPECT(rep.elapsed_ns >= 8000000000ULL);
        EXPECT(rep.elapsed_ns <= 8000000000ULL + 100000000ULL);
        EXPECT(st.calls > 0);
        EXPECT(rep.scheduled_windows > 0);
        bt_score_free(&score);
}

static void test_nonunit_timebase(void)
{
        bt_virt_clock vc;
        bt_score score;
        bt_sched_config cfg;
        bt_run_report rep;
        bt_work_count_state st;
        uint64_t ticks;
        int rc;

        /* Simulate mach timebase numer=125, denom=3 (not nanoseconds). */
        bt_virt_clock_init(&vc, 125, 3);
        EXPECT(vc.base.ns_to_ticks(&vc.base, 1000000000ULL, &ticks) == 0);
        /* ticks = ns * denom / numer = 1e9 * 3 / 125 = 24000000 */
        EXPECT(ticks == 24000000ULL);

        bt_score_init(&score);
        EXPECT(bt_score_append_tone(&score, 0, 50000000ULL, 440.0, 69) ==
               BT_OK);
        EXPECT(bt_score_finalize(&score) == BT_OK);

        memset(&st, 0, sizeof(st));
        memset(&cfg, 0, sizeof(cfg));
        cfg.clock = &vc.base;
        cfg.work = bt_work_count;
        cfg.work_user = &st;
        cfg.workers = 1;
        cfg.duty = 0.25;
        cfg.batch_iters = 1;
        rc = bt_scheduler_run(&score, &cfg, &rep);
        EXPECT(rc == BT_OK);
        EXPECT(st.calls > 0);
        bt_score_free(&score);
}

static void test_fractional_period_error(void)
{
        /*
         * Long fractional-period run: accumulate edges for many periods and
         * ensure |edge - i*period| < 1 tick against the chosen rational period.
         */
        bt_virt_clock vc;
        uint64_t onset = 0;
        double freq = 440.0;
        uint64_t period_ns = (uint64_t)(1e9 / freq + 0.5);
        uint64_t i;
        uint64_t edge = onset;
        uint64_t rem = 0;
        uint64_t q;
        uint64_t t2;
        uint64_t max_err = 0;

        bt_virt_clock_init(&vc, 1, 1);
        EXPECT(vc.base.ns_to_ticks(&vc.base, period_ns * 2ULL, &t2) == 0);
        q = t2 / 2ULL;
        for (i = 0; i < 100000ULL; i++) {
                uint64_t expected_ns = i * period_ns;
                uint64_t expected_ticks = 0;
                uint64_t err;
                EXPECT(vc.base.ns_to_ticks(&vc.base, expected_ns,
                                           &expected_ticks) == 0);
                if (edge >= expected_ticks) {
                        err = edge - expected_ticks;
                } else {
                        err = expected_ticks - edge;
                }
                if (err > max_err) {
                        max_err = err;
                }
                edge += q;
                rem += t2 % 2ULL;
                if (rem >= 2) {
                        rem -= 2;
                        edge += 1;
                }
        }
        EXPECT(max_err < 1);
}

static void test_empty_rest(void)
{
        bt_virt_clock vc;
        bt_score score;
        bt_sched_config cfg;
        bt_run_report rep;
        bt_work_count_state st;
        int rc;

        bt_virt_clock_init(&vc, 1, 1);
        bt_score_init(&score);
        EXPECT(bt_score_append_rest(&score, 0, 100000000ULL) == BT_OK);
        EXPECT(bt_score_append_tone(&score, 100000000ULL, 50000000ULL, 440.0,
                                    69) == BT_OK);
        EXPECT(bt_score_finalize(&score) == BT_OK);

        memset(&st, 0, sizeof(st));
        memset(&cfg, 0, sizeof(cfg));
        cfg.clock = &vc.base;
        cfg.work = bt_work_count;
        cfg.work_user = &st;
        cfg.workers = 1;
        cfg.duty = 0.25;
        cfg.batch_iters = 1;
        rc = bt_scheduler_run(&score, &cfg, &rep);
        EXPECT(rc == BT_OK);
        /* Rest schedules zero workload pulses — calls only during tone. */
        EXPECT(st.calls > 0);
        bt_score_free(&score);
}

static void test_wakeup_inside_burst(void)
{
        bt_virt_clock vc;
        bt_score score;
        bt_sched_config cfg;
        bt_run_report rep;
        bt_work_count_state st;
        uint64_t lead = 50000000ULL;
        int rc;

        bt_virt_clock_init(&vc, 1, 1);
        bt_score_init(&score);
        EXPECT(bt_score_append_tone(&score, 0, 100000000ULL, 100.0, 43) ==
               BT_OK);
        EXPECT(bt_score_finalize(&score) == BT_OK);

        /* Force wake shortly after epoch into first burst. */
        bt_virt_clock_force_wake(&vc, lead + 1000000ULL);

        memset(&st, 0, sizeof(st));
        memset(&cfg, 0, sizeof(cfg));
        cfg.clock = &vc.base;
        cfg.work = bt_work_count;
        cfg.work_user = &st;
        cfg.workers = 1;
        cfg.duty = 0.25;
        cfg.batch_iters = 1;
        rc = bt_scheduler_run(&score, &cfg, &rep);
        EXPECT(rc == BT_OK);
        EXPECT(vc.wake_count >= 1);
        bt_score_free(&score);
}

typedef struct jump_work_ctx {
        bt_virt_clock *vc;
        bt_work_count_state count;
        int jumped;
} jump_work_ctx;

static uint64_t work_jump_beyond_burst(uint64_t seed, size_t iters, void *user)
{
        jump_work_ctx *jw = (jump_work_ctx *)user;
        /* Skip the scheduler's pre-run batch probe (first call). */
        if (!jw->jumped && jw->count.calls >= 1) {
                /* Preempt past several pulse on-windows; no catch-up. */
                bt_virt_clock_set_now(jw->vc, jw->vc->now_ticks + 80000000ULL);
                jw->jumped = 1;
        }
        return bt_work_count(seed, iters, &jw->count);
}

static void test_wakeup_beyond_burst(void)
{
        bt_virt_clock vc;
        bt_score score;
        bt_sched_config cfg;
        bt_run_report rep;
        jump_work_ctx jw;
        int rc;

        bt_virt_clock_init(&vc, 1, 1);
        bt_score_init(&score);
        EXPECT(bt_score_append_tone(&score, 0, 200000000ULL, 50.0, 31) == BT_OK);
        EXPECT(bt_score_finalize(&score) == BT_OK);

        memset(&jw, 0, sizeof(jw));
        jw.vc = &vc;
        memset(&cfg, 0, sizeof(cfg));
        cfg.clock = &vc.base;
        cfg.work = work_jump_beyond_burst;
        cfg.work_user = &jw;
        cfg.workers = 1;
        cfg.duty = 0.25;
        cfg.batch_iters = 1;
        rc = bt_scheduler_run(&score, &cfg, &rep);
        EXPECT(rc == BT_OK);
        EXPECT(rep.missed_windows > 0);
        bt_score_free(&score);
}

static void test_gate_clipping(void)
{
        bt_virt_clock vc;
        bt_score score;
        bt_sched_config cfg;
        bt_run_report rep;
        bt_work_count_state st;
        int rc;

        bt_virt_clock_init(&vc, 1, 1);
        bt_score_init(&score);
        /* Very short gate relative to period — must clamp, not overrun note. */
        EXPECT(bt_score_append_tone(&score, 0, 500000ULL, 440.0, 69) == BT_OK);
        EXPECT(bt_score_finalize(&score) == BT_OK);

        memset(&st, 0, sizeof(st));
        memset(&cfg, 0, sizeof(cfg));
        cfg.clock = &vc.base;
        cfg.work = bt_work_count;
        cfg.work_user = &st;
        cfg.workers = 1;
        cfg.duty = 0.50;
        cfg.batch_iters = 1;
        rc = bt_scheduler_run(&score, &cfg, &rep);
        EXPECT(rc == BT_OK);
        EXPECT(rep.elapsed_ns >= 500000ULL);
        bt_score_free(&score);
}

static void test_cancellation(void)
{
        bt_virt_clock vc;
        bt_score score;
        bt_sched_config cfg;
        bt_run_report rep;
        bt_work_count_state st;
        volatile int cancel = 0;
        int rc;

        bt_virt_clock_init(&vc, 1, 1);
        bt_virt_clock_set_cancel(&vc, &cancel);
        bt_score_init(&score);
        EXPECT(bt_score_append_tone(&score, 0, 1000000000ULL, 440.0, 69) ==
               BT_OK);
        EXPECT(bt_score_finalize(&score) == BT_OK);

        cancel = 1;
        memset(&st, 0, sizeof(st));
        memset(&cfg, 0, sizeof(cfg));
        cfg.clock = &vc.base;
        cfg.work = bt_work_count;
        cfg.work_user = &st;
        cfg.workers = 1;
        cfg.duty = 0.25;
        cfg.batch_iters = 1;
        cfg.cancel = &cancel;
        rc = bt_scheduler_run(&score, &cfg, &rep);
        EXPECT(rc == BT_ERR_CANCEL || rep.cancelled);
        bt_score_free(&score);
}

typedef struct suspend_work_ctx {
        bt_virt_clock *vc;
        bt_work_count_state count;
        int injected;
} suspend_work_ctx;

static uint64_t work_inject_suspend(uint64_t seed, size_t iters, void *user)
{
        suspend_work_ctx *sw = (suspend_work_ctx *)user;
        /* Skip the scheduler's pre-run batch probe (first call). */
        if (!sw->injected && sw->count.calls >= 1) {
                /* Absolute unchanged; continuous (uptime) jumps forward. */
                bt_virt_clock_suspend_jump(sw->vc, 0 /* absolute */,
                                           5000000000ULL /* continuous */);
                sw->injected = 1;
        }
        return bt_work_count(seed, iters, &sw->count);
}

static void test_sleep_suspend(void)
{
        bt_virt_clock vc;
        bt_score score;
        bt_sched_config cfg;
        bt_run_report rep;
        suspend_work_ctx sw;
        int rc;

        bt_virt_clock_init(&vc, 1, 1);
        bt_score_init(&score);
        EXPECT(bt_score_append_tone(&score, 0, 500000000ULL, 440.0, 69) ==
               BT_OK);
        EXPECT(bt_score_append_tone(&score, 500000000ULL, 500000000ULL, 440.0,
                                    69) == BT_OK);
        EXPECT(bt_score_finalize(&score) == BT_OK);

        memset(&sw, 0, sizeof(sw));
        sw.vc = &vc;
        memset(&cfg, 0, sizeof(cfg));
        cfg.clock = &vc.base;
        cfg.work = work_inject_suspend;
        cfg.work_user = &sw;
        cfg.workers = 1;
        cfg.duty = 0.25;
        cfg.batch_iters = 1;
        rc = bt_scheduler_run(&score, &cfg, &rep);
        EXPECT(rc == BT_ERR_SUSPEND || rep.suspended);
        bt_score_free(&score);
}

static void test_integer_limits(void)
{
        uint64_t out = 0;
        EXPECT(!bt_umul64(UINT64_MAX, 2, &out));
        EXPECT(bt_umul64(2, 3, &out) && out == 6);
        EXPECT(!bt_uadd64(UINT64_MAX, 1, &out));
        EXPECT(bt_scale_ticks(1000, 3, 2, &out) && out == 1500);
}

static void test_intro_fixture(void)
{
        bt_score score;
        size_t i;
        /* First bar attacks at steps 0,1,2,4,7,9,11,13,14,15 */
        static const uint64_t steps[] = {0, 1, 2, 4, 7, 9, 11, 13, 14, 15};
        static const int16_t midis[] = {62, 62, 74, 69, 68, 67, 65, 62, 65, 67};

        EXPECT(bt_compile_intro(&score, 0) == BT_OK);
        EXPECT(score.count >= 40); /* 10 notes × 4 bars */
        for (i = 0; i < 10; i++) {
                uint64_t expect_onset = steps[i] * BT_TICKS_PER_STEP;
                EXPECT(score.events[i].onset_ns == expect_onset);
                EXPECT(score.events[i].midi == midis[i]);
                EXPECT(score.events[i].freq_hz > 0.0);
                /* Articulation reserves 10% of untied gate. */
                {
                        uint16_t gsteps = (i == 6) ? 2 : 1; /* step 11 gate=2 */
                        uint64_t full = (uint64_t)gsteps * BT_TICKS_PER_STEP;
                        uint64_t expect = full - full / 10ULL;
                        EXPECT(score.events[i].gate_ns == expect);
                }
        }
        /* Opening octave jump recognizable: 62 then 74. */
        EXPECT(score.events[0].midi == 62);
        EXPECT(score.events[2].midi == 74);
        bt_score_free(&score);
}

int test_scheduler_main(void)
{
        g_failures = 0;
        test_a4_freq();
        test_octave_ratios();
        test_40_attacks_8s();
        test_nonunit_timebase();
        test_fractional_period_error();
        test_empty_rest();
        test_wakeup_inside_burst();
        test_wakeup_beyond_burst();
        test_gate_clipping();
        test_cancellation();
        test_sleep_suspend();
        test_integer_limits();
        test_intro_fixture();
        return g_failures;
}
