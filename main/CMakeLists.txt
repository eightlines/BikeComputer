# Rebuilt settings are picked up whenever this file changes.
idf_component_register(SRCS "location.c" "map_data.c" "nav.c" "font_nav.c" "main.c" "radio.c" "display.c" "ui.c" "font.c"
                       INCLUDE_DIRS "."
                       REQUIRES ant nvs_flash esp_lcd esp_timer driver)
