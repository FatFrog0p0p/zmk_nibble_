/* SPDX-License-Identifier: MIT */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/drivers/display.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>

#include <zmk/activity.h>
#include <zmk/battery.h>
#include <zmk/ble.h>
#include <zmk/event_manager.h>
#include <zmk/events/activity_state_changed.h>
#include <zmk/events/battery_state_changed.h>
#include <zmk/events/ble_active_profile_changed.h>
#include <zmk/events/hid_indicators_changed.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/events/usb_conn_state_changed.h>
#include <zmk/hid_indicators.h>
#include <zmk/keymap.h>
#include <zmk/usb.h>
#include <zmk/workqueue.h>

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 32
#define FN_LAYER 1
#define CAPS_LOCK_MASK BIT(1)
#define BIG_LED DT_NODELABEL(nibble_status_leds)
#define TAP_MS 140

static const struct device *const oled = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));

enum indicator { RED, GREEN, BLUE, INDICATOR_COUNT };

static const struct gpio_dt_spec leds[INDICATOR_COUNT] = {
    [RED] = GPIO_DT_SPEC_GET(BIG_LED, red_gpios),
    [GREEN] = GPIO_DT_SPEC_GET(BIG_LED, green_gpios),
#if defined(CONFIG_NIBBLE_BIG_LED_BLUE)
    [BLUE] = GPIO_DT_SPEC_GET(BIG_LED, blue_gpios),
#endif
};

static bool led_ready[INDICATOR_COUNT];
static bool led_on[INDICATOR_COUNT];
static bool oled_ready;
static bool oled_on;
static atomic_t key_presses;
static atomic_t started;

static uint8_t frame[SCREEN_WIDTH * SCREEN_HEIGHT / 8];

static const struct {
    char character;
    uint8_t columns[5];
} font[] = {
    {'0', {0x3e, 0x51, 0x49, 0x45, 0x3e}},
    {'1', {0x00, 0x42, 0x7f, 0x40, 0x00}},
    {'2', {0x62, 0x51, 0x49, 0x49, 0x46}},
    {'3', {0x22, 0x41, 0x49, 0x49, 0x36}},
    {'4', {0x18, 0x14, 0x12, 0x7f, 0x10}},
    {'5', {0x2f, 0x49, 0x49, 0x49, 0x31}},
    {'6', {0x3e, 0x49, 0x49, 0x49, 0x32}},
    {'7', {0x01, 0x71, 0x09, 0x05, 0x03}},
    {'8', {0x36, 0x49, 0x49, 0x49, 0x36}},
    {'9', {0x26, 0x49, 0x49, 0x49, 0x3e}},
    {'A', {0x7e, 0x11, 0x11, 0x11, 0x7e}},
    {'B', {0x7f, 0x49, 0x49, 0x49, 0x36}},
    {'F', {0x7f, 0x09, 0x09, 0x09, 0x01}},
    {'N', {0x7f, 0x02, 0x04, 0x08, 0x7f}},
    {'O', {0x3e, 0x41, 0x41, 0x41, 0x3e}},
    {'S', {0x26, 0x49, 0x49, 0x49, 0x32}},
    {'T', {0x01, 0x01, 0x7f, 0x01, 0x01}},
    {'U', {0x3f, 0x40, 0x40, 0x40, 0x3f}},
    {'%', {0x23, 0x13, 0x08, 0x64, 0x62}},
    {'+', {0x08, 0x08, 0x3e, 0x08, 0x08}},
    {'-', {0x08, 0x08, 0x08, 0x08, 0x08}},
};

static void pixel(unsigned x, unsigned y) {
    if (x < SCREEN_WIDTH && y < SCREEN_HEIGHT) {
        frame[(y / 8) * SCREEN_WIDTH + x] |= BIT(y % 8);
    }
}

static void text_at(unsigned x, unsigned y, const char *text) {
    for (; *text != '\0'; text++, x += 6) {
        for (size_t glyph = 0; glyph < ARRAY_SIZE(font); glyph++) {
            if (font[glyph].character != *text) {
                continue;
            }

            for (unsigned col = 0; col < 5; col++) {
                for (unsigned row = 0; row < 7; row++) {
                    if (font[glyph].columns[col] & BIT(row)) {
                        pixel(x + col, y + row);
                    }
                }
            }
            break;
        }
    }
}

static void sprite_at(unsigned x, unsigned y, const char *const *rows, size_t row_count) {
    for (size_t row = 0; row < row_count; row++) {
        for (size_t col = 0; rows[row][col] != '\0'; col++) {
            if (rows[row][col] == '#') {
                for (unsigned dy = 0; dy < 2; dy++) {
                    pixel(x + col * 2, y + row * 2 + dy);
                    pixel(x + col * 2 + 1, y + row * 2 + dy);
                }
            }
        }
    }
}

