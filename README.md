# LCC_RPiPico_Roundhouse

An OpenLCB (LCC) node for a model railroad roundhouse, running on a Raspberry Pi Pico /
Pico 2 (v3.0 generic Node board). It controls up to 16 servo-driven bay doors and two
GPIO lights via the LCC event bus, and reports confirmed door state live to a companion
Turntable node.

This project is part of a family of node firmwares sharing a common platform — see
[`LCC_RPiPico_Common/LCC_NODE_STANDARD.md`](../LCC_RPiPico_Common/LCC_NODE_STANDARD.md)
for the cross-project conventions this README assumes, and
[`LCC_RPiPico_Common/CLAUDE.md`](../LCC_RPiPico_Common/CLAUDE.md) as the entry point for
Claude Code sessions working across the family.

**Node ID range:** `05.01.01.01.94.xx` — assigned to Bob Gamble / Southern Piedmont

---

## Safety

This is a hobby project, not a certified product. It has had no FCC or other compliance testing,
it is not a toy, and it comes with no warranty ([LICENSE](LICENSE)). Build and run it at your own
risk.

- **Power:** use listed (UL or ETL) supplies, and fuse each supply's output for the wiring it
  feeds.
- **LCC bus power:** if the node feeds the bus, follow the bus power rules in the
  [Node Standard](https://github.com/bocabob/LCC_RPiPico_Common/blob/master/LCC_NODE_STANDARD.md): inject only from a 9–15 V supply that powers nothing else,
  never from a track, motor or LED supply.
- **USB is for the bench:** flashing and the serial console. A USB cable to a mains-powered PC
  ties the PC's ground to the node's, and through the LCC bus to the layout's, which can create a
  ground loop. On the layout, configure the node over the LCC bus.
- **The doors move by themselves**, on LCC events sent from anywhere on the layout, and to
  their saved positions at power-up. Keep fingers clear of the doors and their linkages while the
  node is powered.
- **Servo power:** size the servo supply for every servo moving at once.
- **Do not leave it running unattended.**

---

## Features

- **OpenLCB (LCC) node** — full CAN bus integration using the MustangPeak OpenLcbCLib
- **Up to 16 servo-controlled roundhouse doors** via a PCA9685 I2C PWM driver
- **Paired `DoorOpen`/`DoorClose` events** — each registered as both producer and
  consumer per door (the standard OpenLCB command+feedback pattern, same as turnout
  control): an explicit directional command is self-correcting regardless of
  Roundhouse's currently-tracked state, and confirmed door state broadcasts live via a
  PC Event Report on every completed move, not just at LCC login
- **Open All / Close All** events across every configured door
- **GPIO lighting control** — two independently switched light outputs
- **NeoPixel support** (optional, infrastructure present)
- **Luminosity events** — High / Low brightness modes via CDI-configurable events
- **Persistent state** — door positions and light states stored in external I2C
  EEPROM; restored at power-up
- **Deferred EEPROM writes** — state changes coalesce into a single write ~3 seconds
  after the last event, preventing write storms
- **LCC Fast Clock consumer** — receives and displays the layout fast clock
- **Protected node identity** — node ID survives config wipes/EEPROM_VERSION bumps;
  provisioned via the serial `N`/`Y` command pair (Node Standard §7.1)
- **Factory reset gesture** — hold Blue+Gold for 2s at boot to wipe config to CDI
  defaults without a serial connection (§7.2)
- **Firmware upgrade over LCC** (JMRI's "Download Firmware"). The new image is checked
  before anything is flashed: this product, this board, a `.bin`, every byte in its place
  (Node Standard §10.1). See [Firmware Upgrade](#firmware-upgrade) below.
- **Hardware watchdog** over both cores: a hung `loop()` or `loop1()` resets the board
  within 3 s, and the next boot says which loop stopped (§8.1)
- **Settings kept across appended settings**: a version that only adds settings at the end
  of the CDI keeps the configuration (§7.1)
- **Serial CLI** for NVM management and diagnostic logging
- **Dual-core operation** — Core 0 handles LCC/CAN protocol; Core 1 drives servos in
  real time

---

## Board Support

The active hardware target is the **v3.0 generic Node board** — see the Node Standard's
§4 (Board Versioning) for the full family history. Unlike Turntable/PixelLights/
Clock_Lights, this project has no `NodeConfig.h` functional-pin layer; on v3.0, all of
its functional pins (servo I2C, lights, NeoPixel) are defined directly in
`board_configs/BoardPins_Node_v30.h` itself.

Edit [`ProjectConfig.h`](ProjectConfig.h) — the **single source of truth** for board
selection:

```cpp
#define LCC_BOARD_NODE_V30  // v3.0 board (current generic NODE board)
```

---

## Hardware — v3.0

| Component | Details |
|---|---|
| **MCU** | Raspberry Pi Pico / Pico 2, v3.0 generic Node carrier board |
| **CAN controller** | MCP2517/2518FD on SPI0 (gp0–4) — fixed-function on the Node board |
| **EEPROM** | 24LC256 (32 KB) on I2C1 (gp6/7), address `0x50` |
| **Servo driver** | PCA9685 I2C PWM driver, address `0x40` |
| **Lights** | GPIO digital outputs |
| **NeoPixel** | Optional, single string |

### Pin Assignments (v3.0)

| Signal | GPIO | Connector |
|---|---|---|
| CAN (MCP2517/18 SPI0) | gp0–4 | fixed |
| EEPROM I2C1 (SDA/SCL) | gp6/gp7 | fixed |
| NeoPixel | gp8 | I/O-1 pin 1 |
| Servo I2C SDA/SCL | gp12/13 | I/O-1 pins 7/8 |
| Light A | gp14 | I/O-1 pin 9 |
| Light B | gp15 | I/O-1 pin 10 |
| Blue Button | gp5 | I/O-2 pin 10 |
| Gold Button | gp28 | I/O-3 pin 5 |

See [`board_configs/BoardPins_Node_v30.h`](board_configs/BoardPins_Node_v30.h) for the
authoritative mapping.

---

## LCC Node Identity

The node's LCC node ID is **not** a hardcoded `#define` — it lives in a protected NVM
region that survives config wipes and `EEPROM_VERSION` bumps (Node Standard §7.1). On
an unprovisioned board it falls back to a legacy default and prints a warning:

```cpp
#define NODE_ID_DEFAULT 0x050101019436   // fallback only — provision a real ID below
```

Provision (or re-provision) a node over serial, two-step with confirmation:

```
N050101019436        → node replies "Confirm with 'Y' to write 05:01:01:01:94:36"
Y                    → node writes the identity block and reboots
```

---

## Dependencies

Install the following libraries via **Arduino Library Manager** or manually:

| Library | Purpose |
|---|---|
| `ACAN2517` by Pierre Molinaro | MCP2517/2518 CAN transceiver driver |
| `PCA9685_servo_driver` | PCA9685 I2C servo controller |
| `PCA9685_servo` | Individual servo abstraction (constant speed/time modes) |
| `I2C_eeprom` by Rob Tillaart | EEPROM read/write (`USE_TILLAART`) |
| `NeoPixelConnect` | NeoPixel strip control |
| `LibPrintf` | `printf()` support over Serial |
| `PicoOTA` | Over-the-air firmware update (Philhower core) |
| `LittleFS` | Flash filesystem for OTA image staging |
| `Wire`, `SPI` | Built into the Arduino core |

The OpenLCB stack (`src/openlcb/`, `src/drivers/canbus/`) is vendored as the
MustangPeak OpenLcbCLib, upstream `76957356` (taken 2026-12-07). Don't change it to suit this
node: do that in `callbacks.cpp` or the node's own code (Node Standard §10). The one exception
is a genuine error in the library. Its fix is kept minimal, marked in the code with a dated
comment, listed in an `upstream_fixes/README.md` ledger and sent upstream as a suggested fix.
This node has none yet. `src/pico/` is this node's own driver code, not the library's: the
CAN driver there follows §10.2.

> **Board package:** Use [Earle Philhower's RP2040 package](https://github.com/earlephilhower/arduino-pico#installation) — **not** the Mbed package.
> Board target: `rp2040:rp2040:rpipico2`

---

## Build Configuration

See [`sketch.yaml`](sketch.yaml) for the full settings arduino-cli uses. The Arduino IDE doesn't read that file, so set Flash Size and Optimize under **Tools** there:

- Flash Size: **4MB (Sketch: 2MB, FS: 2MB)**. Firmware upgrade over LCC stages the new image in
  that 2 MB filesystem; a build without it stops with an `#error` (§10.1)
- Optimization: `Small`
- C++ standard: `gnu++17`

The SNIP software version is `"<standard revision>.<patch>"` (§7.3), now **33.1**: Node
Standard Rev 33 (`StandardVersion.h`), patch 1 (`NODE_SOFTWARE_VERSION_STR` in
`openlcb_user_config.h`). `CDI.xml`'s `<softwareVersion>` must say the same.

---

## Firmware Upgrade

The node takes a new firmware image over LCC, through JMRI's OpenLCB "Download Firmware" tool
(Node Standard §10.1, `node_firmware.*`). The node ID and the configuration live in the EEPROM,
and an upgrade leaves them. The doors and the lights keep working while the image arrives.

- **The image** is the `.bin` of a build of this sketch, for the same board in `ProjectConfig.h`,
  with Flash Size "4MB (Sketch: 2MB, FS: 2MB)". In the Arduino IDE, Sketch > Export Compiled
  Binary writes it to the sketch's `build/` folder; arduino-cli leaves it in its build folder.
- **Checked before anything is flashed.** Every image carries an identity marker, for this
  build:
  `LCCFW1|Gamble|Roundhouse Controller|board=node-v3.0|chip=pico2|hw=3.0|sw=33.1|built=...`
  The image is refused, nothing is flashed, and the node says why on the console and carries on
  as it was, when:
  - it has no marker (another product, or a build from before the check), or its marker names
    another product, board or chip. The versions may differ either way;
  - it is a `.uf2` or an `.elf`;
  - a write left a hole or an overlap (a resend of bytes already taken is fine);
  - the session stopped: 30 s with no write ends it.
- **Offered only with room.** The node offers the upgrade only when LittleFS mounts with room
  for an image (this one's size plus a quarter). Otherwise it leaves the protocol out and says so
  at boot.
- **Which image runs.** The boot prints the marker and the CRC-32 of the running image, which
  equals the CRC-32 of the `.bin` that was loaded. Console `f` shows both, with the upgrade's
  state. To get a `.bin`'s CRC-32:

  ```
  py -c "import sys, zlib; print('%08x' % zlib.crc32(open(sys.argv[1], 'rb').read()))" LCC_RPiPico_Roundhouse.ino.bin
  ```

---

## Configuration Memory (CDI)

Node configuration (door count, servo ranges, door speed, event IDs, etc.) is stored in
external EEPROM and described by [`CDI.xml`](CDI.xml). Edit it with any LCC
configuration tool (e.g. JMRI's PanelPro) over the LCC bus.

`CDI.xml` is the one source of the layout. Whenever it changes, regenerate both files made
from it with [`LCC_RPiPico_Common/cdi_to_c_array.py`](../LCC_RPiPico_Common/cdi_to_c_array.py)
(Node Standard §7):

```
py ../LCC_RPiPico_Common/cdi_to_c_array.py CDI.xml -o out.txt
py ../LCC_RPiPico_Common/cdi_to_c_array.py CDI.xml --layout -o cdi_layout.h
```

- `_cdi_data[]` in `openlcb_user_config.c`, the CDI the node serves: splice the byte rows
  from `out.txt` between `static const uint8_t _cdi_data[] = {` and `};`, keeping the lines
  around them. Don't edit the array by hand.
- `cdi_layout.h`, written whole: where each segment and element of the CDI starts.
  `config_mem_helper.cpp` `static_assert`s `config_mem_t` against it, so a struct that no
  longer matches the CDI does not compile. The doors-and-lights segment has no `<name>` in
  the CDI, so `cdi_layout.h` calls it `SEGMENT_2`.

The CDI's part of `config_mem_t` ends at 804 (`CDI_SPACE_253_END`). After it the node keeps
its own state, which no configuration tool sees: the event states, the lights and each door's
saved status and position. Writing the defaults (a fresh chip, a new `EEPROM_VERSION`, `erase`, `i`,
appended settings) sets each door's state to "not known", so the next boot closes every door.

A change to the layout bumps `EEPROM_VERSION` in `BoardSettings.h`, and the next boot writes the
defaults over the configuration. A change that only appends settings at the end of the CDI can
keep it instead: see `EEPROM_VERSION_APPENDED_FROM` and `EEPROM_APPENDED_ADDR` there (§7.1).

---

## Serial CLI Commands

Connect at **115200 baud** (USB, on the bench). Commands common across the node family (Node Standard §11)
plus this project's own:

| Key | Action |
|---|---|
| `h` | Print help |
| `clear` | NVM to `0x00`, then a reboot. Typed whole, confirmed with `Y` within 15 s |
| `i` | Reset NVM to CDI default values |
| `erase` | Factory reset: NVM to `0xFF`, then a reboot that writes the CDI defaults. Typed whole, confirmed with `Y` within 15 s |
| `p` | Toggle LCC message logging |
| `m` | Toggle config memory read/write logging |
| `f` | Firmware: this image's identity marker and CRC-32, and the upgrade's state |
| `w` | Watchdog: its state, and the longest turn of each loop since the last `w` |
| `W0` / `W1` | Stop `loop()` / `loop1()` on purpose, to test the watchdog: the board resets within 3 s |
| `t` | Print current fast clock time |
| `q` | Query fast clock |
| `N` | Provision/re-provision node identity — two-step, confirm with `Y` |

---

## Architecture

The Pico runs two cores (Node Standard §8 dual-core contract):

- **Core 0** (`setup()` / `loop()`): OpenLCB protocol stack, CAN comms, event handling,
  serial CLI
- **Core 1** (`setup1()` / `loop1()`): real-time servo drive loop (`driveServos()`) —
  never blocks on `delay()`, EEPROM I/O, or CAN traffic
- **Watchdog** (`node_watchdog.*`, §8.1): `loop1()` feeds the chip's hardware watchdog, and
  only while `loop()` is still turning. If either loop stops for 3 s
  (`NODE_WATCHDOG_TIMEOUT_MS`), the board resets, and the next boot says which loop stopped.
  Anything that stays in one turn for over a second calls `NodeWatchdog_feed()` as it goes, as
  the EEPROM accesses in `config_mem_helper.cpp` do (the wipes, and the deferred write of the
  door states).

Key modules:

| File | Role |
|---|---|
| `LCC_RPiPico_Roundhouse.ino` | Entry point: node init, event registration, serial CLI |
| `ProjectConfig.h` | Single switch: board macro |
| `BoardSettings.h` | Dispatches to `board_configs/`; also holds this project's functional pin defines (no separate `NodeConfig.h`) |
| `board_configs/BoardPins_Node_v30.h` | v3.0 pin topology *and* functional assignments (servo I2C, lights, NeoPixel) |
| `Roundhouse.cpp` | PCA9685 servo control, paired door-event dispatch, GPIO lights, servo polling loop |
| `TTcomms.cpp` | NeoPixel strip control (on/off/toggle/dimmer) |
| `callbacks.cpp` | OpenLCB event handlers, 100ms timer, CAN Rx/Tx, the firmware upgrade's callbacks (passed to `node_firmware.*`) — the only place consumers/producers are registered (Node Standard §10) |
| `node_firmware.h` / `.cpp` | Firmware upgrade over LCC: staging, the image checks, the identity marker, console `f` (§10.1) |
| `node_watchdog.h` / `.cpp` | Hardware watchdog over both loops, console `w`/`W0`/`W1` (§8.1) |
| `config_mem_helper.cpp` | EEPROM config storage; `config_mem_t` checked against `cdi_layout.h`; appended settings (§7.1) |
| `cdi_layout.h` | Generated from `CDI.xml` (`cdi_to_c_array.py --layout`): where each CDI segment and element starts |
| `StandardVersion.h` | The Node Standard revision this node follows (33), the first part of the SNIP software version |
| `NodeIdentity.h` / `.cpp` | Protected-NVM node identity block (Node Standard §7.1) |
| `TTvariables.h` | Shared type definitions (`ServoAddress`, `LightAddress`, `npStrings`) |

---

## License

- **This project's own files** are under the BSD 2-Clause License, in [LICENSE](LICENSE).
  Until 2026-10-21 the LICENSE file held the GNU GPL-3.0 while this README said BSD 2-Clause;
  copies taken before then keep the GPL-3.0 as well.
- **The firmware image as a whole is AGPL-3.0**, because NeoPixelConnect is; the PCA9685 servo
  library is GPL-3.0. Anyone who passes the image on must offer its complete source
  (THIRD_PARTY_NOTICES.md says what that covers).
- **Third-party code:** [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) lists every library in
  the firmware, vendored or linked at build time, with its license and notices.
  [licenses/](licenses/) holds the long license texts. Both go with every firmware image.
- The OpenLCB stack is Jim Kueneman's [OpenLcbCLib](https://github.com/JimKueneman/OpenLcbCLib),
  BSD-2-Clause.
