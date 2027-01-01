// SRAM AXS gear and heart-rate display over ANT+, for the LILYGO T-Display-S3 AMOLED.
// No ANT chip: the ESP32-S3's own radio does the receiving.
//
// Receive only: it listens to what the sensors broadcast to bike computers.
// Radio library: https://github.com/RaemondBW/esp32-ant (Apache-2.0)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"

#include "ant_frame.h"
#include "bike.h"
#include "display.h"
#include "heart.h"
#include "heart_zone.h"
#include "location.h"
#include "nav_demo.h"
#include "radio.h"
#include "ride.h"
#include "shifting.h"
#include "ui.h"

#define PIN_BOOT_BUTTON 0
#define PIN_BACK_BUTTON 21  // the other front button; not fitted on touch versions

#define LOST_AFTER_MS   5000
#define BPM_LOST_MS     10000  // longer, as the bike and strap clash every 17 s or so
#define NOTE_MS         2000
#define REFUSED_MS      900
#define STATS_MS        5000
#define DEMO_STEP_MS    900
#define DIM_AFTER_MS    60000
#define BRIGHT          200
#define DIM             50

#define PRESS_MS        40
#define DEMO_HOLD_MS    1000
#define FORGET_HOLD_MS  5000
#define RIDE_UPDATE_MS  10000

#define GPS_LOST_MS     5000
#define NAV_DEMO_MS     200    // how often the demo rider moves
#define NAV_DEMO_SPEED  5.0f   // m/s
#define NAV_DEMO_ROAD_SPEED 8.0f

#define COMPONENT_REAR_MECH 2

static const char *TAG = "axs";

typedef struct {
    uint16_t device;
    int rssi;
    uint8_t page[8];
} message_t;

static bool s_radio_up;
static ant_sensor_t s_sensor, s_strap;
static ant_decoder_t s_decoder;
static ui_model_t s_model;
static int64_t s_last_heard, s_note_until, s_refused_until;
static int64_t s_bpm_at;
static int s_rssi, s_strap_rssi, s_strap_count;
static ride_t s_ride;

static int64_t now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

// Shows the rear derailleur's battery, unless another one is lower.
static void choose_battery(const shifting_battery_t *b)
{
    if (b->component < 0 || b->component > 4) return;
    s_model.batteries[b->component] = *b;
    const shifting_battery_t *show = &s_model.batteries[COMPONENT_REAR_MECH];
    for (int i = 0; i <= 4; i++)
        if (s_model.batteries[i].status > show->status && (s_model.batteries[i].status >= 4 || !show->status))
            show = &s_model.batteries[i];
    s_model.battery = *show;
}

static void handle(const message_t *m)
{
    static uint8_t last_page[256][8];
    static bool seen[256];
    static int device = -1;
    static int last_event = -1;

    if (m->device != device) {
        const bool changed = device != -1;
        device = m->device;
        last_event = -1;
        memset(seen, 0, sizeof(seen));
        if (changed) {  // a different bike, so start again
            memset(&s_model, 0, sizeof(s_model));
            memset(&s_ride, 0, sizeof(s_ride));
        }
        ESP_LOGI(TAG, "Found shifting system, ANT+ ID %u, signal %d dBm", m->device, m->rssi);
    }
    s_model.found = s_model.live = true;
    s_last_heard = now_ms();
    s_rssi = m->rssi;

    // Handle each page only when it changes. The raw bytes are logged because
    // the decoder has not been checked against a real AXS capture yet.
    const uint8_t id = m->page[0];
    if (seen[id] && memcmp(last_page[id], m->page, 8) == 0) return;
    seen[id] = true;
    memcpy(last_page[id], m->page, 8);
    ESP_LOG_BUFFER_HEX(TAG, m->page, 8);

    shifting_status_t s;
    shifting_event_t e;
    shifting_battery_t b;
    if (shifting_decode_status(m->page, &s)) {
        // A refused shift changes one of these counts but not the gear.
        const shifting_status_t *was = &s_model.gear;
        if (was->rear && s.rear == was->rear && s.front == was->front) {
            const int refused = s.refused_harder != was->refused_harder ? 2
                              : s.refused_easier != was->refused_easier ? 1 : 0;
            if (refused) {
                s_model.refused = refused;
                s_refused_until = now_ms() + REFUSED_MS;
            }
        } else {
            s_model.refused = 0;
        }
        s_model.gear = s;
        ride_gear_page(&s_ride, &s_model.ride, m->page[1], &s);
        ESP_LOGI(TAG, "GEAR rear=%d/%d front=%d/%d", s.rear, s.rear_total, s.front, s.front_total);
    } else if (shifting_decode_event(m->page, &e)) {
        static const char *const types[] = { "press", "double press", "long press", "event" };
        if (last_event >= 0 && e.count != last_event) {
            snprintf(s_model.note, sizeof(s_model.note), "Button %u %s", e.id, types[e.type]);
            s_note_until = now_ms() + NOTE_MS;
            ESP_LOGI(TAG, "%s", s_model.note);
        }
        last_event = e.count;
    } else if (shifting_decode_battery(m->page, &b)) {
        choose_battery(&b);
        ESP_LOGI(TAG, "BATTERY component=%d mv=%d status=%d", b.component, b.millivolts, b.status);
    }
}

