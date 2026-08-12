#pragma once

#include <Arduino.h>

// ---------------------------------------------------------------------------
// Battery status states , needed to optimize GLB's operation
// ---------------------------------------------------------------------------

enum eBatteryStatus {
  failure, // not used currently, we cannot detect a real failure without BMS connectivity
  deactivated, // not used currently, we use Operation Mode 'deactivated_off' instead
  initializing, // stays here for ~10s after boot/reset to get stable voltage measurement
  under_voltage_cutoff, // BMS has cut off the battery (supply) due to low voltage
  low_voltage_stop, // no more feeding power now to avoid under-voltage BMS cut-off
  low_voltage_operation, // normal but we should minimize feeding power now to avoid under-voltage BMS cut-off
  normal, // normal operation, all feeding and charging levels are ok
  high_voltage_operation, // normal but we should minimize charging now to avoid over-voltage BMS cut-off
  high_voltage_stop, // no more charging now to avoid over-voltage BMS cut-off
  over_voltage_cutoff // BMS has cut off the battery (charging) due to high voltage
};
extern enum eBatteryStatus BatteryStatus;

// Fixed element count for the name tables below, tied directly to the enum so it can't
// drift out of sync (over_voltage_cutoff is the last enumerator).
constexpr int BattStatCount = over_voltage_cutoff + 1;

// Name tables, indexed by eBatteryStatus. Defined here (not just declared) using C++17
// `inline` so the definition can safely live in the header without violating the
// One Definition Rule across the multiple .cpp files that include this header.
inline String BattStatName[BattStatCount] = {
  "Failure",
  "Deactivated",
  "Initializing",
  "Under-Voltage Cutoff",
  "Low-Voltage Stop",
  "Low-Voltage Operation",
  "Normal Operation",
  "High-Voltage Operation",
  "High-Voltage Stop",
  "Over-Voltage Cutoff"
};
inline const char* const BattStatShort[BattStatCount] = {
  "fail", "deact", "init", 
  "cutoff_lo", "low_stop", "low_op", 
  "normal", 
  "high_op", "high_stop", "cutoff_hi"
};
static_assert(sizeof(BattStatShort) / sizeof(BattStatShort[0]) == BattStatCount,
              "BattStatShort entries must match eBatteryStatus enumerator count");

extern int battery_current;

// We use timer-events to ramp down (gradually adjust) the charging/discharging curve,
// i.e. timer(n)=C/D-L3, timer(n+1)=C/D-L2, timer(n+2)=C/D-L1, timer(n+3)=standby.
// In cases where a higher level already achieved a full charged or discharged battery status,
// the action is stopped via the "_Stop" status, but a following later timer-event would
// restart a charge or feed again, which makes no sense.
// Solution: We introduce below 2 bools that are set true on the _Stop event.
// They prevent then a timer based action of same meaning (charge resp feed).
// As soon as the counter-action is seen, the boolean flag is cleared again, and the next
// timer event will be allowed. This flow shall prevent the daily unnecessary re-triggering in
// case of full/stop-status was achieved already, but it will not block any manual triggering.
// Any short (1sec) counter-action will clear that flag and a re-start of the potential unnecessary 
// action may be timer-started again, but this will not happen in a usefull daily timer setup.

extern bool battery_is_fully_charged;
extern bool battery_is_fully_discharged;


// We want to display and debug this info, also a setting in the webserver, so we keep it as a global variable.
extern long battery_current_capacity;
extern long battery_current_capacity_max;

// ---------------------------------------------------------------------------
// Voltage / SoC readings (read-only for other modules)
// ---------------------------------------------------------------------------
extern float meanvoltage;
extern float SoC_Volt;
extern float SoC_Counted;

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

// Call once in setup() to zero the integration buffer.
void batteryInit();

// Call every 250 ms (4 Hz) to sample ADC, update meanvoltage and SoC,
// and advance the battery-status FSM.
void batteryTick250ms();

// Call every 1 s to run the initialization delay and set the initial
// battery energy / status from the first stable SoC reading.
void batteryTick1s();
