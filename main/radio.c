// Uses the radio driver from https://github.com/RaemondBW/esp32-ant directly.
// Its own protocol engine drops damaged frames and can't change start pattern.
#include "radio.h"

#include <string.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include "ant_espphy.h"
#include "bike.h"
#include "heart.h"
#include "radio_plan.h"
#include "shifting.h"

#define ANT_PLUS_MHZ 2457

#if CONFIG_AXS_BETTER_SYNC
#define AXS_BETTER_SYNC 1
#else
#define AXS_BETTER_SYNC 0
#endif

// The Bluetooth controller's control register, and the bit its own stop command
// uses to end a receive.
#define BLE_CONTROL       (*(volatile uint32_t *)0x60031000u)
#define BLE_CONTROL_ABORT (1u << 26)

#define ABORT_REPEAT_MS 6
#define CHANGE_LIMIT_MS 60
#define MAX_RESTARTS    3

static const char *TAG = "radio";
static ant_espphy_t s_phy;
static QueueHandle_t s_frames;
static volatile uint16_t s_bike, s_strap;
static volatile bool s_prefer_strap;
static volatile int s_switch_ms, s_missed;
static int s_restarts;

static uint16_t strap_or_hint(void)
{
    return s_strap ? s_strap : HEART_RATE_ID;
}

// Each pattern gets a made-up address, which comes back with every frame to say
// which pattern was in use.
static void set_pattern(listen_t what)
{
    const uint16_t device = what == LISTEN_BIKE ? s_bike : strap_or_hint();
    const uint8_t high = (uint8_t)(device >> 8);
    const uint8_t any[4] = { 0xAA, 0xAA, 0xA6, 0xC5 }, one[4] = { 0xAA, 0xA6, 0xC5, high };
    const uint8_t tag[4] = { 0xA6, 0xC5, high, (uint8_t)what };

    // Ask for enough bytes to cover whatever follows the pattern on air.
    ant_phy_rx_cfg_t cfg = { .addr_len = 6, .payload_len = what == LISTEN_ANY ? 11 : 10 };
    memcpy(cfg.address, tag, sizeof(tag));
    memset(cfg.mask, 0xFF, sizeof(cfg.mask));

    s_phy.rx_cfg = cfg;
    memcpy(s_phy.sync, tag, sizeof(tag));
    s_phy.sync_skip = 0;
    memcpy(s_phy.sync_override, what == LISTEN_ANY ? any : one, sizeof(any));
    s_phy.sync_override_on = true;
}

// Changes the start pattern while receiving.
//
// The driver would stop and restart the receiver, but the controller's stop
// command sends a single abort signal, and if that is missed the radio stays
// stuck. Without a stop command, an aborted receive starts again by itself and
// picks up the new pattern, so send the signal here and repeat it if needed.
// Runs on the controller's core, so its interrupts can't touch the register
// halfway through.
static bool change_pattern(listen_t what)
{
    const int64_t start = esp_timer_get_time();
    const uint32_t starts = s_phy.sched_hook_calls;

    for (int ms = 0; ms < CHANGE_LIMIT_MS; ms++) {
        if (ms % ABORT_REPEAT_MS == 0) {
            portDISABLE_INTERRUPTS();
            const bool waiting = s_phy.sched_hook_calls == starts;
            if (waiting) {
                if (ms == 0) set_pattern(what);
                else s_missed++;
                BLE_CONTROL |= BLE_CONTROL_ABORT;
            }
            portENABLE_INTERRUPTS();
        }
        vTaskDelay(1);
        if (s_phy.sched_hook_calls != starts) {
            const int took = (int)((esp_timer_get_time() - start + 999) / 1000);
            s_switch_ms = s_switch_ms ? (s_switch_ms * 7 + took + 7) / 8 : took;
            return true;
        }
    }
    return false;
}

static bool start_receiver(listen_t what)
{
    if (ant_espphy_init(&s_phy) != ANT_ESPPHY_OK) return false;
    s_phy.tap_on = true;
    ant_phy_tune(&s_phy.phy, ANT_PLUS_MHZ);
    set_pattern(what);
    ant_phy_rx_enable(&s_phy.phy, true);
    return s_phy.mode == ANT_ESPPHY_MODE_RX;
}

