#include "badtime.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int parse_octave(int argc, char **argv, int *octave, int *workers,
                        const char **profile)
{
        int i;
        *octave = 0;
        *workers = 1;
        *profile = NULL;
        for (i = 0; i < argc; i++) {
                if (strcmp(argv[i], "--octave") == 0 && i + 1 < argc) {
                        *octave = atoi(argv[++i]);
                        if (*octave < -1 || *octave > 2) {
                                fprintf(stderr,
                                        "--octave must be -1, 0, 1, or 2\n");
                                return BT_ERR_ARGS;
                        }
                } else if (strcmp(argv[i], "--workers") == 0 && i + 1 < argc) {
                        *workers = atoi(argv[++i]);
                        if (*workers < 1 || *workers > 2) {
                                fprintf(stderr, "--workers must be 1 or 2\n");
                                return BT_ERR_ARGS;
                        }
                } else if (strcmp(argv[i], "--profile") == 0 && i + 1 < argc) {
                        *profile = argv[++i];
                }
        }
        return BT_OK;
}

#ifdef __APPLE__
static int play_darwin(bt_score *score, int workers, bt_run_report *rep)
{
        bt_darwin_clock dc;
        bt_sched_config cfg;

        if (bt_darwin_clock_init(&dc) != 0) {
                return BT_ERR;
        }
        bt_darwin_clock_set_cancel(&dc, &bt_cancel_flag);
        memset(&cfg, 0, sizeof(cfg));
        cfg.clock = &dc.base;
        cfg.work = bt_work_chain;
        cfg.workers = workers;
        cfg.duty = 0.25;
        cfg.cancel = &bt_cancel_flag;
        return bt_scheduler_run(score, &cfg, rep);
}
#endif

int bt_cmd_play(int argc, char **argv)
{
        const char *what;
        int octave = 0;
        int workers = 1;
        const char *profile_path = NULL;
        bt_score score;
        bt_run_report rep;
        bt_board_profile profile;
        bool have_profile = false;
        bool acoustic_unverified = true;
        int rc;

        if (argc < 1) {
                fprintf(stderr, "usage: badtime play intro|megalovania "
                                "[--octave -1|0|1|2] [--profile board.csv] "
                                "[--workers 1|2]\n");
                return BT_ERR_ARGS;
        }
        what = argv[0];
        if (parse_octave(argc - 1, argv + 1, &octave, &workers,
                         &profile_path) != BT_OK) {
                return BT_ERR_ARGS;
        }

        if (profile_path != NULL) {
                if (bt_profile_load(profile_path, &profile) != BT_OK ||
                    !profile.valid) {
                        fprintf(stderr, "incompatible or invalid profile: %s\n",
                                profile_path);
                        return BT_ERR_FORMAT;
                }
                octave = profile.best_octave;
                have_profile = true;
                acoustic_unverified = false;
                printf("Applying profile octave shift %+d (%s)\n", octave,
                       profile.message);
                {
                        size_t i;
                        printf("Repeatable pitches:");
                        for (i = 0; i < profile.pitch_count; i++) {
                                if (profile.pitches[i].repeatable) {
                                        printf(" %d", (int)profile.pitches[i].midi);
                                }
                        }
                        printf("\n");
                }
        }

        printf("MEGALOVANIA — music by Toby Fox (Undertale).\n");
        printf("Monophonic reduction for CPU-load coil/cap excitation; "
               "see ARRANGEMENT.md.\n");

        if (strcmp(what, "intro") == 0) {
                rc = bt_compile_intro(&score, octave);
        } else if (strcmp(what, "megalovania") == 0) {
                rc = bt_compile_megalovania(&score, octave);
        } else {
                fprintf(stderr, "unknown piece: %s\n", what);
                return BT_ERR_ARGS;
        }
        if (rc != BT_OK) {
                fprintf(stderr, "score compile failed\n");
                return rc;
        }

        printf("events=%zu duration=%.3fs octave=%+d workers=%d\n", score.count,
               (double)score.duration_ns / 1e9, octave, workers);
        fflush(stdout);

        bt_install_signal_handlers();
        memset(&rep, 0, sizeof(rep));

#ifdef __APPLE__
        rc = play_darwin(&score, workers, &rep);
#else
        (void)workers;
        fprintf(stderr, "play requires Darwin mach clock\n");
        rc = BT_ERR;
#endif
        bt_report_print(&rep, acoustic_unverified && !have_profile);
        bt_score_free(&score);
        return (rc == BT_ERR_CANCEL || rc == BT_OK) ? BT_OK : rc;
}
