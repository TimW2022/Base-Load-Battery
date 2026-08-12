#include "controller.h"
#include "battery.h"
#include "logging.h"
#include <time.h>

// ---------------------------------------------------------------------------
// GPIO pin assignments
// ---------------------------------------------------------------------------
const int iopin_charger_1 = 05;  // 200W PSU
const int iopin_charger_2 = 04;  // 750W PSU
const int iopin_feeder_1  = 12;  // 300W Inverter 1
const int iopin_feeder_2  = 13;  // 300W Inverter 2
const int iopin_feeder_3  = 14;  // 300W Inverter 3
const int iopin_LED       = 2;   // Eval-board LED (active-low)

// ---------------------------------------------------------------------------
// Operation mode state
// ---------------------------------------------------------------------------
enum eOperationMode OperationMode = deactivated_off;
String OpModeName[] = {
  "Deactivated (off)",
  "Battery Check",
  "Standby and Ready",
  "Battery Charging",
  "Line Feeding"
};

// ---------------------------------------------------------------------------
// Charge / feed levels and auto-standby timer
// ---------------------------------------------------------------------------
int  level_charging   = 0;
int  level_feeding    = 0;
long timer_to_standby = 0;

int  short_term_blocker = 0;

// ---------------------------------------------------------------------------
// Nominal power levels (watts) – informational, not used in relay logic
// ---------------------------------------------------------------------------
int power_feedlevel_1   = 300;
int power_feedlevel_2   = 600;
int power_feedlevel_3   = 900;
int power_chargelevel_1 = 200;
int power_chargelevel_2 = 700;
int power_chargelevel_3 = 900;

// ---------------------------------------------------------------------------
// Charger protection timer – prevents rapid re-energisation of the 1 kW PSU
// ---------------------------------------------------------------------------
static const int CHARGER_PROTECTION_SECONDS = 10;
static int charger_turn_on_protection_timer = 0;

int trigger_manual_cntr = 0;
int trigger_timer_cntr = 0;
int trigger_rule_cntr = 0;

// ---------------------------------------------------------------------------
// Internal helpers
// ---------------------------------------------------------------------------
static void chargingOutputsOff() {
  digitalWrite(iopin_charger_1, LOW);
  digitalWrite(iopin_charger_2, LOW);
}

static void feedingOutputsOff() {
  digitalWrite(iopin_feeder_1,  LOW);
  digitalWrite(iopin_feeder_2,  LOW);
  digitalWrite(iopin_feeder_3,  LOW);
}

static void allOutputsOff() {
  feedingOutputsOff();
  chargingOutputsOff();
  battery_current = 0;
}

static void applyChargingRelays() {
  // Charging and feeding in parallel is technically safe and possible,
  // but it is no use case, so we always turn feeding off here.
  digitalWrite(iopin_feeder_1,  LOW);
  digitalWrite(iopin_feeder_2,  LOW);
  digitalWrite(iopin_feeder_3,  LOW);

  // The two PSU are in a dual-rail design, so we can energize either or both
  digitalWrite(iopin_charger_1, level_charging == 1 || level_charging == 3 ? HIGH : LOW);
  digitalWrite(iopin_charger_2, level_charging == 2 || level_charging == 3 ? HIGH : LOW);

  // Set battery_current
  if (level_charging == 1) {
    battery_current = 5500; // 200W PSU
  } else if (level_charging == 2) {
    battery_current = 18000; // 750W PSU
  } else if (level_charging == 3) {
    battery_current = 23500; // both PSUs
  } else {
    battery_current = 0;
  }
}

