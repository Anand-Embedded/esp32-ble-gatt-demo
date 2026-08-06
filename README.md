# ESP32 BLE GATT Demo

A small, real, working proof of concept: an ESP32 advertises a custom BLE
GATT service with one readable + notifiable "sensor" characteristic
(simulated reading, updates every 2s) and one writable "control"
characteristic that drives the onboard LED. Uses the NimBLE host stack
(the lighter-weight, currently-recommended option for a peripheral-only
project like this one, vs. Bluedroid).

This exists to demonstrate the shape of BLE peripheral firmware on ESP32 —
service/characteristic definition, connection lifecycle, subscribe/notify,
write handling — built on top of register-level embedded fundamentals, not
to be a finished product. Swap the simulated reading in
`sensor_update_task()` for a real ADC/I2C sensor read and this is most of the
way to production shape.

## What it shows

- NimBLE host init, GAP advertising, and the connect/disconnect/subscribe
  event loop (`app_main.c`).
- A custom GATT service with a read+notify characteristic and a write
  characteristic (`gatt_svc.c`).
- Notify-on-subscribe: the sensor value only gets pushed to a client that has
  actually subscribed (`BLE_GAP_EVENT_SUBSCRIBE`), not blasted unconditionally.
- Config via `idf.py menuconfig` (device name, LED GPIO).

## Service layout

Service UUID: `12345678-1234-5678-1234-56789abcdef0` (made up for this demo —
use properly allocated or SIG-adopted UUIDs in a real project).

| Characteristic | UUID                                   | Properties      | Payload                     |
|-----------------|-----------------------------------------|------------------|------------------------------|
| Sensor          | `12345678-1234-5678-1234-56789abcdef1` | Read, Notify     | `uint16` simulated reading   |
| Control         | `12345678-1234-5678-1234-56789abcdef2` | Write            | `uint8`: `0x01` on / `0x00` off |

## Build & flash

Requires the [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/get-started/index.html)
toolchain (v5.x) set up and sourced.

```bash
idf.py set-target esp32
idf.py menuconfig     # optional: device name / LED GPIO under "BLE GATT Demo Configuration"
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

## Verify it's working

Use any BLE scanner app (nRF Connect on iOS/Android is the easiest) to:

1. Scan and connect to `ESP32-GATT-DEMO`.
2. Find the custom service, subscribe (enable notifications) on the sensor
   characteristic — you should see a new `uint16` value roughly every 2s.
3. Write `01` to the control characteristic — the onboard LED should turn on.
   Write `00` — LED off.

## Status

Built and reviewed for correctness against current ESP-IDF v5.x / NimBLE
APIs; not yet flashed and verified on physical hardware — flag that honestly
if you're using this as portfolio evidence until you've run it on a board.
