/** \copyright
 * Copyright (c) 2025, Jim Kueneman
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 *  - Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 *
 *  - Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 *
 * \file callbacks.cpp
 *
 *
 * @author Jim Kueneman
 * @date 31 Dec 2025
 */

#include "callbacks.h"
#include "config_mem_helper.h"
#include "openlcb_user_config.h"
#include "BoardSettings.h"
#include "src/pico/rpi_pico_drivers.h"
#include "src/openlcb/openlcb_application_broadcast_time.h"
#include "node_firmware.h"

#include "Arduino.h"

#include <LibPrintf.h>

#include "src/openlcb/openlcb_utilities.h"
#include "src/openlcb/openlcb_application.h"
#include "src/openlcb/openlcb_buffer_store.h"
#include "src/drivers/canbus/can_buffer_store.h"

extern void RoundhouseCallback(uint16_t callin);
extern void Roundhouse_send_pending_door_pcers();
extern config_mem_t ConfigMemHelper_config_data;

static int16_t _100ms_ticks = 0;
static int16_t _nvm_write_ticks = 0;

// Deferred EEPROM write-back: set to true whenever RAM config changes that need
// to survive a power cycle.  The 100ms timer writes to EEPROM once the flag has
// been set and 3 seconds of quiet time have elapsed, preventing write storms.
volatile bool _config_dirty = false;

static bool _log_messages = false;
static bool _can_transmission_valid = false;

void Callbacks_initialize(void) {

  // TODO: Initialize any libraries needed in this module
}

bool Callbacks_toggle_log_messages(void) {

  Serial.print("Current State of Logging is: ");
  if (!_log_messages) {
    Serial.println("ON");
    _log_messages = true;
  } else {
    Serial.println("OFF");
    _log_messages = false;
  }

  return _log_messages;
}

void Callbacks_on_consumed_event_identified(openlcb_node_t *openlcb_node, uint16_t index, event_id_t *event_id, event_status_enum status, event_payload_t *payload) {

  // If was a direct hit then index points to the nodeID in the consumers list  and event_id points to it.
  // If was a range hit then index will be 0xFFFF and the event_id is the event that was hit.

  if (index == 0xFFFF) {

    return;  // range hit — no specific consumer entry to update

  } else {

    // Use the real status this Identified message actually carries (the
    // `status` parameter), not openlcb_node->consumers.list[index].status —
    // that field is only ever written once, at consumer registration time
    // (see openlcb_application.c/openlcb_node.c), and is never updated by
    // incoming network traffic, so it can't reflect what this specific
    // message says.
    ConfigMemHelper_config_data.consumer_status[index] = status;

    // RoundhouseCallback(index) is intentionally suppressed here.
    //
    // During LCC login the stack fires on_consumed_event_identified for every
    // Consumer Identified message on the bus — including the Roundhouse's own
    // broadcasts that it generated at startup.  Acting on those would re-trigger
    // servo moves for doors that were already restored to their correct position
    // from NVM by setServoDefaults() / setupServos().  Calling MoveServo() a
    // second time during login can produce a write storm of back-to-back EEPROM
    // writes and, in the worst case, an I2C bus lockup (SDA held low).
    //
    // The Roundhouse is already in the correct state from NVM at this point.
    // All live commands arrive via on_consumed_event_pcer(), which does call
    // RoundhouseCallback().
  }
}

void Callbacks_on_consumed_event_pcer(openlcb_node_t *openlcb_node, uint16_t index, event_id_t *event_id, event_payload_t *payload) {

  // If was a direct hit then index points to the nodeID in the consumers list and event_id points to it.
  // If was a range hit then index will be 0xFFFF and the event_id is the event that was hit.

  if (index == 0xFFFF) {

    return;  // range hit — no specific consumer entry to update

  } else {

    ConfigMemHelper_config_data.consumer_status[index] = openlcb_node->consumers.list[index].status;
    
    RoundhouseCallback(index);
  }
}

void Callbacks_on_broadcast_time_time_changed(broadcast_clock_t *clock) {

  if (clock) {

    printf("Current time: %02d:%02d ", clock->state.time.hour, clock->state.time.minute);
    Serial.print(", Rate: ");
    Serial.println(clock->state.rate.rate);
  }

}

