/* Compile the pinned Nickey recognizer with each half's own thresholds and
 * timers. No IQS9151 device exists in this tree, so its register driver is
 * never instantiated. Each logical device owns its pending button releases. */
#include "pad.h"
#include "iqs9151.c"

static struct iqs9151_data state;

static void init_profile(const struct device *device) {
    state.dev = device;
    k_work_init_delayable(&state.one_finger_click_work, iqs9151_one_finger_click_work_cb);
    k_work_init_delayable(&state.two_finger_click_work, iqs9151_two_finger_click_work_cb);
    k_work_init_delayable(&state.three_finger_click_work, iqs9151_three_finger_click_work_cb);
    k_work_init_delayable(&state.inertia_cursor_work, iqs9151_inertia_cursor_work_cb);
    k_work_init_delayable(&state.inertia_scroll_work, iqs9151_inertia_scroll_work_cb);
    iqs9151_reset_gesture_states(&state, device, false);
}

static void reset_profile(void) {
    if (state.two_finger.mode == IQS9151_2F_MODE_PINCH) {
        iqs9151_report_key_event(state.dev, INPUT_BTN_7, false, true, K_FOREVER);
    }
    const struct iqs9151_frame reset = {.info_flags = IQS9151_INFO_SHOW_RESET};
    iqs9151_handle_show_reset(&state, &reset);
}

static void process(const struct pad_frame *sample) {
    struct iqs9151_frame frame = {
        .finger_count = sample->count, .trackpad_flags = sample->count,
        .rel_x = sample->dx, .rel_y = sample->dy,
        .finger1_x = sample->x[0], .finger1_y = sample->y[0],
        .finger2_x = sample->x[1], .finger2_y = sample->y[1],
    };
    if (sample->count) {
        frame.info_flags |= IQS9151_INFO_GLOBAL_TP_TOUCH;
        frame.trackpad_flags |= IQS9151_TP_FINGER1_CONFIDENCE;
    }
    if (sample->count >= 2) {
        frame.trackpad_flags |= IQS9151_TP_FINGER2_CONFIDENCE;
    }
    if (sample->dx || sample->dy) {
        frame.trackpad_flags |= IQS9151_TP_MOVEMENT_DETECTED;
    }
    iqs9151_process_frame(&state, &frame, k_uptime_get());
    iqs9151_drag_layer_sync(&state);
}

const struct pad_role PAD_ROLE = {init_profile, process, reset_profile};
