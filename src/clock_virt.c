#include "clock.h"

#include <stddef.h>

static uint64_t virt_now(bt_clock *self)
{
        bt_virt_clock *vc = (bt_virt_clock *)self->ctx;
        return vc->now_ticks;
}

static uint64_t virt_uptime(bt_clock *self)
{
        bt_virt_clock *vc = (bt_virt_clock *)self->ctx;
        return vc->uptime_ticks;
}

static int virt_wait_until(bt_clock *self, uint64_t deadline)
{
        bt_virt_clock *vc = (bt_virt_clock *)self->ctx;

        if (vc->cancel_flag != NULL && *vc->cancel_flag) {
                return 1;
        }
        if (vc->force_wake && vc->now_ticks < vc->wake_at &&
            vc->wake_at <= deadline) {
                vc->now_ticks = vc->wake_at;
                vc->uptime_ticks = vc->wake_at;
                vc->wake_count++;
                vc->force_wake = false;
                return 0;
        }
        if (deadline > vc->now_ticks) {
                uint64_t delta = deadline - vc->now_ticks;
                vc->now_ticks = deadline;
                vc->uptime_ticks += delta;
        }
        if (vc->cancel_flag != NULL && *vc->cancel_flag) {
                return 1;
        }
        return 0;
}

static int virt_ns_to_ticks(bt_clock *self, uint64_t ns, uint64_t *out)
{
        bt_virt_clock *vc = (bt_virt_clock *)self->ctx;
        /* ticks = ns * tb_denom / tb_numer */
        uint64_t q;
        uint64_t r;
        uint64_t hi;
        uint64_t lo;

        if (vc->tb_numer == 0) {
                return -1;
        }
        q = ns / vc->tb_numer;
        r = ns % vc->tb_numer;
        if (q > UINT64_MAX / vc->tb_denom) {
                return -1;
        }
        hi = q * vc->tb_denom;
        if (r > UINT64_MAX / vc->tb_denom) {
                return -1;
        }
        lo = (r * vc->tb_denom) / vc->tb_numer;
        if (hi > UINT64_MAX - lo) {
                return -1;
        }
        *out = hi + lo;
        return 0;
}

static int virt_ticks_to_ns(bt_clock *self, uint64_t ticks, uint64_t *out)
{
        bt_virt_clock *vc = (bt_virt_clock *)self->ctx;
        uint64_t q;
        uint64_t r;
        uint64_t hi;
        uint64_t lo;

        if (vc->tb_denom == 0) {
                return -1;
        }
        q = ticks / vc->tb_denom;
        r = ticks % vc->tb_denom;
        if (q > UINT64_MAX / vc->tb_numer) {
                return -1;
        }
        hi = q * vc->tb_numer;
        if (r > UINT64_MAX / vc->tb_numer) {
                return -1;
        }
        lo = (r * vc->tb_numer) / vc->tb_denom;
        if (hi > UINT64_MAX - lo) {
                return -1;
        }
        *out = hi + lo;
        return 0;
}

void bt_virt_clock_init(bt_virt_clock *vc, uint64_t tb_numer, uint64_t tb_denom)
{
        vc->now_ticks = 0;
        vc->uptime_ticks = 0;
        vc->tb_numer = tb_numer == 0 ? 1 : tb_numer;
        vc->tb_denom = tb_denom == 0 ? 1 : tb_denom;
        vc->cancel_flag = NULL;
        vc->force_wake = false;
        vc->wake_at = 0;
        vc->wake_count = 0;
        vc->base.ctx = vc;
        vc->base.now = virt_now;
        vc->base.wait_until = virt_wait_until;
        vc->base.ns_to_ticks = virt_ns_to_ticks;
        vc->base.ticks_to_ns = virt_ticks_to_ns;
        vc->base.uptime = virt_uptime;
}

void bt_virt_clock_set_cancel(bt_virt_clock *vc, volatile int *flag)
{
        vc->cancel_flag = flag;
}

void bt_virt_clock_force_wake(bt_virt_clock *vc, uint64_t at)
{
        vc->force_wake = true;
        vc->wake_at = at;
}

void bt_virt_clock_clear_wake(bt_virt_clock *vc)
{
        vc->force_wake = false;
}

void bt_virt_clock_set_now(bt_virt_clock *vc, uint64_t abs_ticks)
{
        vc->now_ticks = abs_ticks;
        if (vc->uptime_ticks < abs_ticks) {
                vc->uptime_ticks = abs_ticks;
        }
}

void bt_virt_clock_suspend_jump(bt_virt_clock *vc, uint64_t absolute_delta,
                                uint64_t continuous_delta)
{
        vc->now_ticks += absolute_delta;
        vc->uptime_ticks += continuous_delta;
}