static void save_sensor(const char *key, const ant_sensor_t *sensor)
{
    nvs_handle_t nvs;
    if (nvs_open("axs", NVS_READWRITE, &nvs) != ESP_OK) return;
    if (nvs_set_blob(nvs, key, sensor, sizeof(*sensor)) == ESP_OK) nvs_commit(nvs);
    nvs_close(nvs);
}

static bool load_sensor(const char *key, ant_sensor_t *sensor)
{
    nvs_handle_t nvs;
    size_t size = sizeof(*sensor);
    if (nvs_open("axs", NVS_READONLY, &nvs) != ESP_OK) return false;
    const esp_err_t err = nvs_get_blob(nvs, key, sensor, &size);
    nvs_close(nvs);
    return err == ESP_OK && size == sizeof(*sensor);
}

// Saves the gear page's fixed parts, which only happens once per drivetrain.
static void save_shape(void)
{
    static uint8_t saved[8];
    static int agreed = 0;
    if (!s_decoder.have_gear) return;
    const uint8_t *now = s_decoder.shape;
    if (now[2] == saved[2] && now[4] == saved[4]) {
        if (agreed < 5 && ++agreed == 5) {  // seen often enough to be sure
            nvs_handle_t nvs;
            uint8_t old[8] = { 0 };
            size_t size = sizeof(old);
            if (nvs_open("axs", NVS_READWRITE, &nvs) != ESP_OK) return;
            nvs_get_blob(nvs, "shape", old, &size);
            if ((old[2] != now[2] || old[4] != now[4]) &&
                nvs_set_blob(nvs, "shape", now, 8) == ESP_OK) nvs_commit(nvs);
            nvs_close(nvs);
        }
        return;
    }
    memcpy(saved, now, 8);
    agreed = 0;
}

static void load_shape(void)
{
    nvs_handle_t nvs;
    size_t size = sizeof(s_decoder.shape);
    if (nvs_open("axs", NVS_READONLY, &nvs) != ESP_OK) return;
    s_decoder.have_shape = nvs_get_blob(nvs, "shape", s_decoder.shape, &size) == ESP_OK &&
                           size == sizeof(s_decoder.shape) &&
                           ant_page_plausible(s_decoder.shape);
    nvs_close(nvs);
}

// Finding a new sensor needs one intact frame. After that it's remembered, and
// damaged frames are enough. A different bike takes over once this one is gone.
static void find_sensor(const uint8_t *frame)
{
    if (s_model.live || !ant_frame_crc_ok(frame)) return;
    const ant_sensor_t heard = { .device = (uint16_t)(frame[2] << 8 | frame[3]),
                                 .type = frame[4], .trans = frame[5] };
    if ((heard.type & 0x7F) != SHIFTING_DEVICE_TYPE) return;
    if (CONFIG_AXS_SENSOR_ID && heard.device != (CONFIG_AXS_SENSOR_ID & 0xFFFF)) return;
    if (heard.device == s_sensor.device && heard.type == s_sensor.type &&
        heard.trans == s_sensor.trans) return;
    memset(&s_sensor, 0, sizeof(s_sensor));
    s_sensor = heard;
    memset(&s_decoder, 0, sizeof(s_decoder));
    save_sensor("sensor", &s_sensor);
    radio_set_bike(s_sensor.device);
    ESP_LOGI(TAG, "Remembering sensor %u", s_sensor.device);
}

