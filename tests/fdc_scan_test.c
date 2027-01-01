/* BluMach modifications: rtzor, Project BluMach, 2026. */
/* Runs the production uPD765 command engine, track engine and raw image
 * reader on a generated 720K disk. Timers, DMA, IRQ and the user interface are
 * bounded test doubles; no firmware or guest media is used.
 *
 * Expected values: Western Digital WD37C65C data sheet (11-14-90), section
 * 16.8 "Scan Commands" and Table 34, p. 31-38/31-39.
 */
#include <assert.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "cpu.h"
#include <86box/86box.h>
#include <86box/crc.h>
#include <86box/device.h>
#include <86box/dma.h>
#include <86box/timer.h>
#include <86box/fdd.h>
#include <86box/fdc.h>
#include <86box/fdc_scan.h>
#include <86box/machine.h>

#define IMAGE  "fdc_scan_test.img"
#define SECTOR 512

/* --- Emulator state used by the sources under test. --- */
uint64_t        tsc;
uint64_t        TIMER_USEC = 1ULL << 32; /* One tick per microsecond. */
int             machine;
const machine_t machines[1];
cpu_state_t     cpu_state;
int             is486, isa_cycles, fdd_sounds_enabled;

/* --- Timers. --- */
#define MAX_TIMERS 32
static pc_timer_t *timers[MAX_TIMERS];
static int         timer_count;

void
timer_add(pc_timer_t *timer, void (*callback)(void *priv), void *priv, int start_timer)
{
    int i;

    memset(timer, 0, sizeof(*timer));
    timer->callback = callback;
    timer->priv     = priv;
    timer->flags    = start_timer ? TIMER_ENABLED : 0;
    for (i = 0; i < timer_count; i++)
        if (timers[i] == timer)
            return;
    assert(timer_count < MAX_TIMERS);
    timers[timer_count++] = timer;
}

void
timer_enable(pc_timer_t *timer)
{
    timer->flags |= TIMER_ENABLED;
}

void
timer_disable(pc_timer_t *timer)
{
    timer->flags &= ~TIMER_ENABLED;
}

/* --- IRQ and DMA. --- */
static int      irq_pending;
static uint8_t  dma_data[4 * SECTOR];
static unsigned dma_length, dma_position;

void
picint_common(uint16_t num, int level, int set, uint8_t *irq_state)
{
    (void) level;
    (void) irq_state;
    if (num & (1 << 6))
        irq_pending = set;
}

int
dma_channel_read(int channel)
{
    int value;

    assert(channel == 2);
    if (dma_position >= dma_length)
        return DMA_NODATA;
    value = dma_data[dma_position++];
    return (dma_position == dma_length) ? (value | DMA_OVER) : value;
}

int
dma_channel_write(int channel, uint16_t val)
{
    (void) channel;
    (void) val;
    return 0;
}

int  dma_mode(int channel) { (void) channel; return 0x4a; }
int  dma_get_drq(int channel) { (void) channel; return 0; }
void dma_set_drq(int channel, int set) { (void) channel; (void) set; }

/* --- Ports. --- */
static uint8_t (*port_in)(uint16_t addr, void *priv);
static void (*port_out)(uint16_t addr, uint8_t val, void *priv);
static void *port_priv;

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
    (void) size; (void) inw; (void) inl; (void) outw; (void) outl;
    if ((base & 0xfff0) == 0x03f0) {
        port_in   = inb;
        port_out  = outb;
        port_priv = priv;
    }
}

void
io_removehandler(uint16_t base, uint16_t size,
                 uint8_t (*inb)(uint16_t port, void *priv),
                 uint16_t (*inw)(uint16_t port, void *priv),
                 uint32_t (*inl)(uint16_t port, void *priv),
                 void (*outb)(uint16_t port, uint8_t val, void *priv),
                 void (*outw)(uint16_t port, uint16_t val, void *priv),
                 void (*outl)(uint16_t port, uint32_t val, void *priv),
                 void *priv)
{
    (void) base; (void) size; (void) inb; (void) inw; (void) inl;
    (void) outb; (void) outw; (void) outl; (void) priv;
}

