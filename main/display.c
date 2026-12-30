// Pins and start-up sequence follow LILYGO's examples:
// https://github.com/Xinyuan-LilyGO/T-Display-S3-AMOLED
#include "display.h"

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define PIN_CS     6
#define PIN_SCK    47
#define PIN_D0     18
#define PIN_D1     7
#define PIN_D2     48
#define PIN_D3     5
#define PIN_RESET  17
#define PIN_ENABLE 38  // panel power on the touch version, an LED on the other

#define PIXEL_CLOCK_HZ (75 * 1000 * 1000)

// The screen is drawn in strips, so no external RAM is needed.
#define STRIP_ROWS  60
#define STRIP_BYTES (UI_WIDTH * STRIP_ROWS * sizeof(uint16_t))

// On this bus a command travels as: opcode, 0x00, command, 0x00.
#define CMD(c)    (0x02 << 24 | (c) << 8)
#define PIXELS(c) (0x32 << 24 | (c) << 8)

static const char *TAG = "display";
static esp_lcd_panel_io_handle_t s_io;
static SemaphoreHandle_t s_strip_sent;
static uint16_t *s_strip;

static bool on_strip_sent(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *data, void *ctx)
{
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(s_strip_sent, &woken);
    return woken == pdTRUE;
}

static esp_err_t command(uint8_t cmd, const uint8_t *data, size_t len)
{
    return esp_lcd_panel_io_tx_param(s_io, CMD(cmd), data, len);
}

static esp_err_t command1(uint8_t cmd, uint8_t value)
{
    return command(cmd, &value, 1);
}

esp_err_t display_init(void)
{
    s_strip = heap_caps_malloc(STRIP_BYTES, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    s_strip_sent = xSemaphoreCreateBinary();
    ESP_RETURN_ON_FALSE(s_strip && s_strip_sent, ESP_ERR_NO_MEM, TAG, "out of memory");

    const gpio_config_t outputs = {
        .pin_bit_mask = 1ULL << PIN_RESET | 1ULL << PIN_ENABLE,
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&outputs), TAG, "gpio");
    gpio_set_level(PIN_ENABLE, 1);
    gpio_set_level(PIN_RESET, 0);
    vTaskDelay(pdMS_TO_TICKS(300));
    gpio_set_level(PIN_RESET, 1);
    vTaskDelay(pdMS_TO_TICKS(200));

    const spi_bus_config_t bus = {
        .sclk_io_num = PIN_SCK,
        .data0_io_num = PIN_D0,
        .data1_io_num = PIN_D1,
        .data2_io_num = PIN_D2,
        .data3_io_num = PIN_D3,
        .max_transfer_sz = STRIP_BYTES,
        .flags = SPICOMMON_BUSFLAG_QUAD,
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO), TAG, "spi bus");

    const esp_lcd_panel_io_spi_config_t io = {
        .cs_gpio_num = PIN_CS,
        .dc_gpio_num = -1,
        .spi_mode = 0,
        .pclk_hz = PIXEL_CLOCK_HZ,
        .trans_queue_depth = 4,
        .on_color_trans_done = on_strip_sent,
        .lcd_cmd_bits = 32,
        .lcd_param_bits = 8,
        .flags.quad_mode = true,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io, &s_io),
                        TAG, "panel io");

    // LILYGO sends the start-up sequence three times because it can fail once.
    for (int i = 0; i < 3; i++) {
        ESP_RETURN_ON_ERROR(command(0x11, NULL, 0), TAG, "wake");  // sleep out
        vTaskDelay(pdMS_TO_TICKS(120));
        ESP_RETURN_ON_ERROR(command1(0x3A, 0x55), TAG, "format");  // 16-bit colour
        ESP_RETURN_ON_ERROR(command1(0x36, 0x00), TAG, "rotate");  // portrait
        ESP_RETURN_ON_ERROR(command1(0x51, 0x00), TAG, "dark");    // hide startup noise
        ESP_RETURN_ON_ERROR(command(0x29, NULL, 0), TAG, "on");    // display on
        vTaskDelay(pdMS_TO_TICKS(120));
    }
    return ESP_OK;
}

void display_set_brightness(uint8_t level)
{
    if (s_io) command1(0x51, level);
}

void display_draw(const ui_model_t *model)
{
    if (!s_io) return;
    const int x1 = UI_WIDTH - 1;
    const uint8_t columns[] = { 0, 0, x1 >> 8, x1 & 0xFF };
    for (int y = 0; y < UI_HEIGHT; y += STRIP_ROWS) {
        const int count = UI_HEIGHT - y < STRIP_ROWS ? UI_HEIGHT - y : STRIP_ROWS;
        const int y1 = y + count - 1;
        const uint8_t rows[] = { y >> 8, y & 0xFF, y1 >> 8, y1 & 0xFF };
        ui_render(model, s_strip, y, count);
        if (command(0x2A, columns, 4) != ESP_OK || command(0x2B, rows, 4) != ESP_OK) return;
        if (esp_lcd_panel_io_tx_color(s_io, PIXELS(0x2C), s_strip,
                                      UI_WIDTH * count * sizeof(uint16_t)) != ESP_OK) return;
        xSemaphoreTake(s_strip_sent, portMAX_DELAY);
    }
}