// Last resort: switch the whole Bluetooth controller off and on.
static void restart_radio(listen_t what)
{
    s_restarts++;
    ESP_LOGW(TAG, "Radio stopped responding; restarting it (%d)", s_restarts);
    if (s_restarts == MAX_RESTARTS)
        ESP_LOGW(TAG, "Heart rate is off until reset, to keep the gears working");
    ant_espphy_deinit(&s_phy);
    while (!start_receiver(what)) {
        ant_espphy_deinit(&s_phy);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

// Puts a captured frame back into its normal layout.
static bool unpack(const ant_espphy_rx_t *rx, uint8_t out[ANT_FRAME_LEN])
{
    const bool any = rx->body[3] == LISTEN_ANY;
    if (rx->len != (any ? 19 : 18)) return false;  // caught in the middle of a change
    out[0] = 0xA6;
    out[1] = 0xC5;
    if (any) {
        memcpy(out + 2, rx->body + 4, ANT_FRAME_LEN - 2);
    } else {
        out[2] = rx->body[2];
        memcpy(out + 3, rx->body + 4, ANT_FRAME_LEN - 3);
    }
    return true;
}

static bool is_from(const uint8_t *f, uint16_t device, uint8_t type)
{
    return device && ant_within((uint8_t)(device >> 8), f[2]) && ant_within((uint8_t)device, f[3]) &&
           ant_within(type, f[4]);
}

static void radio_task(void *arg)
{
    plan_t plan;
    plan_init(&plan, ant_espphy_ticks());
    listen_t now_on = LISTEN_ANY;
    uint16_t bike = 0, strap = 0;

    while (true) {
        ant_espphy_rx_t rx;
        while (ant_espphy_tap_poll(&s_phy, &rx, NULL)) {
            radio_frame_t frame = { .rssi = rx.rssi };
            if (!unpack(&rx, frame.data)) continue;
            // Only trust the timing of frames that are clearly ours.
            if (is_from(frame.data, s_bike, SHIFTING_DEVICE_TYPE))
                plan_heard(&plan, LISTEN_BIKE, rx.tick);
            else if (is_from(frame.data, strap_or_hint(), HEART_DEVICE_TYPE))
                plan_heard(&plan, LISTEN_STRAP, rx.tick);
            xQueueSend(s_frames, &frame, 0);
        }

        plan.bike_known = AXS_BETTER_SYNC && s_bike;
        plan.prefer_strap = s_prefer_strap;
        plan.strap_known = s_strap != 0;
        plan.strap_hinted = HEART_RATE_ID != 0;
        if (s_switch_ms) plan.switch_time = TICKS(s_switch_ms > 40 ? 40 : s_switch_ms);

        listen_t want = plan_next(&plan, ant_espphy_ticks());
        if (s_restarts >= MAX_RESTARTS && plan.bike_known) want = LISTEN_BIKE;
        const uint16_t strap_now = strap_or_hint();
        const bool changed = (want == LISTEN_BIKE && bike != s_bike) ||
                             (want == LISTEN_STRAP && strap != strap_now);
        if (want != now_on || changed) {
            now_on = want;
            bike = s_bike;
            strap = strap_now;
            if (!change_pattern(want)) restart_radio(want);
        }
        vTaskDelay(1);
    }
}

bool radio_start(uint16_t bike, uint16_t strap)
{
    s_bike = bike;
    s_strap = strap;
    s_frames = xQueueCreate(32, sizeof(radio_frame_t));
    if (!s_frames || !start_receiver(LISTEN_ANY)) return false;
    esp_log_level_set("ant_espphy", ESP_LOG_WARN);
    if (xTaskCreatePinnedToCore(radio_task, "radio", 4096, NULL, configMAX_PRIORITIES - 3, NULL,
                                CONFIG_BT_CTRL_PINNED_TO_CORE) !=
        pdPASS) return false;
    ESP_LOGI(TAG, "Listening for bike %u and heart-rate strap %u", bike, strap_or_hint());
    return true;
}

void radio_set_bike(uint16_t device) { s_bike = device; }
void radio_set_strap(uint16_t device) { s_strap = device; }
void radio_prefer_strap(bool prefer) { s_prefer_strap = prefer; }
bool radio_read(radio_frame_t *frame) { return xQueueReceive(s_frames, frame, 0) == pdTRUE; }
int radio_switch_ms(void) { return s_switch_ms; }
int radio_missed(void) { return s_missed; }
