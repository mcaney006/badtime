#ifdef __APPLE__

#include "clock.h"

#include <mach/mach_time.h>
#include <stddef.h>
#include <string.h>

static uint64_t darwin_now(bt_clock *self)
{
        (void)self;
        return mach_absolute_time();
}

static uint64_t darwin_uptime(bt_clock *self)
{
        /* continuous advances across sleep; absolute does not */
        (void)self;
        return mach_continuous_time();
}

static int darwin_wait_until(bt_clock *self, uint64_t deadline)
{
        bt_darwin_clock *dc = (bt_darwin_clock *)self->ctx;
        kern_return_t kr;

        if (dc->cancel_flag != NULL && *dc->cancel_flag) {
                return 1;
        }
        kr = mach_wait_until(deadline);
        if (dc->cancel_flag != NULL && *dc->cancel_flag) {
                return 1;
        }
        if (kr != KERN_SUCCESS && kr != KERN_ABORTED) {
                return -1;
        }
        return 0;
}

static int darwin_ns_to_ticks(bt_clock *self, uint64_t ns, uint64_t *out)
{
        bt_darwin_clock *dc = (bt_darwin_clock *)self->ctx;
        /* ticks = ns * denom / numer */
        uint64_t q;
        uint64_t r;
        uint64_t hi;
        uint64_t lo;

        if (dc->tb_numer == 0) {
                return -1;
        }
        q = ns / dc->tb_numer;
        r = ns % dc->tb_numer;
        if (q > UINT64_MAX / dc->tb_denom) {
                return -1;
        }
        hi = q * dc->tb_denom;
        if (r > UINT64_MAX / dc->tb_denom) {
                return -1;
        }
        lo = (r * dc->tb_denom) / dc->tb_numer;
        if (hi > UINT64_MAX - lo) {
                return -1;
        }
        *out = hi + lo;
        return 0;
}

static int darwin_ticks_to_ns(bt_clock *self, uint64_t ticks, uint64_t *out)
{
        bt_darwin_clock *dc = (bt_darwin_clock *)self->ctx;
        uint64_t q;
        uint64_t r;
        uint64_t hi;
        uint64_t lo;

        if (dc->tb_denom == 0) {
                return -1;
        }
        q = ticks / dc->tb_denom;
        r = ticks % dc->tb_denom;
        if (q > UINT64_MAX / dc->tb_numer) {
                return -1;
        }
        hi = q * dc->tb_numer;
        if (r > UINT64_MAX / dc->tb_numer) {
                return -1;
        }
        lo = (r * dc->tb_numer) / dc->tb_denom;
        if (hi > UINT64_MAX - lo) {
                return -1;
        }
        *out = hi + lo;
        return 0;
}

int bt_darwin_clock_init(bt_darwin_clock *dc)
{
        mach_timebase_info_data_t info;
        kern_return_t kr;

        memset(dc, 0, sizeof(*dc));
        kr = mach_timebase_info(&info);
        if (kr != KERN_SUCCESS) {
                return -1;
        }
        dc->tb_numer = info.numer;
        dc->tb_denom = info.denom;
        dc->cancel_flag = NULL;
        dc->base.ctx = dc;
        dc->base.now = darwin_now;
        dc->base.wait_until = darwin_wait_until;
        dc->base.ns_to_ticks = darwin_ns_to_ticks;
        dc->base.ticks_to_ns = darwin_ticks_to_ns;
        dc->base.uptime = darwin_uptime;
        return 0;
}

void bt_darwin_clock_set_cancel(bt_darwin_clock *dc, volatile int *flag)
{
        dc->cancel_flag = flag;
}

#endif /* __APPLE__ */