static void applyFeedingRelays() {
  // Charging and feeding in parallel is technically safe and possible,
  // but it is no use case, so we always turn charging off here.
  digitalWrite(iopin_charger_1, LOW);
  digitalWrite(iopin_charger_2, LOW);
  // The 3 inverters may run parallel, so we can energize single, twin or triple.
  // In current HW design running all 3 inverters runs close to the thermal PCB/FET limit,
  // so in general we should use #1 and #3 only,
  // so the middle #2 section stays off and proves spacial distance on PCB.
  digitalWrite(iopin_feeder_1, level_feeding >= 1 ? HIGH : LOW);
  digitalWrite(iopin_feeder_2, level_feeding >= 2 ? HIGH : LOW);
  digitalWrite(iopin_feeder_3, level_feeding >= 3 ? HIGH : LOW);

  // Set battery_current
  if (level_feeding == 1) {
    battery_current = -8500; // 330W Inverter
  } else if (level_feeding == 2) {
    battery_current = -17000; // 660W Inverter
  } else if (level_feeding == 3) {
    battery_current = -25500; // 990W Inverter
  } else {
    battery_current = 0;
  }
}

static bool batteryAllowsCharging() {
  return (BatteryStatus == under_voltage_cutoff    ||
          BatteryStatus == low_voltage_stop        ||
          BatteryStatus == low_voltage_operation   ||
          BatteryStatus == normal                  ||
          BatteryStatus == high_voltage_operation);
}

static bool batteryAllowsFeeding() {
  return (BatteryStatus == low_voltage_operation   ||
          BatteryStatus == normal                  ||
          BatteryStatus == high_voltage_operation  ||
          BatteryStatus == high_voltage_stop       ||
          BatteryStatus == over_voltage_cutoff);
}

void ResetRelayProtectionTimer() {
  // Call this whenever the Operation Mode for a charger/PSU is changed to powered-on.
  // So the physical change occurs delayed, that guaranties the PSU soft-start is enabled again.
  // Any fast re-powering of a PSU may cause a hard-start with peak-current that may overload/damage the relays.
  charger_turn_on_protection_timer = CHARGER_PROTECTION_SECONDS;
}

// ---------------------------------------------------------------------------
// Init
// ---------------------------------------------------------------------------
void controllerInit() {
  pinMode(iopin_charger_1, OUTPUT);
  pinMode(iopin_charger_2, OUTPUT);
  pinMode(iopin_feeder_1,  OUTPUT);
  pinMode(iopin_feeder_2,  OUTPUT);
  pinMode(iopin_feeder_3,  OUTPUT);
  pinMode(iopin_LED,       OUTPUT);
  allOutputsOff();
  digitalWrite(iopin_LED, HIGH);  // LED off (active-low)
}

