# ESPHome components for DFRobot pH, EC and peristaltic pumps

ESPHome external components for DFRobot Gravity water-quality boards, read through an ADS1115
16-bit ADC and exposed to Home Assistant. pH is calibrated from the Home Assistant dashboard and
the calibration is kept in flash.

| Component | What it does | Framework |
|---|---|---|
| `DFRobot_ads1115_ph` | pH via ADS1115. Dashboard calibration (2 or 3 point), temperature compensation, probe health sensors. **Recommended.** | Arduino or ESP-IDF |
| `DFRobot_ads1115_ec` | EC (K=1 probe) via ADS1115, temperature compensated | Arduino |
| `ads1115_adc` | ADS1115 driver used by the two above | Arduino or ESP-IDF |
| `DFRobot_ESP_PH` | pH on the ESP32's own ADC pin. Simpler wiring, noisier, calibration by hand | Arduino |
| `digital_pump` | DFRobot Gravity digital (servo-driven) peristaltic pump as a doser | Arduino |

Working configs for every component are in [`examples/`](examples).

---

## 1. Parts

- Any ESP32 dev board (the examples use `esp32dev`; ESP32-S3 and ESP32-C5 also build)
- DFRobot Gravity analog pH sensor/meter kit V2 (lab or industrial probe, same board)
- DFRobot Gravity analog EC meter V2, K=1 (optional)
- ADS1115 16-bit ADC (DFRobot Gravity I2C ADS1115 or any ADS1115 breakout)
- Waterproof DS18B20 temperature probe with a 4.7 kΩ pull-up (optional, recommended)
- Buffers: pH 7.00 and pH 4.00 (pH 10.00 optional), EC 1.413 mS/cm and 12.88 mS/cm
- Distilled water for rinsing

## 2. Wiring

| From | To |
|---|---|
| ADS1115 VCC | ESP32 3V3 |
| ADS1115 GND | ESP32 GND |
| ADS1115 SDA | GPIO21 |
| ADS1115 SCL | GPIO22 |
| ADS1115 ADDR | GND (address `0x48`; VDD `0x49`, SDA `0x4A`, SCL `0x4B`) |
| pH board signal | ADS1115 A0 |
| EC board signal | ADS1115 A1 |
| pH / EC board VCC, GND | 3V3, GND |
| DS18B20 data | GPIO4, with 4.7 kΩ to 3V3 |

Notes:

- **Keep the ADS1115 inputs at or below its supply.** The ±6.144 V range is a scaling range, not an
  input rating. If the ADS1115 runs at 3.3 V and the sensor boards at 5 V, fit a 10 kΩ series
  resistor on each analog input.
- **pH and EC probes in the same tank interfere** through the water. If the pH reading jumps when
  the EC probe is in, power the boards through an analog signal isolator (DFRobot sells one).
- Use any free I2C and one-wire pins, and change them in the YAML to match.

## 3. Add the components to your config

In ESPHome Device Builder (Home Assistant add-on) create a new device, then edit its YAML. Add:

```yaml
external_components:
  - source: github://JakeTheRabbit/esphome-DFRobot-pH-EC-Peristaltic@main
    components: [DFRobot_ads1115_ph, ads1115_adc]   # add DFRobot_ads1115_ec for EC
```

Then add the hardware blocks. This is a complete pH node with temperature compensation and
calibration buttons (same as [`examples/ph-ads1115.yaml`](examples/ph-ads1115.yaml)):

```yaml
i2c:
  - id: bus_a
    sda: GPIO21
    scl: GPIO22
    scan: true
    frequency: 100kHz

one_wire:
  - platform: gpio
    pin: GPIO4

sensor:
  - platform: dallas_temp
    id: water_temp
    name: "Water temperature"
    update_interval: 10s

ads1115_adc:
  - id: External_ADC
    i2c_id: bus_a
    address: 0x48

DFRobot_ads1115_ph:
  - id: PH1
    id_ads1115: External_ADC
    channel: 0
    temperature_sensor: water_temp
    temperature_compensation: true
    update_interval: 5s
    ph_sensor:
      name: "pH"
    raw_voltage_sensor:
      name: "pH probe voltage"
    slope_sensor:
      name: "pH probe slope"
    status_sensor:
      name: "pH probe status"

button:
  - platform: template
    name: "Calibrate pH 7"
    entity_category: config
    on_press:
      - DFRobot_ads1115_ph.calibrate_neutral: PH1
  - platform: template
    name: "Calibrate pH 4"
    entity_category: config
    on_press:
      - DFRobot_ads1115_ph.calibrate_acid: PH1
  - platform: template
    name: "Calibrate pH 10"
    entity_category: config
    on_press:
      - DFRobot_ads1115_ph.calibrate_alkaline: PH1
  - platform: template
    name: "Reset pH calibration"
    entity_category: config
    on_press:
      - DFRobot_ads1115_ph.reset_calibration: PH1
```

