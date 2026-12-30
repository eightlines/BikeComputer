# AXS gear and heart-rate display over ANT+

Shows the current gear of a SRAM AXS drivetrain, and heart rate from an ANT+ strap, on a
LILYGO T-Display-S3 AMOLED.
The ESP32-S3 receives ANT+ with its own radio, using
[esp32-ant](https://github.com/RaemondBW/esp32-ant). It only listens; it can't shift.

![The screens](screen-preview.png)

## Build

From an ESP-IDF 5.4 or 5.5 terminal:

    git clone https://github.com/eightlines/BikeComputer
    cd BikeComputer
    git clone https://github.com/RaemondBW/esp32-ant
    git -C esp32-ant checkout 1902cb8
    idf.py build
    idf.py -p PORT flash monitor

If the port doesn't appear, hold BOOT, tap RST, then release BOOT.

## Use

- Shake the bike or shift to wake the derailleur.
- Press BOOT for the next page: gears, batteries, heart rate, ride stats. On boards with a
  second button, that one goes back.
- Hold BOOT for one second to start or stop a demo that needs no bike.
- Press RESET to start a new ride. Ride stats aren't kept when the power is off.
- The first derailleur and heart-rate strap found are remembered. To change either, hold BOOT for five
  seconds and let go.
- If nothing is found, run `idf.py menuconfig`, open "AXS ANT+ reader" and enter
  the sensor ID your Garmin shows. Search misses about 5% of IDs.
- Heart-rate zones and thresholds come from your birth year, set in `idf.py menuconfig`
  under "AXS ANT+ reader". The estimate is 220 minus age, so enter your measured
  maximum there if you know it. After changing the menu's options in the code,
  run `idf.py reconfigure`.
- Chainring and cassette sizes, and the strap's ID, are in `main/bike.h`. Gear 1 is the largest sprocket.
- An outlined sprocket is one AXS blocks in the current chainring.

## Files

| File | Purpose |
|---|---|
| `main/main.c` | ANT+ messages, demo, main loop |
| `main/ant_frame.h` | Rebuilds damaged ANT+ frames |
| `main/shifting.h` | ANT+ Shifting decoder |
| `main/bike.h` | Your chainring and cassette sizes |
| `main/radio.c`, `main/radio_plan.h` | Shares the radio between the two sensors |
| `main/heart.h` | Heart-rate decoder |
| `main/heart_zone.h` | Heart-rate thresholds from age |
| `main/ride.h` | Ride statistics |
| `main/ui.c` | Screen layout |
| `main/display.c` | AMOLED driver |
| `main/font.c` | Barlow Condensed, SIL OFL 1.1 (`FONT_LICENSE.txt`) |

## License

MIT, see `LICENSE`. Two parts have their own licenses: the font in `main/font.c` is under the
SIL Open Font License 1.1 (`FONT_LICENSE.txt`), and esp32-ant, which you download separately,
is under Apache 2.0.