// ---------------------------------------------------------------------------
// 1 s tick
// ---------------------------------------------------------------------------
void controllerTick1s() {

  // --- Auto-standby countdown ---
  if (timer_to_standby > 0) {
    timer_to_standby--;
    if (timer_to_standby == 0 &&
        (OperationMode == battery_charging || OperationMode == line_feeding)) {
      OperationMode        = standby_neutral;
    }
  }

  // --- Daily timer events (fire on exact HH:MM at second 0) ---
  {
    static int lastFiredMinute = -1;
    struct tm  ti;
    if (getLocalTime(&ti) && ti.tm_sec == 0) {
      int nowMinute = ti.tm_hour * 60 + ti.tm_min;
      if (nowMinute != lastFiredMinute) {
        lastFiredMinute = nowMinute;
        for (int i = 0; i < TIMER_EVENT_COUNT; i++) {
          const TimerEvent &t = timerEvents[i];
          if (!t.enabled) continue;
          if (t.hour != (uint8_t)ti.tm_hour || t.minute != (uint8_t)ti.tm_min) continue;
          char msg[64];
          if (OperationMode == deactivated_off || OperationMode == check_battery) {
            snprintf(msg, sizeof(msg), "Timer %d is waived in current OperationMode", i + 1);
            debugOutput(msg, 4);
            continue; // skip timer events in these modes
          }
          // skip timer events that try to re-activate charing on full battery
          if (((eOperationMode)t.mode == battery_charging) && battery_is_fully_charged) {
            snprintf(msg, sizeof(msg), "Timer %d is waived as Battery is fully charged already", i + 1);
            debugOutput(msg, 4);
            continue; 
          }
          // skip timer events that try to re-activate feeding on full battery
          if (((eOperationMode)t.mode == line_feeding) && battery_is_fully_discharged) {
            snprintf(msg, sizeof(msg), "Timer %d is waived as Battery is fully discharged already", i + 1);
            debugOutput(msg, 4);
            continue;
          }
          OperationMode = (eOperationMode)t.mode;
          level_charging = (t.mode == (uint8_t)battery_charging) ? t.level : 0;
          level_feeding  = (t.mode == (uint8_t)line_feeding)  ? t.level : 0;
          timer_to_standby = (long)t.duration_min * 60L;
          if (OperationMode == battery_charging) {
            ResetRelayProtectionTimer(); // Prevent rapid re-powering of a PSU
          }
          trigger_timer_cntr++;
          snprintf(msg, sizeof(msg), "Timer %d fired: mode=%d lvl=%d dur=%dmin",
                   i + 1, t.mode, t.level, t.duration_min);
          debugOutput(msg, 4);
        }
      }
    }
  }

  /*
  // --- Accept pending mode transition ---
  if (Target_OperationMode != no_new_target) {
    OperationMode        = Target_OperationMode;
    Target_OperationMode = no_new_target;
  }
  */

  // Battery Safety Path : always off and exit in these states ---
  if ((BatteryStatus == failure) || (BatteryStatus  == deactivated) || (BatteryStatus  == initializing)) {
    allOutputsOff();
    OperationMode = standby_neutral; // needed here to prevent auto-restart of PSU violating protection time
    return;
  }

  // Handle the regular passive Operation-Modes
  if (OperationMode == deactivated_off || OperationMode == check_battery || OperationMode == standby_neutral) {
    allOutputsOff();
  }

  if (short_term_blocker > 0) {
    short_term_blocker--;
  } 

  // Reduce charging level if battery is in high-voltage state, to avoid over-voltage cut-off by BMS
  if (OperationMode == battery_charging) {
    if ((BatteryStatus == high_voltage_operation) && (short_term_blocker == 0)) {
      if (level_charging > 1) {
        level_charging --;
        short_term_blocker = 25; // 25 sec delay for batt-voltage stabilization
        debugOutput("Battery is in high-voltage state, reducing charging level to " + String(level_charging), 4, false);
      }
    }
    if (BatteryStatus == high_voltage_stop) {
      if (OperationMode == battery_charging) {
        OperationMode = standby_neutral;
        debugOutput("Battery is in high-voltage stop area, Charging is stopped.", 4, false);
      }
    }
  }

  // Reduce feeding level if battery is in high-voltage state, to avoid under-voltage cut-off by BMS
  if (OperationMode == line_feeding){
    if ((BatteryStatus == low_voltage_operation) && (short_term_blocker == 0)) {
      if (level_feeding > 1) {
        level_feeding --;
        short_term_blocker = 25; // 25 sec delay for batt-voltage stabilization
        debugOutput("Battery is in low-voltage state, reducing feeding level to " + String(level_feeding), 4, false);
      }
    }
    if (BatteryStatus == low_voltage_stop) {
      if (OperationMode == line_feeding) {
        OperationMode = standby_neutral;
        debugOutput("Battery is in low-voltage stop area, Feeding is stopped.", 4, false);
      }
    }
  }

  // Handle the regular charging Operation-Modes , Do charging relay control
  // Re-Set the status on GPIO each second, even if logically one-time set would be ok
  if (OperationMode == battery_charging && batteryAllowsCharging() && charger_turn_on_protection_timer == 0) {
      applyChargingRelays();
      battery_is_fully_discharged = false;
  }

  // Handle the regular feeding Operation-Modes , Do feeding fet/relay control
  // Re-Set the status on GPIO each second, even if logically one-time set would be ok
  if (OperationMode == line_feeding && batteryAllowsFeeding()) {
    applyFeedingRelays();
    battery_is_fully_charged = false;
  }

  // Block cross-functionality. Technical possible but irritating and no reasonable mode.
  if (OperationMode == battery_charging) {
      feedingOutputsOff();
  }
  if (OperationMode == line_feeding) {
      chargingOutputsOff();
  }

  // ... and care for the charger protection timer
  if (charger_turn_on_protection_timer > 0) {
      charger_turn_on_protection_timer--;
    }
}
