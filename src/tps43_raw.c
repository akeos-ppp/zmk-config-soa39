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
/* The sensor may stretch SCL or fail to respond. Only this thread waits on
 * I2C. Gesture processing stays on the same queue as Nickey's hold timers. */
static struct k_thread sensor_thread;
K_THREAD_STACK_DEFINE(sensor_stack, 2048);
K_SEM_DEFINE(window_ready, 0, 1);
K_SEM_DEFINE(delivered, 0, 1);
static struct pad_frame sample;
static bool reset_gestures, have_sample;

static void deliver(struct k_work *work) {
    if (reset_gestures) ROLE.reset();
    if (have_sample) ROLE.process(&sample);
    k_sem_give(&delivered);
}
static K_WORK_DEFINE(delivery, deliver);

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

static int read_window(void) {
    /* End at slot 5 Y. For taps and swipes the first two valid slots suffice. */
    uint8_t report[7 + (SLOTS-1)*STRIDE + 4];
    int err = read_reg(FLAGS, report, sizeof(report));
    if (err && !configured) {
        /* A sleeping IQS572 can NACK the address that wakes it (§8.8.2). */
        k_sleep(K_MSEC(1));
        err = read_reg(FLAGS, report, sizeof(report));
    }
    if (err) return err;
    if (!configured || (report[0] & BIT(7))) {
        reset_gestures = true;
        contact = false;
        err = setup(report[0] & BIT(7));
        configured = !err;
    }
    if (!err && !(report[0] & BIT(7))) {
        decode(report, &sample);
        if ((sample.count != 0) != contact) {
            /* Stream while touching so a stationary 600 ms hold gets frames;
             * unoccupied, RDY only wakes the host when an event occurs. */
            err = write_reg(EVENTS, sample.count ? 0 : IDLE_EVENTS);
            if (!err) contact = sample.count != 0;
        }
        have_sample = !err;
    }
    /* IQS5xx-B000 §8.7: write one data byte to 0xEEEE, then STOP. */
    int end_err = write_reg(0xeeee, 0);
    return err ? err : end_err;
}

static void poll_sensor(void *a, void *b, void *c) {
    while (true) {
        k_sem_take(&window_ready, configured ? K_FOREVER : K_SECONDS(2));
        reset_gestures = false;
        have_sample = false;
        int err = read_window();
        if (err) {
            reset_gestures |= configured;
            have_sample = false;
            contact = configured = false;
        }
        if ((reset_gestures || have_sample) && k_work_submit(&delivery) >= 0) {
            /* Keep sample stable until the existing gesture queue consumes it. */
            k_sem_take(&delivered, K_FOREVER);
        }
        if (err) k_sleep(K_MSEC(100));
    }
}

static void ready(const struct device *dev, struct gpio_callback *cb, uint32_t pins) {
    k_sem_give(&window_ready);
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
    if (err) return err;
    k_sem_give(&window_ready);
    k_thread_create(&sensor_thread, sensor_stack, K_THREAD_STACK_SIZEOF(sensor_stack),
                    poll_sensor, NULL, NULL, NULL, K_PRIO_PREEMPT(10), 0, K_MSEC(100));
    return 0;
}
DEVICE_DT_DEFINE(TPS, initialize,NULL,NULL,NULL,POST_KERNEL,81,NULL);
