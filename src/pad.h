#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <zephyr/device.h>

struct pad_frame {
    uint8_t count;
    int16_t dx, dy;
    uint16_t x[2], y[2];
};

struct pad_role {
    void (*init)(const struct device *);
    void (*process)(const struct pad_frame *);
    void (*reset)(void);
};
extern const struct pad_role right_pad, left_pad;
