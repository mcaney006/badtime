#include "work.h"

#include <stdint.h>

uint64_t bt_work_chain(uint64_t seed, size_t iters, void *user)
{
        uint64_t a = seed ^ 0x9e3779b97f4a7c15ULL;
        uint64_t b = seed + 0xbf58476d1ce4e5b9ULL;
        size_t i;

        (void)user;
        for (i = 0; i < iters; i++) {
                a = a * 0xD1342543DE82EF95ULL + 1ULL;
                b ^= a;
                b = (b << 17) | (b >> 47);
                a ^= b + 0x94D049BB133111EBULL;
        }
        return a ^ b;
}

uint64_t bt_work_count(uint64_t seed, size_t iters, void *user)
{
        bt_work_count_state *st = (bt_work_count_state *)user;
        (void)seed;
        if (st != NULL) {
                st->total_iters += (uint64_t)iters;
                st->calls++;
        }
        return (uint64_t)iters;
}

size_t bt_work_calibrate(bt_clock *clk, bt_work_fn fn, void *user,
                         uint64_t target_ns)
{
        const size_t probe_iters = 4096;
        uint64_t t0;
        uint64_t t1;
        uint64_t dt_ticks;
        uint64_t dt_ns;
        double per_iter_ns;
        size_t out;
        uint64_t sink;

        if (clk == NULL || fn == NULL || target_ns == 0) {
                return 0;
        }
        t0 = clk->now(clk);
        sink = fn(0xC0FFEEULL, probe_iters, user);
        t1 = clk->now(clk);
        (void)sink;
        if (t1 <= t0) {
                return 1;
        }
        dt_ticks = t1 - t0;
        if (clk->ticks_to_ns(clk, dt_ticks, &dt_ns) != 0 || dt_ns == 0) {
                return 1;
        }
        per_iter_ns = (double)dt_ns / (double)probe_iters;
        if (per_iter_ns < 1.0) {
                per_iter_ns = 1.0;
        }
        out = (size_t)((double)target_ns / per_iter_ns);
        if (out < 1) {
                out = 1;
        }
        if (out > 10000000ULL) {
                out = 10000000ULL;
        }
        return out;
}
