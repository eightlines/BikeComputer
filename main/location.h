// Position fixes from a GPS receiver on a serial port, set in menuconfig.
#pragma once
#include <stdbool.h>

#include "esp_err.h"
#include "nav.h"

esp_err_t location_start(void);     // does nothing if no pin is set
bool location_read(nav_fix_t *fix); // true if there's a new fix