static void draw_cat(unsigned pose) {
    static const char *const face[] = {
        "    ##           ##",
        "   #  #         #  #",
        "   #   #########   #",
        "  #                 #",
        "  #   ##       ##   #",
        "  #   ##   #   ##   #",
        "  #       # #       #",
        "   ##             ##",
    };
    static const char *const paw[] = {" ## ", "#  #", "####"};
    static const char *const drums[] = {
        "   ########    ########",
        "   #      #    #      #",
        "    ######      ######",
    };

    sprite_at(8, 2, face, ARRAY_SIZE(face));
    sprite_at(17, pose == 1 ? 20 : 16, paw, ARRAY_SIZE(paw));
    sprite_at(39, pose == 2 ? 20 : 16, paw, ARRAY_SIZE(paw));
    sprite_at(6, 26, drums, ARRAY_SIZE(drums));
}

struct screen_state {
    uint8_t battery;
    bool bluetooth;
    bool usb;
    bool fn;
    unsigned pose;
};

static int draw_screen(struct screen_state state) {
    char battery_text[12];
    char link_text[12];
    snprintf(battery_text, sizeof(battery_text), "BAT %u%%", (unsigned)state.battery);
    snprintf(link_text, sizeof(link_text), "BT%c USB%c", state.bluetooth ? '+' : '-',
             state.usb ? '+' : '-');

    memset(frame, 0, sizeof(frame));
    draw_cat(state.pose);
    text_at(69, 2, battery_text);
    text_at(69, 12, link_text);
    text_at(69, 22, state.fn ? "FN ON" : "FN OFF");

    const struct display_buffer_descriptor buffer = {
        .buf_size = sizeof(frame),
        .width = SCREEN_WIDTH,
        .height = SCREEN_HEIGHT,
        .pitch = SCREEN_WIDTH,
    };
    return display_write(oled, 0, 0, &buffer, frame);
}

static void set_led(enum indicator led, bool on) {
    if (led_ready[led] && on != led_on[led] && gpio_pin_set_dt(&leds[led], on) == 0) {
        led_on[led] = on;
    }
}

static void refresh(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(status_work, refresh);

static void refresh(struct k_work *work) {
    ARG_UNUSED(work);
    static struct screen_state previous;
    static atomic_val_t last_key_presses;
    static int64_t tap_until;

    if (zmk_activity_get_state() != ZMK_ACTIVITY_ACTIVE) {
        set_led(RED, false);
        set_led(GREEN, false);
        set_led(BLUE, false);
        if (oled_on && display_blanking_on(oled) == 0) {
            oled_on = false;
        }
        return;
    }

    const int64_t now = k_uptime_get();
    atomic_val_t presses = atomic_get(&key_presses);
    if (presses != last_key_presses) {
        tap_until = now + TAP_MS;
        last_key_presses = presses;
    }

    struct screen_state current = {
        .battery = zmk_battery_state_of_charge(),
        .bluetooth = zmk_ble_active_profile_is_connected(),
        .usb = zmk_usb_is_hid_ready(),
        .fn = zmk_keymap_layer_active(FN_LAYER),
        .pose = now < tap_until ? 1 + (presses & 1) : 0,
    };

    set_led(RED, (current.bluetooth || current.usb) &&
                     (zmk_hid_indicators_get_current_profile() & CAPS_LOCK_MASK));
    set_led(GREEN, current.battery == 100);
    set_led(BLUE, current.fn);

    if (oled_ready &&
        (!oled_on || current.battery != previous.battery ||
         current.bluetooth != previous.bluetooth || current.usb != previous.usb ||
         current.fn != previous.fn || current.pose != previous.pose) &&
        draw_screen(current) == 0) {
        previous = current;
        if (!oled_on && display_blanking_off(oled) == 0) {
            oled_on = true;
        }
    }

    if (current.pose) {
        k_work_schedule_for_queue(zmk_workqueue_lowprio_work_q(), &status_work,
                                  K_MSEC(tap_until - now));
    }
}

static int status_event(const zmk_event_t *event) {
    const struct zmk_position_state_changed *position = as_zmk_position_state_changed(event);
    if (position && position->state) {
        atomic_inc(&key_presses);
    }
    if (atomic_get(&started)) {
        k_work_reschedule_for_queue(zmk_workqueue_lowprio_work_q(), &status_work, K_NO_WAIT);
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(nibble_status, status_event);
ZMK_SUBSCRIPTION(nibble_status, zmk_activity_state_changed);
ZMK_SUBSCRIPTION(nibble_status, zmk_battery_state_changed);
ZMK_SUBSCRIPTION(nibble_status, zmk_ble_active_profile_changed);
ZMK_SUBSCRIPTION(nibble_status, zmk_hid_indicators_changed);
ZMK_SUBSCRIPTION(nibble_status, zmk_layer_state_changed);
ZMK_SUBSCRIPTION(nibble_status, zmk_position_state_changed);
ZMK_SUBSCRIPTION(nibble_status, zmk_usb_conn_state_changed);

static int status_init(void) {
    for (enum indicator led = RED; led < INDICATOR_COUNT; led++) {
        led_ready[led] = leds[led].port && gpio_is_ready_dt(&leds[led]) &&
                         gpio_pin_configure_dt(&leds[led], GPIO_OUTPUT_INACTIVE) == 0;
    }

    oled_ready = device_is_ready(oled);
    if (oled_ready) {
        display_blanking_on(oled);
    }
    atomic_set(&started, 1);
    k_work_schedule_for_queue(zmk_workqueue_lowprio_work_q(), &status_work, K_MSEC(250));
    return 0;
}

SYS_INIT(status_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);