/* --- Everything else the sources refer to and this test does not use. --- */
const device_t device_none, device_internal;
const device_t fdc_b215_device, fdc_pii151b_device, fdc_pii158b_device;
const device_t fdc_compaticard_i_device, fdc_compaticard_ii_device, fdc_monster_device;

void
fatal(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt); vfprintf(stderr, fmt, args); va_end(args);
    abort();
}
void
pclog(const char *fmt, ...)
{
    (void) fmt;
}
FILE       *plat_fopen(const char *path, const char *mode) { return fopen(path, mode); }
char       *nvr_path(char *str) { return str; }
char       *path_get_extension(char *s) { char *dot = strrchr(s, '.'); return dot ? (dot + 1) : s; }
uint8_t     random_generate(void) { return 0; }
const char *machine_getname(int m) { (void) m; return ""; }
int         machine_at_if386sx_init(const machine_t *model) { (void) model; return 0; }
int         device_available(const device_t *dev) { (void) dev; return 0; }
int         device_has_config(const device_t *dev) { (void) dev; return 0; }
const char *device_get_internal_name(const device_t *dev) { (void) dev; return ""; }
void       *device_add_inst(const device_t *dev, int inst) { (void) dev; (void) inst; return NULL; }

void ui_sb_update_icon(int tag, int active) { (void) tag; (void) active; }
void ui_sb_update_icon_state(int tag, int state) { (void) tag; (void) state; }
void ui_sb_update_icon_wp(int tag, int state) { (void) tag; (void) state; }
void ui_sb_update_icon_write(int tag, int write) { (void) tag; (void) write; }

double fdd_audio_get_seek_time(int drive, int count, int down) { (void) drive; (void) count; (void) down; return 1000.0; }
void   fdd_audio_init(void) { }
void   fdd_audio_play_multi_track_seek(int drive, int from, int to) { (void) drive; (void) from; (void) to; }
void   fdd_audio_set_motor_enable(int drive, int enable) { (void) drive; (void) enable; }

void fdd_tape_init(void) { }
void fdd_tape_eject(void) { }
int  fdd_tape_present(int drive) { (void) drive; return 0; }
int  fdd_tape_get_flags(int drive) { (void) drive; return 0; }
int  fdd_tape_step(int drive, int steps) { (void) drive; (void) steps; return 0; }
int  fdd_tape_track0(int drive) { (void) drive; return 0; }
void fdd_tape_set_fdc(void *fdc) { (void) fdc; }

void fdi_load(int drive, char *fn) { (void) drive; (void) fn; }
void fdi_close(int drive) { (void) drive; }
void fdi_set_fdc(void *fdc) { (void) fdc; }
void imd_init(void) { }
void imd_load(int drive, char *fn) { (void) drive; (void) fn; }
void imd_close(int drive) { (void) drive; }
void imd_set_fdc(void *fdc) { (void) fdc; }
void mfm_load(int drive, char *fn) { (void) drive; (void) fn; }
void mfm_close(int drive) { (void) drive; }
void mfm_set_fdc(void *fdc) { (void) fdc; }
void pcjs_init(void) { }
void pcjs_load(int drive, char *fn) { (void) drive; (void) fn; }
void pcjs_close(int drive) { (void) drive; }
void td0_init(void) { }
void td0_load(int drive, char *fn) { (void) drive; (void) fn; }
void td0_close(int drive) { (void) drive; }

int  floppy_ioctl_open(int d, int *t, int *h, int *s, int *r) { (void) d; (void) t; (void) h; (void) s; (void) r; return 0; }
void floppy_ioctl_close(int d) { (void) d; }
int  floppy_ioctl_read_sector(int d, int t, int h, int s, uint8_t *b) { (void) d; (void) t; (void) h; (void) s; (void) b; return 0; }
int  floppy_ioctl_write_sector(int d, int t, int h, int s, const uint8_t *b) { (void) d; (void) t; (void) h; (void) s; (void) b; return 0; }
void fdd_set_host_device(int drive, const char *path) { (void) drive; (void) path; }

