# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

See [../LCC_RPiPico_Common/LCC_NODE_STANDARD.md](../LCC_RPiPico_Common/LCC_NODE_STANDARD.md) for cross-project conventions (toolchain, board versioning, dual-core contract, CDI/EEPROM handling, naming). This file documents only what is specific to this node.

## Build Environment

- **IDE**: Arduino IDE (primary) or VSCode with Arduino extension
- **Board**: Raspberry Pi Pico 2 (`rp2040:rp2040:rpipico2`) using [Philhower's RP2040 package](https://github.com/earlephilhower/arduino-pico#installation) — NOT the Mbed package
- **C++ Standard**: gnu++17
- **Build config**: [sketch.yaml](sketch.yaml) (4MB flash, optimization: small). In the IDE, Tools > Flash Size must be "4MB (Sketch: 2MB, FS: 2MB)": `node_firmware.cpp` stops the build otherwise (§10.1)
- **Board family/revision**: `NODE` family — `LCC_BOARD_NODE_V30` (the generic v3.0 Node board) is current (`ProjectConfig.h`); v2.5–v2.8 supported; no `STEPPER`/legacy concerns apply to this project
- **Node Standard revision**: 33 (`StandardVersion.h`); SNIP software version 33.1 (§7.3). `CDI.xml`'s `<softwareVersion>` mirrors it, so a new patch or revision changes both and regenerates `_cdi_data[]`

Required libraries (install via Arduino Library Manager):
- `ACAN2517` by Pierre Molinaro — CAN transceiver (MCP2517/18)
- `PCA9685_servo_driver` — PCA9685 I2C PWM controller
- `PCA9685_servo` — individual servo abstraction (constant speed/time modes)
- `I2C_eeprom` by Rob Tillaart — 24LC256 EEPROM read/write
- `NeoPixelConnect` — NeoPixel strip control (used in TTcomms.cpp)
- `NeoPixelBus` — NeoPixel type definitions (used in TTvariables.h)
- `LibPrintf` — `printf()` support over Serial
- `Wire`, `SPI` — built into Arduino core; the firmware upgrade uses the core's `LittleFS` and `PicoOTA`

There are no automated tests. Manual testing uses serial console commands in `loop()`:
- `clear` (NVM to 0x00) and `erase` (factory reset): whole words, confirmed with `'Y'` and followed by a reboot (`LCC_NODE_STANDARD.md` §11, Rev 32); `'i'` reset to CDI defaults, `'p'` toggle message logging, `'m'` toggle config memory logging, `'t'` print fast clock time, `'q'` query fast clock
- `'f'` the firmware image's identity and CRC-32 and the upgrade's state; `'w'` the watchdog's state and the longest turn of each loop; `'W0'`/`'W1'` stop `loop()`/`loop1()` on purpose to test the watchdog

## Architecture

This is an **OpenLCB (LCC) node** controlling a model railroad roundhouse — up to 16 servo-driven bay doors, two GPIO light outputs, and optional NeoPixel strip lighting — over CAN bus networking.

### Dual-Core Structure

The Pico runs two cores:
- **Core 0** (`setup()`/`loop()`): OpenLCB protocol, CAN comms, event handling, serial CLI
- **Core 1** (`setup1()`/`loop1()`): real-time servo drive loop (`driveServos()`)

Core synchronization: `setup1()` delays 1 second then sets `setup1Complete = true`; Core 0 waits at `while(!setup1Complete)` before registering consumers/producers. Core 1 then waits on `node_initiated` before entering `loop1()`.

### Key Module Responsibilities

| File | Role |
|---|---|
| [LCC_RPiPico_Roundhouse.ino](LCC_RPiPico_Roundhouse.ino) | Entry point, node init, consumer/producer registration, serial CLI |
| [Roundhouse.cpp](Roundhouse.cpp) | PCA9685 servo control, door open/close, GPIO lights, servo polling loop |
| [TTcomms.cpp](TTcomms.cpp) | NeoPixel strip control (on/off/toggle/dimmer) |
| [callbacks.cpp](callbacks.cpp) | OpenLCB event handlers (consumed/produced), 100ms timer, CAN rx/tx |
| [config_mem_helper.cpp](config_mem_helper.cpp) | I2C EEPROM config storage, CDI-driven memory map; `static_assert`s `config_mem_t` against `cdi_layout.h` |
| [cdi_layout.h](cdi_layout.h) | Generated from `CDI.xml` by `cdi_to_c_array.py --layout`; never edited by hand |
| [node_firmware.cpp](node_firmware.cpp) | Firmware upgrade over LCC (§10.1): image checks, identity marker, console `f` |
| [node_watchdog.cpp](node_watchdog.cpp) | Hardware watchdog over both loops (§8.1), console `w`/`W0`/`W1` |
| [src/pico/rpi_pico_can_drivers.cpp](src/pico/rpi_pico_can_drivers.cpp) | This node's CAN driver (§10.2): the controller reset, a TX FIFO of 10, frames dropped when no node acknowledges; not vendored library code |
| [BoardSettings.h](BoardSettings.h) | All hardware pin and address definitions |
| [TTvariables.h](TTvariables.h) | Shared type definitions (`ServoAddress`, `LightAddress`, `npStrings`, `npHead`) |

### Configuration Memory

Config is stored in external I2C EEPROM, laid out by [CDI.xml](CDI.xml), the one source of the layout (§7, Rev 33):
- **A `CDI.xml` change regenerates two files** with `cdi_to_c_array.py`: `_cdi_data[]` in `openlcb_user_config.c` (splice the rows) and [cdi_layout.h](cdi_layout.h) (written whole). Change `config_mem_t` to match: the `static_assert`s in `config_mem_helper.cpp` stop the build until struct and CDI agree. CDI.xml's third segment (doors and lights) has no `<name>`, so it is `CDI_SEGMENT_2_*` there.
- **The CDI's part ends at 804** (`CDI_SPACE_253_END`). After it, `config_mem_t` keeps the node's own state: `consumer_status[]`, `producer_status[]`, `Lights[]`, `Servos[]` (each door's saved status and position) and `MemVersion`.
- **Bump `EEPROM_VERSION`** (`BoardSettings.h`) with a layout change. For a change that only appends settings at the end, `EEPROM_VERSION_APPENDED_FROM`/`EEPROM_APPENDED_ADDR` keep the configuration (§7.1); the fields after the CDI's part then move up and get the defaults.
- **The defaults set each door's state in `Servos[]` to -1, "not known"** (`_load_defaults_doors()`), so the next boot closes every door at its `servo_min` and the first door command saves a real state. Zeros would read as a valid "closed" at position 0, the middle of the travel: the boot-time defaults writes (a fresh chip, a new `EEPROM_VERSION`, `erase`, the Blue+Gold reset) and appended settings used to leave zeros. After `'i'` too the next boot now closes the doors; it used to keep the states it had in RAM. `clear` (NVM to 0x00) is not a defaults write: the next boot takes its zeros as the configuration, door states included.
- The `Documentation/` files this section used to name (`config_mem_map.h`, `config_mem_reset.c`, a dated CDI) were never in this repo; Rev 33 replaced them with the check above.

Config structures use `#pragma pack(push, 1)` for exact memory layout.

**Protected NVM identity block** (standard §7.1) is implemented:
`NodeIdentity.h`/`.cpp` read/write a 12-byte block above `CONFIG_MEM_SIZE`
(now `32704`, down from `32768`, freeing 64 reserved bytes). On boot, if the
block isn't provisioned, the node falls back to the legacy hardcoded
`NODE_ID_DEFAULT` for that session and logs a warning — it does not halt.
Provision a permanent ID with the serial `'N<12 hex digits>'` + `'Y'` confirm
commands.

`LCC_BOARD_NODE_V30` (generic v3.0 Node board) is now selectable in
`ProjectConfig.h`.

### Key Data Flow

1. **Door toggle**: LCC consumed event → `callbacks.cpp` → `RoundhouseCallback()` → `MoveServo()` → PCA9685 PWM → servo moves
2. **Servo stop detection**: `driveServos()` (Core 1) polls each servo for moving→stopped transition → sets `_pending_door_pcer[]` flag
3. **PCER on stop**: `Roundhouse_send_pending_door_pcers()` (called from 100ms timer on Core 0) reads `_pending_door_pcer[]` flags and sends Producer/Consumer Event Report
4. **Open All / Close All**: LCC consumed event → `RoundhouseCallback()` → loop over all configured doors
5. **NeoPixel control**: LCC Interior/Exterior events → `callbacks.cpp` → `TogglePixels()` in `TTcomms.cpp`
6. **Deferred NVM writes**: state changes set `_config_dirty = true`; 100ms timer counts 30 ticks (~3 sec) then flushes to EEPROM

### Naming Conventions

- Functions: `camelCase` (`MoveServo`, `driveServos`) and `PascalCase` for public API (`RoundhouseCallback`)
- Global variables: `camelCase` or `snake_case`
- Structs: `PascalCase` (`ServoAddress`, `LightAddress`, `npHead`)
- Constants/defines: `UPPER_SNAKE_CASE`

### Important Implementation Notes

- **PCA9685 callback workaround**: the `PCA9685_servo_driver` library's callback always passes address `0` regardless of which servo stopped. `driveServos()` uses a polling loop indexed by servo number to detect the stopped state instead of relying on the callback.
- **Servo stop flag pattern**: Core 1 sets `_pending_door_pcer[i] = true` when servo `i` transitions to stopped. Core 0 reads and clears that flag in `Roundhouse_send_pending_door_pcers()` (called from the 100ms timer), keeping LCC event traffic on Core 0.
- **`_commandedDir[]` convention**: `-1` = initial boot move (skip NVM write); `0` = close; `1` = open
- **Deferred EEPROM writes**: direct EEPROM writes from the event callback block Core 0 for 200–500ms, stalling CAN bus processing. All state changes set `_config_dirty = true`; the 100ms timer flushes to EEPROM after a 3-second quiet period.
- **Vendored OpenLcbCLib** (`src/openlcb/`, `src/drivers/canbus/`, upstream `76957356`): don't change it to suit this node; a genuine library error is the one exception, under §10's rules (minimal, marked, ledger in `upstream_fixes/README.md`, sent upstream when the user says so). `src/pico/` is this node's own driver code.
- **The watchdog resets the board 3 s after either loop stops** (§8.1). Anything new that stays in one turn of `loop()` or `loop1()` for over a second must call `NodeWatchdog_feed()` as it goes; the direct EEPROM accesses in `config_mem_helper.cpp` already do (each pauses 10 ms before and after, so the wipes take over 10 s). Console `w` shows the longest turn of each loop.
- **Firmware upgrade:** `NodeFirmware_hold()` is the default no-op here; the doors and the lights keep working during an upgrade. The image's identity marker comes from `NODE_SNIP_MANUFACTURER`/`NODE_SNIP_MODEL` (`openlcb_user_config.h`) and the board selection, so a build that changes either is refused over LCC by a node still running the build before it: load that one over USB.