EC, native-ADC pH and the pump need `framework: type: arduino` under `esp32:`. pH on the ADS1115
works with either framework.

## 4. Flash and check the log

Install from Device Builder (USB the first time, then over Wi-Fi), or from the command line:

```sh
esphome run ph-ads1115.yaml
```

At boot the log should show:

```
[ADS1115] ADS1115 found, config register reads 0x8583
[PH Sensor]   pH 7.00 : 1500.00 mV (YAML fallback)
[PH Sensor]   Mode : 2 point
```

If it says `ADS1115 did not respond`, check the wiring and that the address matches the ADDR pin
(the `i2c` scan in the log lists what it found). In Home Assistant, the device appears under
**Settings → Devices & services → ESPHome**. Add it there if it doesn't show up by itself.

## 5. Calibrate pH from Home Assistant

No reflash needed. Each point is saved in flash and survives reboots and firmware updates.

1. Rinse the probe in distilled water and blot it dry. Don't wipe the glass bulb.
2. Put it in **pH 7.00** buffer. Watch **pH probe voltage** until it stops moving (usually 1-2
   minutes, longer for an old probe).
3. Press **Calibrate pH 7**. **pH probe status** should show
   `Calibrated pH 7.00: 1501.3 mV at 21.4 C`.
4. Rinse, put it in **pH 4.00**, wait, press **Calibrate pH 4**.
5. Optional: rinse, **pH 10.00**, **Calibrate pH 10**. With three points, readings above pH 7
   get their own slope. With two, the pH 4-7 slope is used on both sides.
6. Check **pH probe slope**. 95-102 % is a healthy probe, below about 85 % it is wearing out.

Do pH 7 first. pH 4 and pH 10 are checked against it.

If a capture is rejected, nothing is saved and the status says why:

| Status | Meaning | Fix |
|---|---|---|
| `Cal rejected: need 5 readings, have 2` | Not enough readings since boot | Wait `samples × update_interval` (25 s by default) |
| `Cal rejected: not settled (14.2 mV spread)` | Probe still drifting | Wait longer, stir gently, press again |
| `Cal rejected: acid span 310 mV, expected ~532` | pH 4 is too close to pH 7 | Wrong buffer, contaminated buffer, or a worn or dry probe |
| `Cal rejected: 3410 mV out of range` | Input not in range | Wiring, or the ADS1115 input is floating |

**Swapped the probe?** Press **Reset pH calibration**, then calibrate again. Recalibrate about
monthly for continuous monitoring.

**Non-standard buffers** (e.g. 4.01 / 6.86 / 9.18): set `acid_buffer`, `neutral_buffer` and
`alkaline_buffer`.

## 6. Calibrate EC

EC calibration is done by hand: the K values go into the YAML.

1. Turn on **EC calibration mode** in Home Assistant.
2. Put the probe in **1.413 mS/cm** buffer and open the device log. Once the reading settles,
   copy the logged `Calibration KValue LOW` into `kvalue_low`.
3. Rinse, put it in **12.88 mS/cm** and copy `Calibration KValue HIGH` into `kvalue_high`.
4. Turn calibration mode off and install the updated YAML.

The buffer is detected automatically and its value is temperature compensated (1.85 %/°C). A K
value outside 0.5-1.5 is rejected. While both K values are `1.0`, the log warns that the probe is
uncalibrated.

## 7. Peristaltic pump

See [`examples/peristaltic-pump.yaml`](examples/peristaltic-pump.yaml). The component makes these
entities:

- **auto mode** (switch). Off: **pump on** runs the pump until you turn it off. On: **pump on**
  runs for `dose ÷ flow rate` seconds, then stops.
- **dose** (L), **flow rate** (L per s)

To set the flow rate, turn auto mode off and run the pump into a measuring cylinder for 60 s.
Enter litres ÷ 60.

`speed` (0-90) sets the servo speed and `clockwise_rotation` the direction. Only one pump per
ESP32 is supported: the servo and timer state are shared.

---

## Configuration reference