/* --- Test proper. --- */
static void
run_until_irq(void)
{
    int events;

    for (events = 0; !irq_pending; events++) {
        pc_timer_t *next = NULL;
        int         i;

        for (i = 0; i < timer_count; i++)
            if ((timers[i]->flags & TIMER_ENABLED) &&
                (!next || TIMER_LESS_THAN(timers[i], next)))
                next = timers[i];
        assert(next && (events < 20000000));
        if ((int64_t) (next->ts_integer - tsc) > 0)
            tsc = next->ts_integer;
        timer_disable(next);
        next->callback(next->priv);
    }
}

static void
command(const uint8_t *bytes, int count)
{
    while (count--)
        port_out(0x3f5, *bytes++, port_priv);
}

static void
result(uint8_t *bytes, int count)
{
    irq_pending = 0;
    while (count--) {
        assert((port_in(0x3f4, port_priv) & 0xc0) == 0xc0);
        *bytes++ = port_in(0x3f5, port_priv);
    }
}

static unsigned checks;

/* Scans from sector r to eot of cylinder 0, head 0, with `length` bytes of
 * dma_data, and checks ST0, ST1, ST2 and R. */
static void
scan(uint8_t code, int r, int eot, int stp, unsigned length, int st0, int st1, int st2, int end_r)
{
    const uint8_t bytes[9] = { (uint8_t) (0x40 | code), 0, 0, 0, (uint8_t) r, 2, (uint8_t) eot, 0x1b, (uint8_t) stp };
    uint8_t       st[7];

    dma_length   = length;
    dma_position = 0;
    command(bytes, 9);
    run_until_irq();
    result(st, 7);
    if ((st[0] != st0) || (st[1] != st1) || (st[2] != st2) || (st[5] != end_r)) {
        fprintf(stderr, "scan %02x r=%d eot=%d stp=%d: got %02x %02x %02x r=%d, expected %02x %02x %02x r=%d\n",
                code, r, eot, stp, st[0], st[1], st[2], st[5], st0, st1, st2, end_r);
        exit(1);
    }
    checks++;
}

static void
fill(int sector, int value)
{
    memset(&dma_data[(sector - 1) * SECTOR], value, SECTOR);
}

#define EQUAL 0x11
#define LOW   0x19
#define HIGH  0x1d
#define SN    0x04
#define SH    0x08

