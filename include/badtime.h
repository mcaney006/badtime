#ifndef BADTIME_H
#define BADTIME_H

#include "analyze.h"
#include "clock.h"
#include "scheduler.h"
#include "score.h"
#include "util.h"
#include "work.h"

#define BADTIME_VERSION "1.0.0"

/* MEGALOVANIA by Toby Fox. Arrangement: ARRANGEMENT.md. */

int bt_cmd_probe(int argc, char **argv);
int bt_cmd_play(int argc, char **argv);
int bt_cmd_scan(int argc, char **argv);
int bt_cmd_analyze(int argc, char **argv);

#endif /* BADTIME_H */
