// LILYGO T-Display-S3 AMOLED: RM67162 panel, 240 x 536 in portrait, over QSPI.
#pragma once
#include <stdint.h>

#include "esp_err.h"
#include "ui.h"

esp_err_t display_init(void);
void display_set_brightness(uint8_t level);  // 0-255
void display_draw(const ui_model_t *model);
