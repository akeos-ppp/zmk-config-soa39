/* TPS43-201A-S / IQS572-B000, Azoteq datasheet sections 8.7–8.10.
 * Read sensor coordinates only. Nickey's software recognizes the gestures. */
#include "pad.h"
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/byteorder.h>


LOG_MODULE_REGISTER(soa39_tps);
#define TPS DT_NODELABEL(tps)
#define FLAGS 0x000f
#define ACK 0x0431
#define SETUP 0x058e
#define EVENTS 0x058f
#define RESOLUTION 0x066e
#define IDLE_EVENTS (BIT(6) | BIT(2) | BIT(0))
#define SLOTS 5
#define STRIDE 7

static const struct i2c_dt_spec bus = I2C_DT_SPEC_GET(TPS);
static const struct gpio_dt_spec rdy = GPIO_DT_SPEC_GET(TPS, rdy_gpios);
static struct gpio_callback irq;
static uint16_t extent[2];
static bool configured, contact;
#ifdef CONFIG_SHIELD_SOA39_R
#define ROLE right_pad
#else
#define ROLE left_pad
#endif
static void service(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(report_work, service);

static int read_reg(uint16_t reg, uint8_t *out, size_t len) {
    uint8_t address[2];
    sys_put_be16(reg, address);
    return i2c_write_read_dt(&bus, address, sizeof(address), out, len);
}

static int write_reg(uint16_t reg, uint8_t value) {
    const uint8_t cmd[] = {reg >> 8, reg & 0xff, value};
    return i2c_write_dt(&bus, cmd, sizeof(cmd));
}

static int setup(bool reset) {
    uint8_t resolution[4], settings;
    int err = reset ? write_reg(ACK, BIT(7) | BIT(5)) : 0;
    if (!err) err = read_reg(RESOLUTION, resolution, sizeof(resolution));
    if (!err) {
        extent[0] = sys_get_be16(resolution);
        extent[1] = sys_get_be16(resolution + 2);
        if (!extent[0] || !extent[1]) return -EINVAL;
        err = write_reg(EVENTS, IDLE_EVENTS);
    }
    if (!err) err = read_reg(SETUP, &settings, 1);
    if (!err) err = write_reg(SETUP, settings | BIT(6));
    return err;
}

/* Scale from the particular TPS43 module's resolution to the coordinates
 * used by the Nickey thresholds. Mount orientation applies to all gestures. */
static int32_t scaled(int32_t x, int32_t y, unsigned axis, bool delta) {
    unsigned from = DT_PROP(TPS, swap_xy) ? 1 - axis : axis;
    int32_t raw = from ? y : x;
    bool flip = axis ? DT_PROP(TPS, invert_y) : DT_PROP(TPS, invert_x);
    if (flip) raw = delta ? -raw : extent[from] - MIN(raw, extent[from]);
    return (int64_t)raw * (axis ? 3072 : 2457) / extent[from];
}

static void decode(const uint8_t *buf, struct pad_frame *f) {
    const int16_t dx = (int16_t)sys_get_be16(buf+3), dy = (int16_t)sys_get_be16(buf+5);
    f->count = MIN(buf[2], SLOTS);
    f->dx = CLAMP(scaled(dx,dy,0,true), INT16_MIN, INT16_MAX);
    f->dy = CLAMP(scaled(dx,dy,1,true), INT16_MIN, INT16_MAX);
    f->x[0] = f->x[1] = f->y[0] = f->y[1] = UINT16_MAX;
    for (unsigned i=0, found=0; i<SLOTS && found<MIN(2,f->count); i++) {
        const uint8_t *slot = buf+7+i*STRIDE;
        uint16_t x = sys_get_be16(slot), y = sys_get_be16(slot+2);
        if (x == UINT16_MAX || y == UINT16_MAX) continue;
        f->x[found] = scaled(x,y,0,false);
        f->y[found++] = scaled(x,y,1,false);
    }
}

static void release_contacts(void) {
    ROLE.reset();
    contact = false;
}

static void service(struct k_work *work) {
    /* End at slot 5 Y. For taps and swipes the first two valid slots suffice. */
    uint8_t report[7 + (SLOTS-1)*STRIDE + 4];
    struct pad_frame frame;
    int err = read_reg(FLAGS, report, sizeof(report));
    if (!err && (!configured || (report[0] & BIT(7)))) {
        release_contacts();
        err = setup(report[0] & BIT(7));
        configured = !err;
    }
    if (!err) {
        decode(report, &frame);
        if ((frame.count != 0) != contact) {
            /* Stream while touching so a stationary 600 ms hold gets frames;
             * unoccupied, RDY only wakes the host when an event occurs. */
            err = write_reg(EVENTS, frame.count ? 0 : IDLE_EVENTS);
            if (!err) contact = frame.count != 0;
        }
    }
    /* The TPS43 closes its communications window on this address-only write.
     * A NACK on this last transaction is normal. */
    const uint8_t end_window[] = {0xee, 0xee};
    i2c_write_dt(&bus, end_window, sizeof(end_window));
    if (!err) {
        ROLE.process(&frame);
        return;
    }
    if (configured) release_contacts();
    configured = false;
    /* A new RDY edge can always wake the worker before this fallback. */
    k_work_schedule(&report_work, K_SECONDS(2));
}

static void ready(const struct device *dev, struct gpio_callback *cb, uint32_t pins) {
    k_work_reschedule(&report_work, K_NO_WAIT);
}

static int initialize(const struct device *dev) {
    if (!i2c_is_ready_dt(&bus) || !gpio_is_ready_dt(&rdy)) return -ENODEV;
    ROLE.init(dev);
    int err = gpio_pin_configure_dt(&rdy, GPIO_INPUT);
    if (err) return err;
    gpio_init_callback(&irq, ready, BIT(rdy.pin));
    err = gpio_add_callback(rdy.port, &irq);
    if (err) return err;
    err = gpio_pin_interrupt_configure_dt(&rdy, GPIO_INT_EDGE_TO_ACTIVE);
    if (!err) k_work_schedule(&report_work, K_MSEC(100));
    return err;
}
DEVICE_DT_DEFINE(TPS, initialize,NULL,NULL,NULL,POST_KERNEL,81,NULL);