// Remembers the first strap heard, so it won't pick up another rider's later.
static void find_strap(const uint8_t *frame)
{
    if (s_strap.device || (frame[4] & 0x7F) != HEART_DEVICE_TYPE || !ant_frame_crc_ok(frame)) return;
    memset(&s_strap, 0, sizeof(s_strap));
    s_strap.device = (uint16_t)(frame[2] << 8 | frame[3]);
    s_strap.type = frame[4];
    s_strap.trans = frame[5];
    save_sensor("strap", &s_strap);
    radio_set_strap(s_strap.device);
    ESP_LOGI(TAG, "Remembering heart-rate strap %u%s", s_strap.device,
             s_strap.device == HEART_RATE_ID ? ", as set in bike.h" : "");
}

static bool read_strap(const radio_frame_t *f)
{
    find_strap(f->data);
    if (!s_strap.device) return false;
    const int bpm = heart_decode(f->data, &s_strap, s_model.bpm);
    if (bpm < 0) return false;
    s_strap_count++;
    s_strap_rssi = f->rssi;
    if (heart_plausible(bpm, 0)) {
        s_model.bpm = bpm;
        s_bpm_at = now_ms();
    }
    return true;
}

static void read_radio(void)
{
    static struct { unsigned ok, repaired, bad; } count;
    static int64_t next_stats;

    radio_frame_t f;
    while (radio_read(&f)) {
        if (read_strap(&f)) continue;
        find_sensor(f.data);
        if (!s_sensor.device) continue;

        uint8_t frame[ANT_FRAME_LEN];
        memcpy(frame, f.data, sizeof(frame));
        const ant_frame_result_t result = ant_decode(&s_decoder, frame, &s_sensor, now_ms());
        if (result == ANT_FRAME_OTHER) continue;
        if (result == ANT_FRAME_BAD) {
            count.bad++;
            ESP_LOG_BUFFER_HEX_LEVEL("damaged", f.data + 4, ANT_FRAME_LEN - 4, ESP_LOG_INFO);
            continue;
        }
        if (result == ANT_FRAME_OK) count.ok++;
        else count.repaired++;
        save_shape();

        message_t m = { .device = s_sensor.device, .rssi = f.rssi };
        memcpy(m.page, frame + ANT_FRAME_PAGE, sizeof(m.page));
        handle(&m);
    }

    if (now_ms() >= next_stats) {
        next_stats = now_ms() + STATS_MS;
        if (count.ok || count.repaired || count.bad)
            ESP_LOGI(TAG, "Last 5 s: %u good, %u repaired, %u damaged (20 expected), %d dBm",
                     count.ok, count.repaired, count.bad, s_rssi);
        if (s_strap_count)
            ESP_LOGI(TAG, "HEART %d bpm, %d messages (about 5 expected), %d dBm, pattern change %d ms, %d retries",
                     s_model.bpm, s_strap_count, s_strap_rssi, radio_switch_ms(), radio_missed());
        s_strap_count = 0;
        memset(&count, 0, sizeof(count));
    }
}

// Made-up gears, stepping up and down the cassette, to check the screen.
static void demo_step(ui_model_t *demo)
{
    // Up through 11 gears in the small ring, then down all 12 in the big one.
    static int step = 0;
    const bool big = step >= 11;
    *demo = (ui_model_t){
        .demo = true,
        .gear = { .rear = big ? 23 - step : step + 1, .rear_total = 12,
                  .front = big ? 2 : 1, .front_total = 2 },
        .batteries = { [1] = { 1, 7500, 4 }, [2] = { 2, 8000, 2 }, [3] = { 3, 3000, 1 } },
        .ride = { .shifts = 214 + step, .front_shifts = 18, .refused = 3, .seconds = 5040,
                  .cog_seconds = { 60, 90, 180, 300, 480, 720, 960, 900, 660, 420, 180, 90 },
                  .top_front = 2, .top_rear = 7, .bpm_average = 126, .bpm_max = 158,
                  .zone_seconds = { 420, 1260, 2100, 900, 180 } },
    };
    for (int i = 0; i < UI_HISTORY; i++) {  // a made-up climb and recovery
        const int t = (i + step * 4) % 176;
        demo->bpm_history[i] = (uint8_t)(88 + (t < 120 ? t * 72 / 120 : (176 - t) * 72 / 56));
    }
    demo->bpm = demo->bpm_history[UI_HISTORY - 1];
    step = (step + 1) % 23;
}

static const nav_settings_t nav_settings = {
    .junction_m = CONFIG_NAV_JUNCTION_METRES,
    .warn_m = CONFIG_NAV_WARN_METRES,
    .window_m = CONFIG_NAV_AHEAD_METRES,
    .segment_m = CONFIG_NAV_SEGMENT_METRES,
    .slow = CONFIG_NAV_SLOW_KMH / 3.6f,
};

