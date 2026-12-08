/*
 *  This is the configuration file for the Raspberry Pi Pico node hardware.
 *  Defines and constants.
 */

#ifndef DEFINES_H
#define DEFINES_H

// ProjectConfig.h is the single source of truth for board selection.
// It is included here so that ALL translation units (.cpp files) get the same
// defines through their BoardSettings.h include chain.
#include "ProjectConfig.h"

#define ARDUINO_COMPATIBLE

// --------------------------------------------
//  Reserved sentinel values for board_configs/ headers.
//  PWR_VCC/PWR_GND/PWR_AGND/PWR_VREF mark connector pins that carry power/
//  ground rather than a GPIO signal. Must be defined before the board
//  dispatch below since board_configs/BoardPins_Node_v30.h uses them.
// --------------------------------------------
#define PWR_VCC     126
#define PWR_GND     125
#define PWR_AGND    124
#define PWR_VREF    123

// --------------------------------------------
//  Board hardware selection
//  Set in ProjectConfig.h — do not define here or in individual .cpp files.
// --------------------------------------------
#if defined(LCC_BOARD_NODE_V25)
  #include "board_configs/BoardPins_Node_v25.h"
#elif defined(LCC_BOARD_NODE_V26)
  #include "board_configs/BoardPins_Node_v26.h"
#elif defined(LCC_BOARD_NODE_V27)
  #include "board_configs/BoardPins_Node_v27.h"
#elif defined(LCC_BOARD_NODE_V28)
  #include "board_configs/BoardPins_Node_v28.h"
#elif defined(LCC_BOARD_NODE_V30)
  #include "board_configs/BoardPins_Node_v30.h"
#else
  #error "No board version defined. Set LCC_BOARD_NODE_V25/V26/V27/V28/V30 in ProjectConfig.h"
#endif

// --------------------------------------------
//  SNIP hardware_version string — derived from the board macro above so it
//  can't drift from the board actually selected. See LCC_NODE_STANDARD.md §7.3.
// --------------------------------------------
#if defined(LCC_BOARD_NODE_V25)
  #define BOARD_HARDWARE_VERSION_STR "2.5"
#elif defined(LCC_BOARD_NODE_V26)
  #define BOARD_HARDWARE_VERSION_STR "2.6"
#elif defined(LCC_BOARD_NODE_V27)
  #define BOARD_HARDWARE_VERSION_STR "2.7"
#elif defined(LCC_BOARD_NODE_V28)
  #define BOARD_HARDWARE_VERSION_STR "2.8"
#elif defined(LCC_BOARD_NODE_V30)
  #define BOARD_HARDWARE_VERSION_STR "3.0"
#endif

// --------------------------------------------
// Select ONE of these for Non-volatile Memory Storage
// --------------------------------------------
// #define USE_INTERNAL_FLASH_STORAGE
#define USE_I2C_STORAGE

// if using external NVM storage, select ONE of these supported types, otherwise use none
#define EXTERNAL_EEPROM     // if uncommented uses external eeprom, using Adafruit library
// #define EXTERNAL_FRAM         // if uncommented uses externalFRAM, using Adafruit library

// if using external NVM, use either Tillaart library or default to Adafruit library
#define USE_TILLAART       // if uncommented then uses Rob Tillaart EEPROM and/or FRAM library

// --------------------------------------------

// Define the size of the EEPROM chip or use 4096 if using emulated internal flash storage
// #define I2C_DEVICESIZE      65536  // 24LC512
#define I2C_DEVICESIZE      32768  // 24LC256
// #define I2C_DEVICESIZE      16384  // 24LC128
// #define I2C_DEVICESIZE       8192  // 24LC64
// #define I2C_DEVICESIZE       4096  // 24LC32    // this is the size to use for internal FLASH EEPROM emulation
// #define I2C_DEVICESIZE       2048  // 24LC16
// #define I2C_DEVICESIZE       1024  // 24LC08
// #define I2C_DEVICESIZE        512  // 24LC04
// #define I2C_DEVICESIZE        256  // 24LC02
// #define I2C_DEVICESIZE        128  // 24LC01

// -------------------------------------------
// Configuration Memory Size — derived from I2C_DEVICESIZE above
// --------------------------------------------
// subtract 64 bytes reserved for the protected NVM region above config
// memory (node identity block + headroom — see LCC_NODE_STANDARD.md §7.1)
// Parenthesized deliberately: unparenthesized "I2C_DEVICESIZE-64" expands
// wrong wherever CONFIG_MEM_SIZE is used in a division, e.g.
// "CONFIG_MEM_SIZE / sizeof(buffer)" becomes "I2C_DEVICESIZE-64 / sizeof(buffer)"
// = I2C_DEVICESIZE - (64/sizeof(buffer)), not (I2C_DEVICESIZE-64) / sizeof(buffer).
// Found 2026-06-28 (LCC_RPiPico_Turntable): this silently made
// ConfigMemHelper_reset_config_mem()/_clear_config_mem() ('r'/'c' commands)
// loop ~32767 times instead of 511, hammering the same clamped address with
// rapid-fire writes and producing consistent I2C Wire timeouts (error code 5).
#define CONFIG_MEM_SIZE      (I2C_DEVICESIZE-64)
// --------------------------------------------

