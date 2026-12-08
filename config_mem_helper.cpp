/**
 * Configuration Memory Helper Implementation
 * Auto-generated from OpenLCB configuration
 *
 * Uses chunked memory read/write approach:
 * - OpenLCB datagrams limited to 64 bytes max payload
 * - Large structs read/written in 64-byte chunks
 * - All segments in address space 0xFD (Configuration)
 */

#include "Arduino.h"
#include <LibPrintf.h>
#include "config_mem_helper.h"
#include "node_watchdog.h"
#include "openlcb_user_config.h"
#include "src/openlcb/openlcb_application.h"
#include "src/pico/rpi_pico_drivers.h"
#include "src/utilities/mustangpeak_endian_helper.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include "cdi_layout.h"

// config_mem_t against CDI.xml (node_backport_plan.md Phase 5, 2026-12-08, as LCC_RPiPico_PixelLights').
// cdi_layout.h is generated from CDI.xml (LCC_RPiPico_Common/cdi_to_c_array.py --layout): each segment's
// member must start and end where the CDI's segment does, the elements each where the CDI puts them, and
// this node's own fields (not in the CDI) right after the CDI's last segment. A struct that drifts from the
// CDI, or a CDI.xml changed without regenerating cdi_layout.h and the struct, does not compile.
// The third segment has no <name> in CDI.xml, so cdi_layout.h calls it SEGMENT_2.
#define _CDI_SEGMENT(member, SEG) \
  static_assert(offsetof(config_mem_t, member) == SEG##_ADDR, #member ": where CDI.xml's segment starts (cdi_layout.h)"); \
  static_assert(offsetof(config_mem_t, member) + sizeof(((config_mem_t *)0)->member) == SEG##_END, #member ": where CDI.xml's segment ends (cdi_layout.h)")
#define _CDI_ELEMENT(member, ADDR) \
  static_assert(offsetof(config_mem_t, member) == ADDR, #member ": where CDI.xml puts it (cdi_layout.h)")

_CDI_SEGMENT(nodeid, CDI_NODE);
_CDI_SEGMENT(reset_control, CDI_RESET_CONTROL);
_CDI_SEGMENT(attributes, CDI_SEGMENT_2);
_CDI_ELEMENT(attributes.DoorCount, CDI_SEGMENT_2_ACTIVE_DOORS_ADDR);
_CDI_ELEMENT(attributes.DoorSpeed, CDI_SEGMENT_2_DOOR_SPEED_ADDR);
_CDI_ELEMENT(attributes.OpenAll, CDI_SEGMENT_2_OPEN_ALL_DOORS_C_ADDR);
_CDI_ELEMENT(attributes.CloseAll, CDI_SEGMENT_2_CLOSE_ALL_DOORS_C_ADDR);
_CDI_ELEMENT(attributes.doors, CDI_SEGMENT_2_BAY_ADDR);
_CDI_ELEMENT(attributes.ToggleInterior, CDI_SEGMENT_2_LIGHTS_ADDR);
static_assert(offsetof(config_mem_t, consumer_status) == CDI_SPACE_253_END,
              "this node's own fields (not in the CDI) follow CDI.xml's last segment (cdi_layout.h): an appended setting goes before them");

#if defined(EEPROM_APPENDED_ADDR)
static_assert(EEPROM_APPENDED_ADDR > CDI_SEGMENT_2_ADDR && EEPROM_APPENDED_ADDR < CDI_SPACE_253_END,
              "BoardSettings.h's EEPROM_APPENDED_ADDR: where this version's appended settings start, after the attributes (cdi_layout.h)");
#endif

#include "TTvariables.h"
#include "Roundhouse.h"


static bool _direct_access = false;

config_mem_t ConfigMemHelper_config_data;
bool ConfigMemHelper_log_access = false;

void ConfigMemHelper_mirror_write(uint32_t address, uint16_t count, configuration_memory_buffer_t *buffer) {

  if (address >= sizeof(config_mem_t))
    return;

  if (address + count > sizeof(config_mem_t))
    count = (uint16_t)(sizeof(config_mem_t) - address);

  uint8_t *byte_array = (uint8_t*) &ConfigMemHelper_config_data;
  memcpy(byte_array + address, buffer, count);

}

bool ConfigMemHelper_toggle_log_access(void) {

  ConfigMemHelper_log_access = !ConfigMemHelper_log_access;

  return ConfigMemHelper_log_access;

}

static void _load_defaults_node(openlcb_node_t *openlcb_node, config_mem_t *config, uint16_t *consumer_index, uint16_t *producer_index) {

  const char *name_def = "Southern Piedmont";
  strncpy(config->nodeid.node_name, name_def, sizeof(config->nodeid.node_name)); // Will pad with nulls
  const char *descript_def = "Roundhouse Controller Node";
  strncpy(config->nodeid.node_description, descript_def, sizeof(config->nodeid.node_description)); // Will pad with nulls

}

static void _load_defaults_reset_control(openlcb_node_t *openlcb_node, config_mem_t *config, uint16_t *consumer_index, uint16_t *producer_index) {

  config->reset_control.flag = 238;
  
}

static void _load_defaults_attributes(openlcb_node_t *openlcb_node, config_mem_t *config, uint16_t *consumer_index, uint16_t *producer_index) {

  config->attributes.DoorCount = NUM_DOORS;
  config->attributes.DoorSpeed = SERVO_SPEED; // Default door speed
  config->attributes.OpenAll = swap_endian64((openlcb_node->id << 16) + *consumer_index); (*consumer_index)++; // EventID for open all doors
  config->attributes.CloseAll = swap_endian64((openlcb_node->id << 16) + *consumer_index); (*consumer_index)++; // EventID for close all doors
  const char *door_name = "Bay";
  const char *door_tag = "D";
  for (int d = 0; d < MAX_DOORS; d++) {
    strncpy(config->attributes.doors[d].doorName, door_name, sizeof(config->attributes.doors[d].doorName));
    strncpy(config->attributes.doors[d].doorShort, door_tag, sizeof(config->attributes.doors[d].doorShort));
    config->attributes.doors[d].DoorOpen = swap_endian64((openlcb_node->id << 16) + *consumer_index); (*consumer_index)++; // EventID for door open (command+confirm, PAIRED-EVENT EXPERIMENT v2)
    config->attributes.doors[d].DoorClose = swap_endian64((openlcb_node->id << 16) + *consumer_index); (*consumer_index)++; // EventID for door close (command+confirm, PAIRED-EVENT EXPERIMENT v2)
    config->attributes.doors[d].servo_min = defultMinAngle + 90;  // -45+90 = 45
    config->attributes.doors[d].servo_max = defultMaxAngle + 90;  // 70+90  = 160
  }
  config->attributes.ToggleInterior = swap_endian64((openlcb_node->id << 16) + *consumer_index); (*consumer_index)++; // EventID for toggle interior lights
  config->attributes.ToggleExterior = swap_endian64((openlcb_node->id << 16) + *consumer_index); (*consumer_index)++; // EventID for toggle exterior lights
  config->attributes.HighLuminosity = MAX_LUMINANCE; // Max brightness when dimmer is off
  config->attributes.HighLuminosity_On = swap_endian64((openlcb_node->id << 16) + *consumer_index); (*consumer_index)++; // EventID for high luminosity on
  config->attributes.LowLuminosity = DIM_LUMINANCE; // Default brightness when dimmer is on
  config->attributes.LowLuminosity_On = swap_endian64((openlcb_node->id << 16) + *consumer_index); (*consumer_index)++;  // EventID for low luminosity on
 
}

static void _load_defaults_status(openlcb_node_t *openlcb_node, config_mem_t *config, uint16_t *consumer_index, uint16_t *producer_index) {
  for (int i = 0; i < (2+2*ConfigMemHelper_config_data.attributes.DoorCount+4); i++) {
    config->consumer_status[i] = EVENT_STATUS_UNKNOWN; // Default event state is unknown (0)
  }

  for (int i = 0; i < (2); i++) {
    config->producer_status[i] = EVENT_STATUS_UNKNOWN; // Default event state is unknown (0)
  }

}
// Each door's saved state (Servos[], after the CDI's part) is -1, "not known": setServoDefaults() then
// closes the door at its servo_min at the next boot. Zeros would read as a valid "closed" at position 0,
// the middle of the travel (LCC_RPiPico_Common/node_backport_plan.md, Roundhouse). The first door
// command saves a real state.
static void _load_defaults_doors(config_mem_t *config) {
  for (int d = 0; d < MAX_DOORS; d++) {
    config->Servos[d].Status = -1;
  }
}

static void _load_defaults_application(openlcb_node_t *openlcb_node, config_mem_t *config, uint16_t *consumer_index, uint16_t *producer_index) {
  Set_Application_Values_From_Config(openlcb_node, config);
}

void Set_Application_Values_From_Config(openlcb_node_t *openlcb_node, config_mem_t *config) {
  // Sync consumer and producer event status from RAM config to the live node lists.
  // Called after a config read or write to keep the node in sync with NVM.
  for (int i = 0; i < (2+2*ConfigMemHelper_config_data.attributes.DoorCount+4); i++) {
    openlcb_node->consumers.list[i].status = ConfigMemHelper_config_data.consumer_status[i];
  }

  for (int i = 0; i < MAX_DOORS; i++) {
    openlcb_node->producers.list[i].status = ConfigMemHelper_config_data.producer_status[i];
  }

  // Sync servo ranges from config to live library objects
  updateServoRangesFromConfig();
}
uint16_t ConfigMemHelper_config_mem_write(openlcb_node_t *openlcb_node, uint32_t address, uint16_t count, configuration_memory_buffer_t *buffer) {

  // Hook into the Configuration Memory Write to update the data structures in parallel
  uint16_t bytes_written = 0;
  // Are we in the internal process of syncing the NMV with the struct?  If so just write to the NVM as we are syncing them.
  if (_direct_access) {  

    delay(10);
    NodeWatchdog_feed();   // the wipes are 511 of these, over 10 s: longer than the watchdog's 3 s
    bytes_written = RPiPicoDrivers_config_mem_write(openlcb_node, address, count, buffer);
    delay(10);
    Set_Application_Values_From_Config(openlcb_node, &ConfigMemHelper_config_data);
    return bytes_written;
  }

  // This is a call from a Configuration Memory Protocol message from an external node or configuration tool so keep the NVM and data structure in sync
  
  if (ConfigMemHelper_log_access) {
    Serial.print("ConfigMemHelper_config_mem_write - Writing Address: ");
    Serial.print(address);
    Serial.print(", count: ");
    Serial.println(count);
  }
  
  // First write the value to the RAM structure
  uint8_t *byte_array = (uint8_t*) &ConfigMemHelper_config_data;
  byte_array += address;
  memcpy(byte_array, buffer, count);

  // Sync application state (servo ranges, event states, etc.) from updated config
  Set_Application_Values_From_Config(openlcb_node, &ConfigMemHelper_config_data);

  // Now write to the NVM
  return RPiPicoDrivers_config_mem_write(openlcb_node, address, count, buffer);

}

uint16_t ConfigMemHelper_config_mem_read(openlcb_node_t *openlcb_node, uint32_t address, uint16_t count, configuration_memory_buffer_t *buffer) {

  // Hook into the Configuration Memory Read to update the datastructures in parallel


  // Are we in the internal process of syncing the NMV with the struct?  If so just write to the NVM as we are syncing them.
  if (_direct_access) {

    delay(10);
    NodeWatchdog_feed();   // as the writes above

    return RPiPicoDrivers_config_mem_read(openlcb_node, address, count, buffer);

  }

  // This is a call from a Configuration Memory Protocol message from an external node or configuration tool so the data structures should be in sync with NVM so just read what is in the buffers.

  if (ConfigMemHelper_log_access) {
    Serial.print("ConfigMemHelper_config_mem_read - Reading Address: ");
    Serial.print(address);
    Serial.print(", count: ");
    Serial.println(count);
  }

  uint8_t *byte_array = (uint8_t*) &ConfigMemHelper_config_data;
  byte_array += address;
  memcpy(buffer, byte_array, count);

  return count;

}

void Load_application_defaults(openlcb_node_t *openlcb_node){
  uint16_t consumer_index = 0;
  uint16_t producer_index = 0;
  
  _load_defaults_application(openlcb_node, &ConfigMemHelper_config_data, &consumer_index, &producer_index);

}

// Every default, into config. The default event IDs are numbered in this order (node ID << 16, then
// 0, 1, 2 ...), so a setting appended later takes the numbers after the last one and moves none.
static void _load_defaults(openlcb_node_t *openlcb_node, config_mem_t *config) {

  uint16_t consumer_index = 0;
  uint16_t producer_index = 128; // Start producer index at 128 to leave room for the 128 consumer events defined in the attributes for auto assignment of EventIDs to producers after the consumer EventIDs in the nodeid space

  _load_defaults_node(openlcb_node, config, &consumer_index, &producer_index);
  _load_defaults_reset_control(openlcb_node, config, &consumer_index, &producer_index);
  _load_defaults_attributes(openlcb_node, config, &consumer_index, &producer_index);
  _load_defaults_status(openlcb_node, config, &consumer_index, &producer_index);
  _load_defaults_doors(config);
}

bool ConfigMemHelper_reset_and_write_default(openlcb_node_t *openlcb_node) {

  uint16_t consumer_index = 0;
  uint16_t producer_index = 128;

  // Just write this to the NVM don't try to keep the RAM buffer in sync, it is as we want it and just want that image in NVM
  _direct_access = true;

  _load_defaults(openlcb_node, &ConfigMemHelper_config_data);
  _load_defaults_application(openlcb_node, &ConfigMemHelper_config_data, &consumer_index, &producer_index);

  if (!ConfigMemHelper_write(openlcb_node, &ConfigMemHelper_config_data)) {

    Serial.println("Failed to write to ConfigMemHelper_write_node");
    _direct_access = false;
    return false;

  }

  _direct_access = false;
  return true;
}

// From LCC_RPiPico_Booster's, by way of LCC_RPiPico_PixelLights' (LCC_RPiPico_Common/node_backport_plan.md
// Phase 4). The defaults are built in a zeroed copy on the heap (config_mem_t is about 1.1 KB here) and
// only the bytes from address on are written; the RAM copy is left as it was (setup() reads the NVM into
// it next). The fields after the CDI's part get the defaults, as after 'i': the event states unknown, and
// each door's state not known, so the next boot closes the doors (_load_defaults_doors()).
bool ConfigMemHelper_write_defaults_from(openlcb_node_t *openlcb_node, uint32_t address) {

  if (!openlcb_node || address >= sizeof(config_mem_t)) {
    return false;
  }

  config_mem_t *defaults = (config_mem_t *)malloc(sizeof(config_mem_t));
  if (!defaults) {
    return false;
  }
  memset(defaults, 0, sizeof(config_mem_t));
  _load_defaults(openlcb_node, defaults);

  configuration_memory_buffer_t temp_buffer;
  const uint8_t *src = (const uint8_t *)defaults + address;
  uint32_t bytes_remaining = sizeof(config_mem_t) - address;
  bool ok = true;

  _direct_access = true;

  while (bytes_remaining > 0) {
    uint16_t chunk_size = (bytes_remaining > LEN_DATAGRAM_MAX_PAYLOAD) ? LEN_DATAGRAM_MAX_PAYLOAD : bytes_remaining;
    memcpy(temp_buffer, src, chunk_size);
    if (ConfigMemHelper_config_mem_write(openlcb_node, address, chunk_size, &temp_buffer) != chunk_size) {
      ok = false;
      break;
    }
    address += chunk_size;
    src += chunk_size;
    bytes_remaining -= chunk_size;
  }

  _direct_access = false;
  free(defaults);
  return ok;
}

/**
 * Read Config Mem from configuration memory
 *
 * Address: CONFIG_START_ADDR
 * Space: 0xFD (Configuration)
 * Type: config_mem_t
 */
bool ConfigMemHelper_read(openlcb_node_t *openlcb_node, config_mem_t *config) {
  if (!openlcb_node || !config) {
    return false;
  }

  uint32_t address = CONFIG_START_ADDR;  // Starting address from #define
  uint32_t total_size = sizeof(config_mem_t);
  uint32_t bytes_remaining = total_size;
  uint8_t *dest = (uint8_t *)config;

  configuration_memory_buffer_t temp_buffer;

  _direct_access = true;

  // Read in chunks (max 64 bytes per datagram)
  while (bytes_remaining > 0) {
    uint16_t chunk_size = (bytes_remaining > LEN_DATAGRAM_MAX_PAYLOAD)
                            ? LEN_DATAGRAM_MAX_PAYLOAD
                            : bytes_remaining;

    uint16_t bytes_read = ConfigMemHelper_config_mem_read(
      openlcb_node,
      address,
      chunk_size,
      &temp_buffer);

    if (bytes_read != chunk_size) {
      _direct_access = false;
      return false;  // Error or partial read
    }

    // Copy chunk to destination
    memcpy(dest, temp_buffer, chunk_size);

    // Advance pointers for next chunk
    address += chunk_size;
    dest += chunk_size;
    bytes_remaining -= chunk_size;
  }

  _direct_access = false;
  return true;
}

/**
 * Write NODE segment to configuration memory
 *
 * Address: 0x00
 * Space: 0xFD (Configuration)
 * Type: config_mem_t
 *
 * Writes in chunks (max 64 bytes per call) to respect datagram size limits.
 *
 * @param openlcb_node Pointer to OpenLCB node
 * @param config Pointer to nodeid_t struct to write
 * @return true on success, false on error
 */
bool ConfigMemHelper_write(openlcb_node_t *openlcb_node, config_mem_t *config) {
  if (!openlcb_node || !config) {
    return false;
  }

  uint32_t address = CONFIG_START_ADDR;  // Starting address from #define (as ConfigMemHelper_read())
  uint32_t total_size = sizeof(config_mem_t);
  uint32_t bytes_remaining = total_size;
  uint8_t *src = (uint8_t *)config;

  configuration_memory_buffer_t temp_buffer;

  _direct_access = true;

  // Write in chunks (max 64 bytes per datagram)
  while (bytes_remaining > 0) {
    uint16_t chunk_size = (bytes_remaining > LEN_DATAGRAM_MAX_PAYLOAD)
                            ? LEN_DATAGRAM_MAX_PAYLOAD
                            : bytes_remaining;

    // Copy chunk to buffer
    memcpy(temp_buffer, src, chunk_size);

    uint16_t bytes_written = ConfigMemHelper_config_mem_write(
      openlcb_node,
      address,
      chunk_size,
      &temp_buffer);

    if (bytes_written != chunk_size) {

      _direct_access = false;
      return false;  // Error or partial write

    }

    // Advance pointers for next chunk
    address += chunk_size;
    src += chunk_size;
    bytes_remaining -= chunk_size;
  }

  _direct_access = false;
  return true;
}

void ConfigMemHelper_reset_config_mem(void) {

  configuration_memory_buffer_t buffer;

  _direct_access = true;

  memset(&buffer, 0xFF, sizeof(buffer));
  uint16_t address = 0;
  for (unsigned int i = 0; i < (CONFIG_MEM_SIZE / sizeof(buffer)); i++) {

    ConfigMemHelper_config_mem_write(NULL, address, sizeof(buffer), &buffer);
    address = address + sizeof(buffer);
  }

  _direct_access = false;

}

void ConfigMemHelper_clear_config_mem(void) {

  configuration_memory_buffer_t buffer;

  _direct_access = true;

  memset(&buffer, 0x00, sizeof(buffer));
  uint16_t address = 0;
  for (unsigned int i = 0; i < (CONFIG_MEM_SIZE / sizeof(buffer)); i++) {

    ConfigMemHelper_config_mem_write(NULL, address, sizeof(buffer), &buffer);
    address = address + sizeof(buffer);
  }

  _direct_access = false;
}

bool ConfigMemHelper_nvm_is_accessible(void) {

  configuration_memory_buffer_t buffer;

  _direct_access = true;
  uint16_t bytes_read = ConfigMemHelper_config_mem_read(NULL, 0, 1, &buffer);
  _direct_access = false;

  return (bytes_read == 1);
}

bool ConfigMemHelper_is_config_mem_reset(void) {

  configuration_memory_buffer_t buffer;

  _direct_access = true;

  uint16_t bytes_read = ConfigMemHelper_config_mem_read(NULL, 0, 1, &buffer);

  _direct_access = false;

  if (bytes_read != 1) {
    Serial.println("ConfigMemHelper_is_config_mem_reset: read failed, cannot determine NVM state");
    return false;
  }

  return (buffer[0] == 0xFF);
}