// Follows the GPS, or a made-up rider in the demo. Returns the view to show.
static const nav_view_t *navigate(bool demo, int64_t now)
{
    static nav_t live, made_up;
    static nav_demo_t rider;
    static nav_view_t live_view, demo_view;
    static int64_t fix_at = -1, demo_next, demo_clock;
    static bool started, was_demo;

    if (!started) {
        started = true;
        nav_init(&live, &map_data, &nav_settings);
        live_view.title = map_data.title;
        live_view.map = &map_data;
        live_view.edge = -1;
    }
    nav_fix_t fix;
    if (location_read(&fix)) {
        nav_update(&live, &fix, now, &live_view);
        fix_at = now;
    } else if (fix_at >= 0 && now - fix_at > GPS_LOST_MS) {
        live_view.mode = NAV_NO_FIX;
    }

    if (demo && !was_demo) {
        nav_demo_init(&rider, &map_data, nav_demo_start(&map_data));
        nav_init(&made_up, &map_data, &nav_settings);
        demo_next = demo_clock = 0;
    }
    was_demo = demo;
    if (!demo) return &live_view;
    if (now >= demo_next) {
        demo_next = now + NAV_DEMO_MS;
        demo_clock += NAV_DEMO_MS * CONFIG_NAV_DEMO_RATE;  // its clock runs fast too
        const float speed = map_data.roads ? NAV_DEMO_ROAD_SPEED : NAV_DEMO_SPEED;
        fix = nav_demo_move(&rider, speed * NAV_DEMO_MS / 1000 * CONFIG_NAV_DEMO_RATE, speed);
        nav_update(&made_up, &fix, demo_clock, &demo_view);
    }
    return &demo_view;
}

// Returns how long the button was held, once it's released, or 0.
static int64_t button_released(int pin, int64_t *down_since)
{
    const int64_t now = now_ms();
    if (gpio_get_level(pin) == 0) {
        if (!*down_since) *down_since = now;
        return 0;
    }
    const int64_t held = *down_since ? now - *down_since : 0;
    *down_since = 0;
    return held >= PRESS_MS ? held : 0;
}

static void forget_sensor(void)
{
    ESP_LOGW(TAG, "Forgetting the sensor and restarting");
    nvs_handle_t nvs;
    if (nvs_open("axs", NVS_READWRITE, &nvs) == ESP_OK) {
        nvs_erase_all(nvs);
        nvs_commit(nvs);
        nvs_close(nvs);
    }
    esp_restart();
}

static void start_radio(void)
{
    s_radio_up = radio_start(s_sensor.device ? s_sensor.device : (uint16_t)(CONFIG_AXS_SENSOR_ID & 0xFFFF),
                             s_strap.device);
    if (s_radio_up) return;
    ESP_LOGE(TAG, "The ANT radio did not start");
    snprintf(s_model.note, sizeof(s_model.note), "Radio did not start");
    s_note_until = INT64_MAX;
}

