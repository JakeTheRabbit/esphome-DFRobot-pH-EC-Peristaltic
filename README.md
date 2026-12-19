# ESPHOME Digital pump and DFRobot PH Sensor 


* Adding the PUMP to the configuration 
``` yaml

digital_pump:
  - id : Pump1
    pin: 2
    speed:  90 # [0.0 - 90.0]  
    clockwise_rotation: true # [true for clockwise rotation or false  for counter clockwise rotation]
    auto_mode: # switch the operation mode
      name: "Doser Auto Mode"
    doser_on: # switch for the doser
      name: "Doser ON"
    dose: # Number for the dose in (L)
      name: "Pump 1 dose (L)"
      mode: box
      min_value: 0
      max_value: 1000
    calibration: # Number for the dose calibration (L/s)
      name: "Pump 1 Calibration (L/s)"
      mode: box
      min_value: 0
      max_value: 100000
```

* Adding the PH sensor to the configuration 

``` yaml
DFRobot_ESP_PH:
  - id: PH1
    pin: 35  # ADC pin Connected to the PH Sensor
    acid_voltage: 1000      # Calibration for Acid solution (4.0)
    neutral_voltage: 15255  # Calibration for Neutral solution (7.0)
    temperature: 25 
    update_interval: 10s
    calibration_mode: # Switch to select calibration mode 
      name: "Calibration mode"
    ph_sensor: # The PH sensor holding the read value
      name: "PH sensor 1"
```
## pH calibration from Home Assistant (ADS1115 pH component)

Calibrate from the dashboard, no reflash. Each point is captured from the probe, checked, and
stored in flash, so it survives reboots and firmware updates. `acid_voltage` / `neutral_voltage`
/ `alkaline_voltage` in YAML are now only fallbacks for points that have not been calibrated.

``` yaml
DFRobot_ads1115_ph:
  - id: PH1
    id_ads1115: External_ADC
    channel: 0
    temperature_sensor: tank_temp
    temperature_compensation: true
    ph_sensor:
      name: "Tank pH"
    raw_voltage_sensor:          # optional, median mV
      name: "pH probe voltage"
    slope_sensor:                # optional, electrode slope as % of ideal
      name: "pH probe slope"
    status_sensor:               # optional, shows calibration results and rejections
      name: "pH probe status"

button:
  - platform: template
    name: "Calibrate pH 7"
    on_press:
      - DFRobot_ads1115_ph.calibrate_neutral: PH1
  - platform: template
    name: "Calibrate pH 4"
    on_press:
      - DFRobot_ads1115_ph.calibrate_acid: PH1
  - platform: template
    name: "Calibrate pH 10"      # optional third point
    on_press:
      - DFRobot_ads1115_ph.calibrate_alkaline: PH1
  - platform: template
    name: "Reset pH calibration"
    on_press:
      - DFRobot_ads1115_ph.reset_calibration: PH1
```

Procedure: rinse, put the probe in pH 7.00, wait for `pH probe voltage` to stop moving, press
**Calibrate pH 7**. Repeat with pH 4.00 (and pH 10.00 for three point). Do pH 7 first: the other
points are checked against it.

A capture is **rejected**, and nothing is saved, when:

- the median window is not full yet (`samples` readings since boot),
- the readings in the window spread more than 6 mV (about 0.03 pH), i.e. the probe has not settled,
- the voltage is outside 0-3300 mV,
- the span to an already calibrated pH 7 point is more than 25 % away from the ideal Nernst span at
  the buffer temperature (about 532 mV for pH 4 to 7 at 25 C). This catches the wrong buffer, a
  dry or worn electrode, and a probe that has not been rinsed.

The reason is published on `status_sensor` and in the log.

**Two or three point is decided from what is stored, at boot.** With pH 4 and 7 only, the pH 4
to 7 slope is used on both sides of pH 7. Add pH 10 (calibrated or `alkaline_voltage`) and the
alkaline side gets its own slope. The board output falls as pH rises, so readings above the pH 7
voltage use the acid slope and readings below it use the alkaline slope.