/////////////////////////////////////////////////////////////////////////////////////
//  Define a valid (and free) I2C address, 0x60 is the default.
//
// #define I2C_ADDRESS 0x60
#define SERVO_ADDRESS 0x40
// #define EEPROM_ADDRESS 0x50
#define STORAGE_ADDR 0x50  // 0x50 is the default address!

// STOR_WIRE, I2C_SDA, I2C_SCL, SERVO_SDA, SERVO_SCL,
// NeoPixel_Pin*, MCP2517_*, BLUE/GOLD_BUTTON_PIN
// are all defined in the board_configs/BoardPins_*.h file selected above.

// Servo I2C peripheral — always I2C0 on all Node board versions
#define SERVO_I2C i2c0

#define NumOfLights 2
// Light_A/Light_B: v3.0's board header now defines these itself (breakout-
// determined, see BoardPins_Node_v30.h). v2.5-v2.8 never had a per-board
// definition, so fall back to the original fixed pins for those versions.
#ifndef Light_A
  #define Light_A 10
#endif
#ifndef Light_B
  #define Light_B 11
#endif

#define UNUSED_PIN 127

// Define current version of EEPROM configuration
// Bumped 9 → 3-event-to-2-event door scheme (ToggleDoor removed, DoorOpen/
// DoorClose added; doors[]/consumer_status[]/producer_status[] all changed
// shape) — forces a reset-to-defaults instead of misreading NVM written
// under the old struct layout. See LCC_NODE_STANDARD.md §7.
#define EEPROM_VERSION 9

// The version before this one, when this one only appended settings at the end of CDI.xml and moved
// nothing: a chip at that version keeps its configuration, and only the bytes from EEPROM_APPENDED_ADDR
// on get their defaults (_check_for_nvm_initialization() in the .ino): the appended settings, and what
// config_mem_t keeps after the CDI's part (the event states, the lights, the doors' saved states).
// Any other version change still writes every default. Set both with the change that appends
// (EEPROM_APPENDED_ADDR: offsetof(config_mem_t, the first appended setting), which is the CDI address
// where it starts); remove both with the next change that moves anything.
// (LCC_RPiPico_Common/node_backport_plan.md Phase 4, from LCC_RPiPico_Booster by way of PixelLights.)
// For example, a setting appended after the lights, with EEPROM_VERSION 9 -> 10:
// #define EEPROM_VERSION_APPENDED_FROM 9
// #define EEPROM_APPENDED_ADDR         804    // the CDI's part ends at 804 (CDI.xml: 128 + 676)

//  Enable debug outputs if required during troubleshooting.
#define NODE_DEBUG true  // uncomment for debug
#define NOTICE_PRINT Serial //serial or tft

#define TT_DEBUG true  // uncomment for debug
#define TT2_DEBUG true  // uncomment for debug

// NeoPixel defines
// NeoPixel_PinA/B/C/D are defined in the board header above.
#define NeoPixel_PIO pio0
const uint16_t PixelCount = 2; // number of NeoPixels in the string
const uint8_t PixelPin = NeoPixel_PinA;  // pin for the data line

#define RedLevel 50   // bridge center
#define BlueLevel 10  // bridge shack
#define GreenLevel 0

#define brightnesss 90
#define MAX_LUMINANCE 100
#define DIM_LUMINANCE 35
#define MIN_LUMINANCE 5

#define MAX_STRINGS 1
#define MAX_LIGHTS 20
#define i_max_pixel MAX_STRINGS * MAX_LIGHTS     // number of pixel drivers in the daisy-chain

// Servos
#define NUM_SERVOS 10
#define NUM_POS 2

#define myPWMmin 104  // PWMmin  minimal PWM signal for the servo
#define myPWMmax 570  // PWMmax  maximal PWM signal for the servo

#define i_max_servo 10   // modify as desired, you can have 16 for each PCA9685
#define SERVO_FREQ 60 // Analog servos run at ~50 Hz updates
#define SERVO_SPEED 20
#define START_POS 90
#define SERVO_DURATION 1000000 // default time in microseconds for a servo to move from min to max position

#define MinServoRange -90
#define MaxServoRange 90
#define angleMinimum -90
#define angleMaximum 90
#define defultMinAngle -45
#define defultMaxAngle 70
#define inversion 1

#define MAX_DOORS 16
#define NUM_DOORS 10

#define NUM_DOOR_EVENTS 2 + 2*MAX_DOORS  // OpenAll + CloseAll + DoorOpen/DoorClose per door (PAIRED-EVENT EXPERIMENT v2; not referenced elsewhere, documentation only)
#define NUM_LUM_EVENTS  5              // Interior, Exterior, HighLum, LowLum + spare
#define NUM_EVENT NUM_DOOR_EVENTS + NUM_LUM_EVENTS

/////////////////////////////////////////////////////////////////////////////////////
//  Define the LED blink rates for fast and slow blinking in milliseconds.
//
//  The LED will alternative on/off for these durations.
#define FREQUENCY 100

// The hardware watchdog (node_watchdog.h): the board resets this long after either core's loop was
// last seen running. 0 turns it off; otherwise 1500-8000 ms. 3 s, as the CommandStation and the Booster.
#define NODE_WATCHDOG_TIMEOUT_MS 3000

#endif
