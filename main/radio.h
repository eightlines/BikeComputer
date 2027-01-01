// Runs the ESP32-S3's Bluetooth radio as an ANT+ receiver for two sensors.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "ant_frame.h"

typedef struct {
    uint8_t data[ANT_FRAME_LEN];
    int rssi;
} radio_frame_t;

// Device numbers may be 0 if not known yet.
bool radio_start(uint16_t bike, uint16_t strap);
void radio_set_bike(uint16_t device);
void radio_set_strap(uint16_t device);
void radio_prefer_strap(bool prefer);   // which one wins when their messages clash
bool radio_read(radio_frame_t *frame);  // false if nothing is waiting
int radio_switch_ms(void);              // time taken to change pattern
int radio_missed(void);                 // changes that needed more than one try
