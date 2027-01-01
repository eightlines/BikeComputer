#include "location.h"

#include "driver/uart.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "gps.h"

#define PORT       UART_NUM_1
#define REPORT_US  (10 * 1000000LL)

static const char *TAG = "gps";
static bool s_running;

esp_err_t location_start(void)
{
    if (CONFIG_NAV_GPS_RX_PIN < 0) {
        ESP_LOGI(TAG, "No GPS pin set, so the trail page only has its demo");
        return ESP_OK;
    }
    const uart_config_t config = {
        .baud_rate = CONFIG_NAV_GPS_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_RETURN_ON_ERROR(uart_driver_install(PORT, 2048, 0, 0, NULL, 0), TAG, "driver");
    ESP_RETURN_ON_ERROR(uart_param_config(PORT, &config), TAG, "settings");
    ESP_RETURN_ON_ERROR(uart_set_pin(PORT, UART_PIN_NO_CHANGE, CONFIG_NAV_GPS_RX_PIN,
                                     UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE), TAG, "pin");
    s_running = true;
    return ESP_OK;
}

bool location_read(nav_fix_t *fix)
{
    static gps_t gps;
    static nav_fix_t latest;
    static bool has_fix;
    static int64_t report_at = REPORT_US;
    if (!s_running) return false;

    bool fresh = false;
    uint8_t bytes[128];
    int n;
    while ((n = uart_read_bytes(PORT, bytes, sizeof(bytes), 0)) > 0)
        for (int i = 0; i < n; i++) {
            bool valid = false;
            if (!gps_feed(&gps, (char)bytes[i], &latest, &valid)) continue;
            has_fix = valid;
            fresh = valid;
        }
    if (esp_timer_get_time() >= report_at) {
        report_at = esp_timer_get_time() + REPORT_US;
        if (!has_fix) ESP_LOGI(TAG, "No fix yet, %u sentences heard%s", gps.sentences,
                               gps.sentences ? "" : ": check the pin and baud rate");
    }
    if (fresh) *fix = latest;
    return fresh;
}