**Each point stores its buffer temperature.** Temperature compensation rescales the slope from
the mean temperature of the two points that define it, so calibrating in a 19 C buffer is handled
correctly. `calibration_temperature` only applies to points still on their YAML voltage.

**Non-standard buffers:** set `acid_buffer`, `neutral_buffer`, `alkaline_buffer` (e.g. 4.01 /
6.86 / 9.18).

**Median filtering is built in.** Each update takes one fresh ADC reading into a rolling window of
`samples` (default 5, max 15) and publishes the median. One conversion per update keeps the main
loop unblocked. With `update_interval: 5s` and `samples: 5` the window covers 25 s.

## Temperature compensation (ADS1115 pH / EC components)

`temperature:` is a **fallback**, not the measurement temperature. Point
`temperature_sensor:` at any sensor publishing degrees C and the reading is used live.

``` yaml
one_wire:
  - platform: gpio
    pin: GPIO4

sensor:
  - platform: dallas_temp
    id: tank_temp
    name: "Tank Temperature"
    update_interval: 10s

DFRobot_ads1115_ec:
  - id: EC1
    id_ads1115: External_ADC
    channel: 1
    kvalue_low: 1.0
    kvalue_high: 1.0
    temperature: 20                 # fallback only
    temperature_sensor: tank_temp
    ec_sensor:
      name: "Tank EC"
    calibration_mode:
      name: "EC calibration mode"

DFRobot_ads1115_ph:
  - id: PH1
    id_ads1115: External_ADC
    channel: 0
    acid_voltage: 2032.44
    neutral_voltage: 1500.0
    temperature: 20                 # fallback only
    temperature_sensor: tank_temp
    calibration_temperature: 25.0   # temperature the two buffers were measured at
    temperature_compensation: true  # default false
    ph_sensor:
      name: "Tank pH"
    calibration_mode:
      name: "pH calibration mode"
```

| Option | Default | Applies to | Effect |
|---|---|---|---|
| `temperature` | `25.0` | pH, EC | Fallback used before the probe reports, or when its reading is rejected |
| `temperature_sensor` | *(none)* | pH, EC | Live source in degrees C |
| `calibration_temperature` | `25.0` | pH | Temperature at which the YAML voltages were measured. Points calibrated from HA store their own |
| `temperature_compensation` | `false` | pH | Enables Nernstian slope correction |

**EC** compensation was always applied — it was just being fed a constant 25 C, which made it a
no-op. Wiring a live probe activates the existing 1.85 %/C correction, so reported EC **will
change** on any tank that is not at 25 C. A tank at 19 C reads about 11 % higher than before.

**pH** compensation is opt-in because it changes reported values. The two-point calibration fixes
the electrode slope at `calibration_temperature`; the Nernstian slope scales with absolute
temperature, so the deviation from the pH 7 isopotential point is scaled by `Tcal/T`. The effect is
small — about 0.03 pH at pH 5.5 and 19 C.

A reading is rejected, and the fallback used instead, when it is NaN or outside 0-50 C. This
catches the DS18B20 power-on-reset value of 85 C, which would otherwise silently halve reported EC.

## Reliability notes (ADS1115 pH / EC components)

**Bounded conversion wait.** Adafruit's `readADC_SingleEnded()` busy-waits on
`conversionComplete()` with no timeout, so a failed I2C bus hangs the loop until the task
watchdog reboots the ESP32. The wait is now bounded (100 ms). On timeout the component logs a
warning and publishes nothing, so the entity goes stale in Home Assistant instead of the device
rebooting or a bogus value being acted on.

**First conversion after a channel change is discarded.** The ADS1115 multiplexes one converter
across all four inputs through a switched capacitor front end, and the first conversion after
switching channels can carry charge from the previously sampled channel. Each read now performs
two conversions and uses the second.

