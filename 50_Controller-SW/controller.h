#pragma once

#include <Arduino.h>
#include "config.h"

// ---------------------------------------------------------------------------
// GPIO pin assignments
// ---------------------------------------------------------------------------
extern const int iopin_charger_1;  // PSU 1, 200W Charging   
extern const int iopin_charger_2;  // PSU 2, 750W Charging
extern const int iopin_feeder_1;   // Inverter 1, 300W Feeding
extern const int iopin_feeder_2;   // Inverter 2, 300W Feeding
extern const int iopin_feeder_3;   // Inverter 3, 300W Feeding
extern const int iopin_LED;        // Eval-board LED (active-low)

// ---------------------------------------------------------------------------
// Operation modes
// ---------------------------------------------------------------------------
enum eOperationMode {
  deactivated_off,
  check_battery,
  standby_neutral,
  battery_charging,
  line_feeding
};

extern enum eOperationMode OperationMode;
// extern enum eOperationMode Target_OperationMode;
extern String              OpModeName[];

// ---------------------------------------------------------------------------
// Charge / feed level and timer (read/write by webserver handler)
// ---------------------------------------------------------------------------
extern int  level_charging; // 0 = off, 1 = low(200W), 2 = medium (750W), 3 = high (950W, both PSUs)
extern int  level_feeding; // 0 = off, 1 = low(300W), 2 = medium (600W, 2 Inv.), 3 = high (900W, all inverters)
extern long timer_to_standby;  // counts down in seconds; 0 = no active timer

// ---------------------------------------------------------------------------
// Some Debug Counters
// ---------------------------------------------------------------------------
 extern int  trigger_manual_cntr;
 extern int  trigger_timer_cntr;
 extern int  trigger_rule_cntr;

// ---------------------------------------------------------------------------
// Power levels (watts) for each relay combination
// ---------------------------------------------------------------------------
extern int power_feedlevel_1;
extern int power_feedlevel_2;
extern int power_feedlevel_3;
extern int power_chargelevel_1;
extern int power_chargelevel_2;
extern int power_chargelevel_3;

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

// Call once in setup() to configure GPIO directions and safe initial state.
void controllerInit();

// Call every 1 s from loop() to advance the FSM and update relay outputs.
void controllerTick1s();

// To be called from any external code that puts OperationMode to battery_charging
void ResetRelayProtectionTimer();

// Blink the status LED; call from loop() alongside loopmscounter.
// void controllerUpdateLED(long loopmscounter);  <<<<<<  removed here, is implemented in main.cpp