void Callbacks_on_100ms_timer_callback(void) {

  // Send any door PCERs queued by StopMoveHandler (Core 1) so consumers such as
  // the Turntable display receive the confirmed final door state.
  Roundhouse_send_pending_door_pcers();

  if (!_can_transmission_valid) {

      if (_100ms_ticks > 10) {
   
        digitalWrite(LED_BUILTIN, !digitalReadFast(LED_BUILTIN)); // Toggle on LED for a heart beat

        _100ms_ticks = 0;  // Keep it on for 5 ticks (500ms)

      }

    } else {

      digitalWrite(LED_BUILTIN, LOW); // Turn off LED

      _can_transmission_valid = false;

    }

  _100ms_ticks++;

  // Deferred EEPROM write-back: accumulate ticks while dirty, then write once
  // after 30 ticks (~3 seconds) of stability.  Resets the counter on each new
  // dirty event so rapid state changes coalesce into a single physical write.
  if (_config_dirty) {
    _nvm_write_ticks++;
    if (_nvm_write_ticks >= 30) {
      ConfigMemHelper_write(OpenLcbUserConfig_node_id, &ConfigMemHelper_config_data);
      _config_dirty = false;
      _nvm_write_ticks = 0;
    }
  } else {
    _nvm_write_ticks = 0;
  }
}

void Callbacks_on_can_rx_callback(can_msg_t *can_msg) {

  if (_log_messages) {
    gridconnect_buffer_t gridconnect;

    OpenLcbGridConnect_from_can_msg(&gridconnect, can_msg);

    unsigned int i = 0;
    Serial.print("Rx: ");
    while ((gridconnect[i] != 0x00) && (i < sizeof(gridconnect_buffer_t))) {
      Serial.print((char)gridconnect[i]);
      i++;
    }
    Serial.println();
  }

  _can_transmission_valid = true;
  digitalWrite(LED_BUILTIN, HIGH);
}

void Callbacks_on_can_tx_callback(can_msg_t *can_msg) {

  if (_log_messages) {
    gridconnect_buffer_t gridconnect;

    OpenLcbGridConnect_from_can_msg(&gridconnect, can_msg);

    unsigned int i = 0;
    Serial.print("Tx: ");
    while ((gridconnect[i] != 0x00) && (i < sizeof(gridconnect_buffer_t))) {
      Serial.print((char)gridconnect[i]);
      i++;
    }
    Serial.println();
  }

  _can_transmission_valid = true;
  digitalWrite(LED_BUILTIN, HIGH);
}

void Callbacks_alias_change_callback(uint16_t new_alias, node_id_t node_id) {

  // Print out the allocated Alias
  printf("Alias Allocation: 0x%02X  ", new_alias);
  printf("NodeID: 0x%06llX\n\n", node_id);
}

void Callbacks_operations_request_factory_reset(openlcb_statemachine_info_t *statemachine_info, config_mem_operations_request_info_t *config_mem_operations_request_info) {

  ConfigMemHelper_clear_config_mem();
  ConfigMemHelper_reset_and_write_default(OpenLcbUserConfig_node_id);

  printf("Factory Reset: NodeID = 0x%06llX\n", OpenLcbUtilities_extract_node_id_from_openlcb_payload(statemachine_info->incoming_msg_info.msg_ptr, 0));
}

// Firmware upgrade over LCC, JMRI's Download Firmware: node_firmware.h (2026-12-08, from
// LCC_RPiPico_PixelLights', which came from the Booster's; LCC_RPiPico_Common/node_backport_plan.md Phase 2).
void Callbacks_write_firmware(openlcb_statemachine_info_t *statemachine_info, config_mem_write_request_info_t *config_mem_write_request_info, write_result_t write_result) {

  NodeFirmware_write(statemachine_info, config_mem_write_request_info, write_result);
}

void Callbacks_freeze(openlcb_statemachine_info_t *statemachine_info, config_mem_operations_request_info_t *config_mem_operations_request_info) {

  NodeFirmware_freeze(statemachine_info, config_mem_operations_request_info);
}

void Callbacks_unfreeze(openlcb_statemachine_info_t *statemachine_info, config_mem_operations_request_info_t *config_mem_operations_request_info) {

  NodeFirmware_unfreeze(statemachine_info, config_mem_operations_request_info);
}

bool Callbacks_on_login_complete(openlcb_node_t *openlcb_node) {

  // This will keep being called until it return true so if the Tx buffer is full it will just keep trying on each main loop until it is sent
  
  OpenLcbApplicationBroadcastTime_start(BROADCAST_TIME_ID_DEFAULT_FAST_CLOCK);

  return OpenLcbApplicationBroadcastTime_send_query(OpenLcbUserConfig_node_id, BROADCAST_TIME_ID_DEFAULT_FAST_CLOCK);
  
}
