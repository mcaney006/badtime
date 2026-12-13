#include "badtime.h"

#include <stdio.h>
#include <string.h>

static void usage(void)
{
        fprintf(stderr,
                "badtime %s — CPU-load MEGALOVANIA instrument\n"
                "Music by Toby Fox. No conventional audio paths.\n\n"
                "Usage:\n"
                "  badtime probe\n"
                "  badtime play intro|megalovania [--octave -1|0|1|2] "
                "[--profile board.csv] [--workers 1|2]\n"
                "  badtime scan --plan scan.csv\n"
                "  badtime analyze scan.csv take.wav --save board.csv\n",
                BADTIME_VERSION);
}

int main(int argc, char **argv)
{
        if (argc < 2) {
                usage();
                return BT_ERR_ARGS;
        }
        if (strcmp(argv[1], "probe") == 0) {
                return bt_cmd_probe(argc - 2, argv + 2);
        }
        if (strcmp(argv[1], "play") == 0) {
                return bt_cmd_play(argc - 2, argv + 2);
        }
        if (strcmp(argv[1], "scan") == 0) {
                return bt_cmd_scan(argc - 2, argv + 2);
        }
        if (strcmp(argv[1], "analyze") == 0) {
                return bt_cmd_analyze(argc - 2, argv + 2);
        }
        if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
                usage();
                return BT_OK;
        }
        usage();
        return BT_ERR_ARGS;
}