**Gain is set explicitly** to +-6.144 V full scale rather than inherited from the library
default. Note this is the scaling range, not an input tolerance - absolute maximum on any input
pin is still VDD + 0.3 V. If the ADS1115 runs at 3.3 V while the sensor boards run at 5 V, fit a
10k series resistor on each analog input.

**pH calibration is validated on span, not absolute voltage.** The old check used fixed voltage
windows that assumed a pH 7 output of 1300 mV, while the shipped default is 1500 mV - so the
defaults failed the component's own validator. It was also written as
`!(v > LOW) && (v < HIGH)`, which by operator precedence reduces to `v <= LOW` and almost never
fired. Absolute offset depends on which electrode is fitted and cannot be bounded generically;
the span between the two buffers is physics. pH 4.00 to pH 7.00 should span about 532 mV at an
ideal 59.16 mV/pH with this board's 3x gain, and the accepted window allows for slope loss as an
electrode ages.

**Using an electrode other than the one calibrated for.** Swapping probes changes the offset, so
press **Reset pH calibration** and recalibrate from HA (or re-measure the YAML voltages). Only
pH 7 to hand: calibrating pH 7 alone corrects the offset and keeps the YAML slope. With only pH 4.00 buffer to hand, a
single point works: measure in pH 4.00, set `acid_voltage` to that reading, and set
`neutral_voltage` to that reading minus 532.44. This corrects offset but assumes an ideal slope -
redo it as a proper two-point when pH 7.00 buffer is available.

**EC K values are not persisted.** Calibration mode writes them to RAM only; a reboot reverts to
whatever the yaml holds. The values must be copied from the log into the yaml by hand. A warning
is logged at startup if both are still `1.0`, which means the probe is running uncalibrated.

**Filtering.** pH has a built-in rolling median (`samples`). `ec_sensor` accepts a standard
`filters:` block. A median with `window_size: 5` rejects single-sample transients without lagging
a real trend - worth having if these values feed irrigation or dosing decisions.

## Breaking change: `ads1115_adc` now uses ESPHome's I2C component

The ADS1115 driver was rewritten to talk to the chip directly over ESPHome's own `i2c`
component. The `Adafruit ADS1X15` and `Adafruit BusIO` libraries are no longer used and must be
removed from `esphome: libraries:`.

Reasons:

- Under ESP-IDF, ESPHome generates a managed component per Arduino library, and the generated
  manifest for `Adafruit_ADS1X15` does not declare `Adafruit_BusIO` in its `REQUIRES`. The build
  fails at that point and the manifest is regenerated every run, so it cannot be patched around.
- The old code called `Wire.begin()` directly, bypassing ESPHome's bus management. Anything else
  using `i2c` on the same pins meant two drivers on one bus.
- The ADS1115 needs one config register write and two register reads. The library was a
  dependency, a build failure and an unbounded busy-wait in exchange for about sixty lines.

### Before

``` yaml
esphome:
  libraries:
    - SPI
    - Wire
    - adafruit/Adafruit BusIO
    - adafruit/Adafruit ADS1X15

ads1115_adc:
  - id: External_ADC
    sda: 25
    scl: 26
    address: 0x68
```

### After

``` yaml
i2c:
  - id: bus_a
    sda: 25
    scl: 26
    scan: true
    frequency: 100kHz

ads1115_adc:
  - id: External_ADC
    i2c_id: bus_a
    address: 0x48
```

Note the address. `0x68` in the old examples is not an ADS1115 address at all - the part responds
on `0x48` to `0x4B` depending on how the ADDR pin is strapped. Anything copied from those examples
never enumerated.

The `DFRobot_ads1115_ph` and `DFRobot_ads1115_ec` blocks are unchanged.

### Fixed configuration

Gain is fixed at +-6.144 V full scale and the data rate at 128 SPS, single shot. The gain is not
configurable because these boards output 0-3.3 V and a narrower range would clip; 187.5 uV per
count is about 0.003 pH per count, so resolution is never the limiting factor here.