### `DFRobot_ads1115_ph`

| Option | Default | Notes |
|---|---|---|
| `id_ads1115` | first `ads1115_adc` | |
| `channel` | **required** | ADS1115 input 0-3 |
| `update_interval` | `5s` | One ADC reading per update |
| `samples` | `5` | Rolling median window, 1-15 |
| `temperature_sensor` | none | Any sensor in °C. Readings outside 0-50 °C are ignored (a disconnected DS18B20 reads 85 °C) |
| `temperature` | `25.0` | Fallback when there is no valid temperature reading |
| `temperature_compensation` | `false` | Nernst slope correction about pH 7 |
| `calibration_temperature` | `25.0` | Buffer temperature for the YAML voltages. Points calibrated from HA store their own |
| `acid_voltage` / `neutral_voltage` / `alkaline_voltage` | `2032.44` / `1500.0` / none | mV fallbacks for points not calibrated from HA |
| `acid_buffer` / `neutral_buffer` / `alkaline_buffer` | `4.0` / `7.0` / `10.0` | |
| `ph_sensor` | **required** | |
| `raw_voltage_sensor` | none | Median mV |
| `slope_sensor` | none | pH 4-7 slope as % of ideal |
| `status_sensor` | none | Text: Measuring, calibration results, errors |
| `calibration_mode` | none | Switch. While on, pH is not published and the voltage is logged |

Actions: `DFRobot_ads1115_ph.calibrate_neutral`, `.calibrate_acid`, `.calibrate_alkaline`,
`.reset_calibration`. Each takes the component id.

### `DFRobot_ads1115_ec`

| Option | Default | Notes |
|---|---|---|
| `channel` | **required** | ADS1115 input 0-3 |
| `kvalue_low`, `kvalue_high` | **required** | From calibration, `1.0` = uncalibrated |
| `temperature_sensor` | none | As for pH |
| `temperature` | `25.0` | Fallback |
| `ec_sensor` | **required** | mS/cm. A `median` filter is recommended |
| `calibration_mode` | **required** | Switch |
| `update_interval` | `5s` | |

### `ads1115_adc`

| Option | Default | Notes |
|---|---|---|
| `i2c_id` | first bus | |
| `address` | `0x48` | `0x48`-`0x4B` |

Gain is fixed at ±6.144 V full scale (187.5 µV per count, about 0.001 pH) at 128 SPS single shot.
The first conversion after a channel change is discarded, the conversion wait is bounded at
100 ms, and a failed read publishes nothing, so the entity goes stale in Home Assistant instead
of showing a wrong value.

### `DFRobot_ESP_PH`

`pin` (an ADC1 pin, 32-39; ADC2 stops working when Wi-Fi is on), `acid_voltage`,
`neutral_voltage`, `temperature`, `number_of_samples` (1-50, moving average), `calibration_mode`,
`ph_sensor`, `update_interval`.

---

## How the pH maths works

The board outputs about 1500 mV in pH 7 and falls about 177 mV per pH unit (an ideal 59.16 mV/pH
electrode × the board's 3× gain). So pH is

```
pH = 7 + (V_pH7 − V) / slope
```

`slope` comes from pH 4 for voltages above the pH 7 voltage, and from pH 10 below it when
three points are set. With temperature compensation on, the slope is scaled by
`(T + 273.15) / (T_cal + 273.15)`, where `T_cal` is the buffer temperature recorded when those
points were calibrated.

Calibration is checked on the **span** between buffers, not on absolute voltages. The offset
depends on the probe fitted, but the span is fixed by physics: about 532 mV for pH 4 to 7 at
25 °C. Captures more than 25 % off are refused.

## Upgrading from the original components

- **`ads1115_adc` uses ESPHome's own `i2c` bus.** Remove `Adafruit ADS1X15`, `Adafruit BusIO` and
  `Wire` from `esphome: libraries:`, add an `i2c:` block and set `i2c_id`. The old examples used
  address `0x68`, which is not an ADS1115 address.
- **pH YAML still works.** `acid_voltage` and `neutral_voltage` are now fallbacks, and
  `calibration_mode` is optional. Add the buttons to calibrate from Home Assistant.
- **EC on a live temperature probe will read differently from before.** The old build compensated
  to a fixed 25 °C. A tank at 19 °C now reads about 11 % higher, which is the correct value.

## Credits

Originally written by Sawadogo Ousseni (2023). ADS1115 driver, pH calibration and temperature
handling rewritten by JakeTheRabbit.
