// Your bike and heart-rate strap. Change these if you change parts.
#pragma once

// Teeth, in the order the derailleurs count: gear 1 first.
#define BIKE_CHAINRINGS 35, 48
#define BIKE_CASSETTE   36, 32, 28, 24, 21, 19, 17, 15, 13, 12, 11, 10

// AXS doesn't allow the smallest sprocket with the smallest chainring.
#define BIKE_BLOCKS_SMALL_SMALL 1

// The heart-rate strap's ANT+ ID, which makes it quicker to find. This one has
// 25285 printed on it but sends 50530: the same two bytes the other way round.
// 0 = pair with the first strap heard.
#define HEART_RATE_ID 50530
