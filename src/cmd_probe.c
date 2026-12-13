#include "badtime.h"

#include <stdio.h>
#include <string.h>

#ifdef __APPLE__
static int run_with_darwin(bt_score *score, bt_run_report *rep)
{
        bt_darwin_clock dc;
        bt_sched_config cfg;

        if (bt_darwin_clock_init(&dc) != 0) {
                fprintf(stderr, "darwin clock init failed\n");
                return BT_ERR;
        }
        bt_darwin_clock_set_cancel(&dc, &bt_cancel_flag);
        memset(&cfg, 0, sizeof(cfg));
        cfg.clock = &dc.base;
        cfg.work = bt_work_chain;
        cfg.workers = 1;
        cfg.duty = 0.25;
        cfg.cancel = &bt_cancel_flag;
        return bt_scheduler_run(score, &cfg, rep);
}
#endif

int bt_cmd_probe(int argc, char **argv)
{
        bt_score score;
        bt_run_report rep;
        int rc;

        (void)argc;
        (void)argv;

        printf("probe sequence: idle 500 ms; then 440, 659.255, 523.251, 440 Hz\n");
        printf("each tone 750 ms + 375 ms idle. Keep the terminal still.\n");
        fflush(stdout);

        if (bt_compile_probe(&score) != BT_OK) {
                return BT_ERR;
        }
        bt_install_signal_handlers();
        memset(&rep, 0, sizeof(rep));

#ifdef __APPLE__
        rc = run_with_darwin(&score, &rep);
#else
        fprintf(stderr, "probe requires Darwin mach clock\n");
        rc = BT_ERR;
#endif
        bt_report_print(&rep, true);
        printf("Probe interpretation: a steady buzz that ignores pitch changes "
               "fails. Pitch-tracking buzz may indicate coil/cap response.\n");
        bt_score_free(&score);
        return rc == BT_ERR_CANCEL ? BT_OK : rc;
}
