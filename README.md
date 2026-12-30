![The infrared signal for cool, 24 degrees, auto fan, split into its five bytes](docs/hero.png)

# Carrier air conditioner for ESPHome

**Control a Carrier air conditioner from Home Assistant, using a small ESP32 board and an infrared LED.** The picture shows the actual signal for "cool, 24 °C, auto fan, on".

I worked out this language by recording the original remote. Replaying recorded buttons only gave me fixed settings, so this component builds every command itself and you get a full thermostat.

- **Modes:** auto, cool, heat, dry, fan only
- **Temperature:** 18–30 °C in 1 °C steps
- **Fan:** auto, low, medium, high
- **Stays in sync:** if the hub sees the original remote being used, Home Assistant updates too

## Use it

```yaml
external_components:
  - source: github://lucaregianini/esphome-carrier-40bit-climate
    components: [carrier_40_climate]

remote_transmitter:
  id: ir_transmitter
  pin: GPIO3
  carrier_duty_percent: 50%

remote_receiver:
  id: ir_receiver
  pin:
    number: GPIO4
    inverted: true
    mode:
      input: true
      pullup: true
  idle: 30ms

climate:
  - platform: carrier_40_climate
    name: "AC"
    transmitter_id: ir_transmitter
    receiver_id: ir_receiver   # optional, for syncing with the remote
```

A full config for an ESP32-C3 SuperMini is in [example/](example/ir-hub.yaml). To use it, copy `secrets.example.yaml` to `secrets.yaml` and fill it in.

## The protocol

38 kHz carrier. Each command is five bytes, most significant bit first, sent three times with a 70 ms gap.

| Part | Mark | Space |
|---|---|---|
| Header | 8440 µs | 4280 µs |
| 1 | 500 µs | 1630 µs |
| 0 | 500 µs | 570 µs |

| Byte | Meaning | Values |
|---|---|---|
| 0 | Sequence, changes with every press | `C0` `D0` `E0` `F0` |
| 1 | Mode + fan | Mode: `20` auto, `40` cool, `60` heat, `80` fan only, `A0` dry. Fan: `07` low, `0F` medium, `17` high, `1F` auto |
| 2 | Temperature in °C | `12`–`1E` |
| 3 | Power | `C0` on, `40` off |
| 4 | Checksum | Sum of bytes 0–3, lowest 8 bits |

For example, **cool, 24 °C, auto fan, on** is `E0 5F 18 C0 17`.

The sequence byte matters: it advances with each command, and the component picks up from the remote's last value when it sees one. Received frames are ignored unless the header, ranges and checksum are all valid.

## Limits

- It's tested on one air conditioner, the one in my living room. Carrier uses several protocols, so capture your remote first and compare the timings.
- Infrared is one-way. The state shown is the last command sent or seen, not a report from the AC.
- Dry mode is fixed at 20 °C and low fan, and auto mode at auto fan, because the original remote does the same.
- There's no swing control.

## How it was made

I captured the remote, tested on the real unit and use it at home. The code was written with AI coding assistants.

[MIT licence](LICENSE)