void app_main(void)
{
    // The Bluetooth controller keeps its radio calibration in NVS.
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    const gpio_config_t button = {
        .pin_bit_mask = 1ULL << PIN_BOOT_BUTTON | 1ULL << PIN_BACK_BUTTON,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&button));

    if (load_sensor("sensor", &s_sensor)) {
        if (CONFIG_AXS_SENSOR_ID && s_sensor.device != (CONFIG_AXS_SENSOR_ID & 0xFFFF))
            memset(&s_sensor, 0, sizeof(s_sensor));
        else
            ESP_LOGI(TAG, "Looking for remembered sensor %u", s_sensor.device);
        if (s_sensor.device) load_shape();
    }

    // Without a working screen, the log output still works.
    if (display_init() != ESP_OK) ESP_LOGE(TAG, "The display did not start");
    load_sensor("strap", &s_strap);
    const int age = age_when_built(CONFIG_AXS_BIRTH_YEAR, __DATE__);
    const int floors[HEART_ZONES] = { CONFIG_AXS_ZONE_1, CONFIG_AXS_ZONE_2, CONFIG_AXS_ZONE_3,
                                      CONFIG_AXS_ZONE_4, CONFIG_AXS_ZONE_5 };
    const heart_zone_t zone = heart_zone(age, CONFIG_AXS_MAX_HEART_RATE, CONFIG_AXS_HEART_LOW,
                                         CONFIG_AXS_HEART_TARGET, CONFIG_AXS_HEART_HIGH, floors);
    ESP_LOGI(TAG, "Heart-rate zones start at %d, %d, %d, %d and %d, maximum %d", zone.floor[0],
             zone.floor[1], zone.floor[2], zone.floor[3], zone.floor[4], zone.max);
    start_radio();
    if (location_start() != ESP_OK) ESP_LOGE(TAG, "The GPS port did not start");

    // Static, as they are too big for the stack to hold comfortably.
    static ui_model_t demo, shown, view;
    memset(&shown, 0xFF, sizeof(shown));  // forces the first draw
    bool demo_on = false;
    int64_t demo_next = 0, last_active = now_ms();
    int brightness = -1, page = UI_PAGE_GEARS;
    int64_t boot_down = 0, back_down = 0, last_tick = now_ms(), ride_next = 0, bpm_next = 0;
    const int point_ms = CONFIG_AXS_HEART_GRAPH_MINUTES * 60000 / UI_HISTORY;
    int64_t point_next = now_ms() + point_ms;
    int point_sum = 0, point_count = 0;

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(20));
        if (s_radio_up) read_radio();

        const int64_t now = now_ms();
        if (s_model.live && now - s_last_heard > LOST_AFTER_MS) {
            s_model.live = false;
            ESP_LOGI(TAG, "Signal lost");
        }
        if (s_model.bpm && now - s_bpm_at > BPM_LOST_MS) s_model.bpm = 0;
        if (s_model.bpm && now >= bpm_next) {
            bpm_next = now + 1000;
            ride_add_bpm(&s_ride, &s_model.ride, s_model.bpm,
                         heart_zone_of(&zone, s_model.bpm));
        }
        if (s_model.bpm) {
            point_sum += s_model.bpm;
            point_count++;
        }
        if (now >= point_next) {  // next point on the graph
            point_next = now + point_ms;
            memmove(s_model.bpm_history, s_model.bpm_history + 1, UI_HISTORY - 1);
            s_model.bpm_history[UI_HISTORY - 1] = point_count ? point_sum / point_count : 0;
            point_sum = point_count = 0;
        }
        if (s_model.refused && now > s_refused_until) s_model.refused = 0;
        if (s_model.note[0] && now > s_note_until) memset(s_model.note, 0, sizeof(s_model.note));

        // BOOT: press for the next page, hold 1 s for the demo, 5 s to forget the bike.
        const int64_t boot = button_released(PIN_BOOT_BUTTON, &boot_down);
        const int64_t back = button_released(PIN_BACK_BUTTON, &back_down);
        if (boot >= FORGET_HOLD_MS) forget_sensor();
        if (boot >= DEMO_HOLD_MS) {
            demo_on = !demo_on;
            demo_next = 0;
        } else if (boot) {
            page = (page + 1) % UI_PAGES;
        }
        if (back) page = (page + UI_PAGES - 1) % UI_PAGES;
        if (boot || back) {
            last_active = now;
            ride_next = 0;
        }

        if (s_model.live) ride_add_time(&s_ride, (uint32_t)(now - last_tick));
        last_tick = now;
        if (now >= ride_next) {
            ride_next = now + RIDE_UPDATE_MS;
            ride_sum_up(&s_ride, &s_model.ride);
        }
        if (demo_on && now >= demo_next) {
            demo_step(&demo);
            demo_next = now + DEMO_STEP_MS;
        }

        const nav_view_t *nav = navigate(demo_on, now);
        memcpy(&view, demo_on ? &demo : &s_model, sizeof(view));
        if (page == UI_PAGE_NAV || page == UI_PAGE_TUBE) memcpy(&view.nav, nav, sizeof(view.nav));  // else no redraws
#ifdef CONFIG_NAV_MILES
        view.miles = true;
#endif
#ifdef CONFIG_NAV_HEADING_UP
        view.heading_up = true;
#endif
        view.page = page;
        radio_prefer_strap(page == UI_PAGE_HEART);
        view.zone = zone;
        view.history_minutes = CONFIG_AXS_HEART_GRAPH_MINUTES;
        if (memcmp(&shown, &view, sizeof(shown)) != 0) {
            memcpy(&shown, &view, sizeof(shown));
            display_draw(&shown);
        }

        // Dim when idle, to protect the AMOLED from burn-in.
        const bool moving = nav->mode == NAV_TRAIL || nav->mode == NAV_JUNCTION;
        if (demo_on || s_model.live || moving) last_active = now;
        const int wanted = now - last_active > DIM_AFTER_MS ? DIM : BRIGHT;
        if (wanted != brightness) {
            brightness = wanted;
            display_set_brightness((uint8_t)brightness);
        }
    }
}
