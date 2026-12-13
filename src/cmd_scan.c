#include "badtime.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __APPLE__
static int play_plan(bt_scan_plan *plan, bt_run_report *rep)
{
        bt_score score;
        bt_darwin_clock dc;
        bt_sched_config cfg;
        size_t i;
        int rc;

        bt_score_init(&score);
        for (i = 0; i < plan->count; i++) {
                uint64_t onset = (uint64_t)(plan->rows[i].t_start_s * 1e9);
                uint64_t gate = (uint64_t)(plan->rows[i].gate_s * 1e9);
                if (bt_score_append_tone(&score, onset, gate,
                                         plan->rows[i].freq_hz,
                                         plan->rows[i].midi) != BT_OK) {
                        bt_score_free(&score);
                        return BT_ERR;
                }
        }
        if (bt_score_finalize(&score) != BT_OK) {
                bt_score_free(&score);
                return BT_ERR;
        }

        if (bt_darwin_clock_init(&dc) != 0) {
                bt_score_free(&score);
                return BT_ERR;
        }
        bt_darwin_clock_set_cancel(&dc, &bt_cancel_flag);
        memset(&cfg, 0, sizeof(cfg));
        cfg.clock = &dc.base;
        cfg.work = bt_work_chain;
        cfg.workers = 1;
        cfg.duty = 0.25;
        cfg.cancel = &bt_cancel_flag;
        rc = bt_scheduler_run(&score, &cfg, rep);
        (void)rep; /* per-note misses untracked; column stays 0 */
        bt_score_free(&score);
        return rc;
}
#endif

int bt_cmd_scan(int argc, char **argv)
{
        const char *out_path = NULL;
        bt_scan_plan plan;
        bt_run_report rep;
        int i;
        int rc;

        for (i = 0; i < argc; i++) {
                if (strcmp(argv[i], "--plan") == 0 && i + 1 < argc) {
                        out_path = argv[++i];
                }
        }
        if (out_path == NULL) {
                fprintf(stderr, "usage: badtime scan --plan scan.csv\n");
                return BT_ERR_ARGS;
        }

        if (bt_scan_build_plan(&plan) != BT_OK) {
                fprintf(stderr, "scan plan exceeds budget or failed\n");
                return BT_ERR;
        }
        printf("scan: %zu tones (lead-in + 2 passes), budget < 30s\n",
               plan.count);
        fflush(stdout);

        bt_install_signal_handlers();
        memset(&rep, 0, sizeof(rep));

#ifdef __APPLE__
        rc = play_plan(&plan, &rep);
#else
        fprintf(stderr, "scan requires Darwin mach clock\n");
        rc = BT_ERR;
#endif
        if (bt_scan_write_csv(out_path, &plan) != BT_OK) {
                fprintf(stderr, "failed to write %s\n", out_path);
                return BT_ERR_IO;
        }
        printf("wrote %s\n", out_path);
        bt_report_print(&rep, true);
        return (rc == BT_ERR_CANCEL || rc == BT_OK) ? BT_OK : rc;
}
