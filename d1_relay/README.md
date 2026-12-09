# HomeKey + D1 mini relay demo

A self-contained demo that turns an accepted NFC card tap into a physical relay click on a
second, independent board — over Wi-Fi only, with no router, cloud, or MQTT broker.

- **HomeKey device** (ESP32-C3 + PN532 reader) reads the card.
- **Wemos D1 mini** (ESP8266) hosts its own Wi-Fi network and drives a relay shield.
- On every **accepted** card tap, the HomeKey sends one HTTP request to the D1 mini and the
  relay pulses for 2 seconds.

Everything specific to the D1 mini lives in this folder. The small HomeKey-side hook lives in
`../main/` (see [Files](#files)).

---

## Architecture

```
        ┌──────────────────────────────┐          ┌──────────────────────────────┐
        │  HomeKey (ESP32-C3)          │          │  Wemos D1 mini (ESP8266)     │
        │                              │          │  + relay shield              │
        │  PN532  ── NFC card          │          │                              │
        │     │                        │          │  Wi-Fi AP "HomeKey-Demo"     │
        │     ▼                        │   Wi-Fi  │  192.168.4.1                 │
        │  accepted tap                │◄────────►│                              │
        │     │                        │          │  HTTP server :80             │
        │     ▼                        │   GET    │      │                       │
        │  PropRelayNotifier ──────────┼─────────►│      ▼                       │
        │  (worker task)               │ /unlock  │  pulse relay (D1 / GPIO5)    │
        └──────────────────────────────┘          └──────────────────────────────┘
                       ▲                                        │
                       │ USB (flash + logs)                     │ USB power / logs
                       └────────────── MacBook ─────────────────┘
```

The D1 mini is the access point. The HomeKey device joins it as a station and gets an address
in `192.168.4.0/24`; the D1 is always reachable at `192.168.4.1`.

**Communication = plain HTTP over the D1's own Wi-Fi.** No internet, no broker, no discovery.

---

## Hardware

| Part | Notes |
|---|---|
| HomeKey device | ESP32-C3 Super Mini + PN532 NFC reader (already running this firmware) |
| Node board | Wemos D1 mini (ESP8266, 4 MB) |
| Relay | Wemos D1 mini relay shield, stacked directly on the D1 mini |
| USB | **Data-capable** USB cables (charge-only cables are the usual "board not found" cause) |
| MacBook | Flashing and serial logs for both boards |

The stock relay shield drives **D1 (GPIO5)**. If you wire a bare relay module, connect its `IN`
to D1 and `GND`/`VCC` to the board, then adjust `RELAY_PIN` in the sketch if needed.

> The relay contacts are for a **low-voltage demo load** (LED, buzzer, small solenoid). Do not
> switch mains voltage unless you are qualified to do so.

---

## How the trigger works

1. The PN532 reads a card and the HomeKey firmware verifies it.
2. On an **accepted** HomeKey or guest tap, `PropRelayNotifier` queues a trigger.
3. A dedicated FreeRTOS task sends `GET http://192.168.4.1/unlock`.
4. The D1 mini pulses the relay for `RELAY_PULSE_MS` (default 2000 ms) and answers `200`.

Triggering on the **card tap**, not on the lock state, is deliberate. The lock is in toggle
mode by default (tap 1 unlocks, tap 2 locks, tap 3 unlocks…), so a lock-state trigger would fire
only every other tap. The relay is driven by card acceptance, so **every accepted tap clicks**.

The HTTP call runs on its own task so the HomeKey event loop (MQTT, audit, HomeKit) never blocks
if the D1 is slow or offline. A failed request is retried once.

---

## Files

### D1 mini side (this folder)

| File | Purpose |
|---|---|
| [`d1_relay.ino`](./d1_relay.ino) | The whole D1 firmware: AP, HTTP server, relay pulse, manual test page |

### HomeKey side (`../main/`)

| File | Purpose |
|---|---|
| [`../main/PropRelayNotifier.cpp`](../main/PropRelayNotifier.cpp) | Subscribes to NFC taps, sends the HTTP trigger on its own task |
| [`../main/include/PropRelayNotifier.hpp`](../main/include/PropRelayNotifier.hpp) | Class declaration |
| [`../main/include/defaults.h`](../main/include/defaults.h) | `PROP_RELAY_*` build-time settings and the demo Wi-Fi override |
| [`../main/HomeKitLock.cpp`](../main/HomeKitLock.cpp) | Joins the D1 AP before `homeSpan.begin()` |
| [`../main/main.cpp`](../main/main.cpp) | Calls `propRelayNotifier.begin()` |
| [`../main/CMakeLists.txt`](../main/CMakeLists.txt) | Registers the new source file |

---

## Flash the D1 mini

From the repository root:

```bash
# one-time: install the ESP8266 core
arduino-cli config init --overwrite
arduino-cli config add board_manager.additional_urls \
  https://arduino.esp8266.com/stable/package_esp8266com_index.json
arduino-cli core update-index
arduino-cli core install esp8266:esp8266

# find the port (expect /dev/cu.usbserial-* or /dev/cu.wchusbserial*)
ls /dev/cu.*
arduino-cli board list

# compile + upload — 115200 is required by many CH340 clones
arduino-cli compile -u -p /dev/cu.usbserial-XXXX \
  --fqbn esp8266:esp8266:d1_mini --board-options baud=115200 d1_relay
```

Watch it boot:

```bash
arduino-cli monitor -p /dev/cu.usbserial-XXXX -c baudrate=115200
```

Expected:

```
=== HomeKey relay access point ===
AP:        up
SSID:      HomeKey-Demo
IP:        192.168.4.1
Relay pin: D1 (GPIO5), active-low
Pulse:     2000 ms
Trigger:   http://192.168.4.1/unlock
HTTP server started on port 80.
```

---

## Build and flash the HomeKey (ESP32-C3)

```bash
# find the port (expect /dev/cu.usbmodem*)
ls /dev/cu.*

./scripts/build_esp32c3.sh flash /dev/cu.usbmodemXXXX
```

The script forces the ESP32-C3 target, works around the macOS RISC-V assembler issue, builds,
and flashes. To watch the boot log:

```bash
./scripts/build_esp32c3.sh monitor /dev/cu.usbmodemXXXX
```

Expected on boot:

```
[HomeKitBridge] Demo Wi-Fi override: joining "HomeKey-Demo"
[PropRelay] Accepted card taps will be sent to http://192.168.4.1/unlock
[Main] Wi-Fi connected: SSID "HomeKey-Demo" IP 192.168.4.100 gateway 192.168.4.1
```

---

## Run the demo

1. Plug in the **D1 mini**. It starts the `HomeKey-Demo` AP.
2. Power the **HomeKey device**. It joins the AP automatically (demo Wi-Fi override) in ~10 s.
3. Tap an enrolled card.
4. The relay clicks for 2 s. Tap again — it clicks again, every time.
5. On the HomeKey serial log you will see:

   ```
   [PropRelay] Relay triggered (source=2, HTTP 200)
   ```

   `source=2` is the NFC source in the lock's `Source` enum.

### Manual relay test (no card)

Join `HomeKey-Demo` from the MacBook and open `http://192.168.4.1/`, or:

```bash
curl http://192.168.4.1/status
curl http://192.168.4.1/unlock     # pulse
curl http://192.168.4.1/off        # force off
```

> The MacBook loses internet while on `HomeKey-Demo`; reconnect to your normal network afterwards.

---

## D1 HTTP API

| Method | Path | Purpose |
|---|---|---|
| `GET` | `/` | Manual test page with an **OPEN** button and live status |
| `GET`/`POST` | `/unlock` | Pulse the relay. Optional `?ms=200..10000` |
| `GET`/`POST` | `/trigger` | Alias for `/unlock` |
| `GET` | `/status` | JSON: relay state, trigger count, stations, uptime |
| `GET` | `/off` | Force the relay off |

If `RELAY_TOKEN` is set, requests must carry `X-Relay-Token: <token>` or `?token=<token>`.

---

## Configuration

### D1 sketch — `d1_relay.ino`

| Constant | Default | Meaning |
|---|---|---|
| `AP_SSID` | `HomeKey-Demo` | Access-point name |
| `AP_PASSWORD` | `homekey123` | WPA2 password (min. 8 chars) |
| `RELAY_PIN` | `D1` (GPIO5) | Relay control pin |
| `RELAY_ACTIVE_LOW` | `true` | Most relay modules energise on LOW |
| `RELAY_PULSE_MS` | `2000` | Pulse length per trigger |
| `RELAY_TOKEN` | `""` | Optional shared token |

### HomeKey firmware — `../main/include/defaults.h`

| Macro | Default | Meaning |
|---|---|---|
| `PROP_RELAY_ENABLED` | `1` | Build the feature in/out |
| `PROP_RELAY_URL` | `http://192.168.4.1/unlock` | Target of the trigger |
| `PROP_RELAY_TOKEN` | `""` | Must match `RELAY_TOKEN` |
| `PROP_RELAY_WIFI_SSID` | `HomeKey-Demo` | Demo AP to join on every boot |
| `PROP_RELAY_WIFI_PASSWORD` | `homekey123` | Demo AP password |

Keep the SSID, password, token and URL in sync between the two files.

### Going back to normal use

Set `PROP_RELAY_WIFI_SSID` to `""` (and `PROP_RELAY_ENABLED` to `0` if you want the relay feature
gone entirely), then reflash the HomeKey. With `PROP_RELAY_ENABLED 0`, the WiFi override is also
disabled and the stored Wi-Fi credentials apply again.

---

## Troubleshooting

| Symptom | Cause / fix |
|---|---|
| No `/dev/cu.usbserial-*` / not in `ioreg` | Charge-only cable, hub, or missing CH340 driver — use a data cable, plug in directly |
| `Invalid head of packet (0x01)` | Upload speed too high — add `--board-options baud=115200` (or `57600`) |
| `device reports readiness to read but returned no data` | Another process holds the port — `lsof /dev/cu.usbserial-XXXX`, stop it |
| Upload fails to connect | Hold **BOOT/FLASH**, tap **RST**, release BOOT, retry |
| Relay is energised at idle | Module is active-high — set `RELAY_ACTIVE_LOW` to `false` |
| Relay clicks only every other tap | Old lock-state trigger; the current firmware triggers on every accepted tap |
| HomeKey not on the demo AP | Check its boot log for `Demo Wi-Fi override` and `Wi-Fi connected` |
| First tap right after boot does nothing | Wi-Fi is not up yet (~10 s). Wait for `Wi-Fi connected: SSID "HomeKey-Demo"` before tapping |
| D1 `stations=0` | Nothing has joined — power/reboot the HomeKey and wait ~10 s |

---

## Presentation notes (30-second version)

> "The HomeKey device is the lock — it reads the NFC card and verifies it. The D1 mini is a
> stand-in for the door strike: it hosts its own isolated Wi-Fi network and a relay. On every
> accepted card the HomeKey sends a single HTTP request over that network, and the relay clicks.
> No cloud, no router, no broker — the two boards talk directly."

Good things to show:

- The **D1 serial log**: `[relay] ON for 2000 ms (trigger #N)`.
- The **HomeKey serial log**: `[PropRelay] Relay triggered (source=2, HTTP 200)`.
- The D1's manual page at `http://192.168.4.1/` as a fallback if a card misbehaves.

---

## Limitations

- The demo Wi-Fi override is a build-time setting for this presentation; it is not a product
  feature and it overrides the Web UI Wi-Fi configuration on every boot.
- The D1 AP is isolated and 2.4 GHz only. HomeKit control from an iPhone needs the controller on
  the same LAN, so use the local card path for the demo.
- The relay shield is a demo load driver, not a certified door-strike controller.
