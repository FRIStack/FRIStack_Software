# ESP-IDF version branches

The firmware is maintained against more than one ESP-IDF release so the upgrade
can be tested incrementally. Pick the branch that matches the IDF you have
installed (`idf.py --version`).

| Branch               | ESP-IDF target | Notes |
|----------------------|----------------|-------|
| `main`               | v5.5.2         | Original working baseline. |
| `fristack-idf-5.5.4` | **v5.5.4**     | Latest v5.5.x bugfix release. Drop-in: no public API changes vs 5.5.2, only upstream fixes. **This branch.** |
| `fristack-idf-6.0.1` | v6.0.1         | Latest stable major. Requires real rework (legacy `driver/i2c.h` and `driver/twai.h` migrated to the new I2C-master / TWAI drivers, managed components bumped). |

## This branch — v5.5.4

ESP-IDF v5.5.4 is a bugfix-only release on the same v5.5 line as the previous
v5.5.2, so the firmware source is unchanged; only the pinned version in
`setup_wsl2_esp_clion_vscode_wokwi.sh` was bumped (and the `esp32h2` toolchain
added so the NODE board installs cleanly).

Install / use:

```bash
# fresh setup pulls v5.5.4
./setup_wsl2_esp_clion_vscode_wokwi.sh
# or point an existing checkout at the tag
git -C "$IDF_PATH" fetch --tags && git -C "$IDF_PATH" checkout v5.5.4 && "$IDF_PATH/install.sh"
```

Build all boards:

```bash
./fr build CINU
```

## Build status on this branch (verified against the v5.5 toolchain)

| Board | App | Status |
|-------|-----|--------|
| CORE (ESP32-S3)      | `core_s3`    | ✅ builds |
| NODE (ESP32-H2)      | `node_h2`    | ✅ builds |
| UI   (CoreS3 Lite)   | `ui_s3_lite` | ✅ builds |
| IOT  (ESP32-C6)      | `iot_c6`     | ⚠️ fails — see below |

**IOT open item (not version-related):** `iot_c6/main/src/iot_ifaces.c` references
pin macros that are not defined in `board_config/include/iot/iot_pins.h`:
`PIN_HDR_RST` (the IOT programming header has only `PIN_HDR_BOOT`) and
`PIN_GPIO17` (only `PIN_GPIO18` is exposed as general-purpose). These are
hardware-pin choices, so they were left for a deliberate decision rather than
guessed. Define the correct pins in `iot_pins.h` (or adjust the interface
table) and IOT will build too.
