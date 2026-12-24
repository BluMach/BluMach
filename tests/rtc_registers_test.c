/* BluMach modifications: rtzor, Project BluMach, 2026. */
/* Registers A and B of the production AT clock.
 * Register A: DV2-DV0 and RS3-RS0 are read/write; only UIP is read-only.
 * Register B: SET inhibits an update transfer already announced by UIP
 * (Maxim DS12887 data sheet, register descriptions). Timers, ports and
 * the NVR file are bounded test doubles; no firmware is used.
 */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <wchar.h>
#include "cpu.h"
#include <86box/86box.h>
#include <86box/device.h>
#include <86box/machine.h>
#include <86box/io.h>
#include <86box/mem.h>
#include <86box/nmi.h>
#include <86box/pic.h>
#include <86box/timer.h>
#include <86box/pit.h>
#include <86box/nvr.h>
#include <86box/hdd.h>
#include <86box/video.h>

uint64_t        tsc;
uint64_t        TIMER_USEC = 1ULL << 32;
uint64_t        RTCCONST   = 30ULL << 32;
int             machine, fpu_type, time_sync, nvr_dosave, alt_access, isa_cycles, nmi_mask;
int             gfxcard[GFXCARD_MAX];
uint32_t        mem_size = 640;
cpu_state_t     cpu_state;
hard_disk_t     hdd[HDD_NUM];
const machine_t machines[1] = { { .nvrmask = 127 } };

static nvr_t      *clock_nvr;
static pc_timer_t *update;
static pc_timer_t *periodic;
static uint8_t (*port_in)(uint16_t port, void *priv);
static void (*port_out)(uint16_t port, uint8_t val, void *priv);

void
timer_add(pc_timer_t *timer, void (*callback)(void *priv), void *priv, int start_timer)
{
    (void) start_timer;
    memset(timer, 0, sizeof(*timer));
    timer->callback = callback;
    timer->priv     = priv;
    if (!update) /* The clock adds its update timer first. */
        update = timer;
    else
        periodic = timer;
}
void timer_enable(pc_timer_t *timer) { timer->flags |= TIMER_ENABLED; }
void timer_disable(pc_timer_t *timer) { timer->flags &= ~TIMER_ENABLED; }

void
io_sethandler(uint16_t base, uint16_t size,
              uint8_t (*inb)(uint16_t port, void *priv),
              uint16_t (*inw)(uint16_t port, void *priv),
              uint32_t (*inl)(uint16_t port, void *priv),
              void (*outb)(uint16_t port, uint8_t val, void *priv),
              void (*outw)(uint16_t port, uint16_t val, void *priv),
              void (*outl)(uint16_t port, uint32_t val, void *priv),
              void *priv)
{
    (void) size; (void) inw; (void) inl; (void) outw; (void) outl; (void) priv;
    if (base == 0x70) {
        port_in  = inb;
        port_out = outb;
    }
}
void
io_handler(uint8_t set, uint16_t base, uint16_t size,
           uint8_t (*inb)(uint16_t port, void *priv),
           uint16_t (*inw)(uint16_t port, void *priv),
           uint32_t (*inl)(uint16_t port, void *priv),
           void (*outb)(uint16_t port, uint8_t val, void *priv),
           void (*outw)(uint16_t port, uint16_t val, void *priv),
           void (*outl)(uint16_t port, uint32_t val, void *priv),
           void *priv)
{
    if (set)
        io_sethandler(base, size, inb, inw, inl, outb, outw, outl, priv);
}

int  device_get_config_int(const char *name) { (void) name; return 0; }
int  device_get_config_hex16(const char *name) { (void) name; return 0; }
void picint_common(uint16_t num, int level, int set, uint8_t *irq_state) { (void) num; (void) level; (void) set; (void) irq_state; }
void smi_raise(void) { }
void rtc_tick(void) { }
void nvr_init(nvr_t *nvr) { clock_nvr = nvr; nvr->reset(nvr); }
void nvr_close(void) { }
int  nvr_save(void) { return 1; }
void nvr_time_get(void *priv) { memset(priv, 0, sizeof(struct tm)); }
void nvr_time_set(void *priv) { (void) priv; }