static void
scan_suite(void)
{
    /* Every sector s of the disk is filled with 10h + s; the last byte of
     * sector 4 is FFh. One sector is supplied, so TC comes with its last byte
     * and R in the result is the next sector. */
    fill(1, 0x11);
    scan(EQUAL, 1, 9, 1, SECTOR, 0, 0, SH, 2);
    scan(LOW, 1, 9, 1, SECTOR, 0, 0, SH, 2);
    scan(HIGH, 1, 9, 1, SECTOR, 0, 0, SH, 2);

    fill(1, 0x12); /* Drive < processor. */
    scan(EQUAL, 1, 9, 1, SECTOR, 0, 0, SN, 2);
    scan(LOW, 1, 9, 1, SECTOR, 0, 0, 0, 2);
    scan(HIGH, 1, 9, 1, SECTOR, 0, 0, SN, 2);

    fill(1, 0x10); /* Drive > processor. */
    scan(LOW, 1, 9, 1, SECTOR, 0, 0, SN, 2);
    scan(HIGH, 1, 9, 1, SECTOR, 0, 0, 0, 2);

    /* One byte is enough to miss, wherever it is. */
    fill(1, 0x11);
    dma_data[SECTOR - 1] = 0x00;
    scan(EQUAL, 1, 9, 1, SECTOR, 0, 0, SN, 2);
    dma_data[SECTOR - 1] = 0x11;
    dma_data[0]          = 0x00;
    scan(EQUAL, 1, 9, 1, SECTOR, 0, 0, SN, 2);
    dma_data[0] = 0x12;
    dma_data[1] = 0x10; /* Lower and higher bytes in one sector. */
    scan(LOW, 1, 9, 1, SECTOR, 0, 0, SN, 2);
    scan(HIGH, 1, 9, 1, SECTOR, 0, 0, SN, 2);

    /* FFh always meets the condition, from memory or from the drive. */
    fill(1, 0xff);
    dma_data[0] = 0x11;
    scan(EQUAL, 1, 9, 1, SECTOR, 0, 0, SH, 2);
    fill(1, 0x14);
    dma_data[SECTOR - 1] = 0x00;
    scan(EQUAL, 4, 9, 1, SECTOR, 0, 0, SH, 5);
    scan(LOW, 4, 9, 1, SECTOR, 0, 0, SH, 5);

    /* The scan goes on until a sector meets the condition. */
    fill(1, 0x00);
    fill(2, 0x12);
    scan(EQUAL, 1, 9, 1, 4 * SECTOR, 0, 0, SH, 2);
    /* STP = 2 compares sectors 1 and 3. */
    fill(2, 0x13);
    scan(EQUAL, 1, 9, 2, 4 * SECTOR, 0, 0, SH, 3);
    /* None does, up to EOT. */
    fill(2, 0x00);
    scan(EQUAL, 1, 2, 1, 4 * SECTOR, 0, 0, SN, 1);
    /* STP = 2 from sector 5 steps over EOT = 8: sectors 5, 7 and 9 miss, 11
     * does not exist and the command ends abnormally (p. 31-39). */
    fill(3, 0x00);
    fill(4, 0x00);
    scan(EQUAL, 5, 8, 2, 4 * SECTOR, 0x40, 0x04, 0, 11);
}

static void
bring_up(int turbo)
{
    static const uint8_t specify[3]     = { 0x03, 0xdf, 0x02 };
    static const uint8_t recalibrate[2] = { 0x07, 0x00 };
    static const uint8_t sense          = 0x08;
    uint8_t              st[2];

    /* The image reader lists the sectors for turbo mode while loading. */
    fdd_set_turbo(0, turbo);
    fdd_load(0, IMAGE);

    port_out(0x3f2, 0x00, port_priv);
    port_out(0x3f2, 0x1c, port_priv); /* Out of reset, DMA on, motor A on. */
    port_out(0x3f7, 0x02, port_priv); /* 250 kbit/s. */
    run_until_irq();
    for (int i = 0; i < 4; i++) {
        command(&sense, 1);
        result(st, 2);
    }
    command(specify, 3);
    command(recalibrate, 2);
    run_until_irq();
    command(&sense, 1);
    result(st, 2);
    assert((st[0] == 0x20) && (st[1] == 0));
}

int
main(void)
{
    static uint8_t sector[SECTOR];
    fdc_t         *fdc;
    FILE          *fp = fopen(IMAGE, "wb");
    int            turbo;

    assert(fp);
    for (int i = 0; i < (80 * 2 * 9); i++) {
        memset(sector, 0x11 + (i % 9), SECTOR);
        if ((i % 9) == 3)
            sector[SECTOR - 1] = 0xff;
        assert(fwrite(sector, SECTOR, 1, fp) == 1);
    }
    fclose(fp);

    fdc = (fdc_t *) fdc_at_device.init(&fdc_at_device);
    assert(fdc && port_in && port_out);
    fdd_set_type(0, fdd_get_from_internal_name("35_2dd"));
    fdd_reset();
    fdd_init();

    for (turbo = 0; turbo < 2; turbo++) {
        printf("turbo %d\n", turbo);
        bring_up(turbo);
        scan_suite();
        fdd_close(0);
    }

    remove(IMAGE);
    printf("fdc scan: %u checks\n", checks);
    return 0;
}