#define MACHINE_INIT(name) int name(const machine_t *model) { (void) model; return 0; }
MACHINE_INIT(machine_at_bx6_init)
MACHINE_INIT(machine_at_spitfire_init)
MACHINE_INIT(machine_at_olivetti_m250_init)
MACHINE_INIT(machine_at_olivetti_m250e_init)
MACHINE_INIT(machine_at_olivetti_pcs286_init)
MACHINE_INIT(machine_at_olivetti_pcs286s_ti_init)
MACHINE_INIT(machine_at_olivetti_pcs386sx_init)

static uint8_t
read_a(void)
{
    port_out(0x70, 0x0a, clock_nvr);
    return port_in(0x71, clock_nvr) & 0x7f;
}

static void
write_reg(uint8_t reg, uint8_t value)
{
    port_out(0x70, reg, clock_nvr);
    port_out(0x71, value, clock_nvr);
}

static void
write_a(uint8_t value)
{
    write_reg(0x0a, value);
}

int
main(void)
{
    device_t at_clock = nvr_at_device;
    int      before, after;

    at_clock.local = NVR_AT;
    assert(nvr_at_device.init(&at_clock) && clock_nvr && port_in && port_out);

    /* Every value can be stored over every other one. */
    for (before = 0; before < 0x80; before++) {
        for (after = 0; after < 0x80; after++) {
            clock_nvr->regs[0x0a] = (uint8_t) before;
            write_a((uint8_t) after);
            if (read_a() != after) {
                fprintf(stderr, "register A: wrote %02x over %02x, read %02x\n", after, before, read_a());
                return 1;
            }
        }
    }

    /* Rate selection 0 stops the periodic interrupt; other rates restart it. */
    write_a(0x26);
    assert(timer_is_enabled(periodic));
    write_a(0x20);
    assert(!timer_is_enabled(periodic));
    write_a(0x26);
    assert(timer_is_enabled(periodic));

    /* A divider held in reset stops it too, and the clock can leave it. */
    write_a(0x70);
    assert(!timer_is_enabled(periodic));
    write_a(0x26);
    assert(timer_is_enabled(periodic));

    /* UIP is read-only. */
    write_a(0xa6);
    assert((clock_nvr->regs[0x0a] & 0x80) == 0);

    /* An update announced by UIP reaches the time registers... */
    write_reg(0x0b, 0x02);
    clock_nvr->regs[0x00] = 0x55;
    clock_nvr->tick(clock_nvr);
    assert(port_in(0x71, clock_nvr) == 0x02);
    port_out(0x70, 0x0a, clock_nvr);
    assert(port_in(0x71, clock_nvr) & 0x80);
    update->callback(update->priv);
    assert(clock_nvr->regs[0x00] == 0x00);
    update->callback(update->priv);
    assert(clock_nvr->regs[0x0c] & 0x10);
    clock_nvr->regs[0x0c] = 0;

    /* ...unless SET is written before the transfer. */
    clock_nvr->tick(clock_nvr);
    write_reg(0x0b, 0x82);
    clock_nvr->regs[0x00] = 0x55;
    port_out(0x70, 0x0a, clock_nvr);
    assert(!(port_in(0x71, clock_nvr) & 0x80));
    update->callback(update->priv);
    if (clock_nvr->regs[0x00] != 0x55) {
        fprintf(stderr, "SET did not inhibit the pending update\n");
        return 1;
    }
    assert(!(clock_nvr->regs[0x0c] & 0x10));

    /* Updates resume once SET is cleared. */
    write_reg(0x0b, 0x02);
    clock_nvr->tick(clock_nvr);
    update->callback(update->priv);
    assert(clock_nvr->regs[0x00] == 0x00);

    printf("rtc registers A and B: all checks passed\n");
    return 0;
}
