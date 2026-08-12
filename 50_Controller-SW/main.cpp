// ============================================================================
// main.cpp – GLB Battery Controller
// Wires together the modules: config, logging, battery, controller, webserver
// ============================================================================

#include <Arduino.h>
#include <ArduinoOTA.h>
#include "timers.h"
#include "config.h"
#include "wifi.h"
#include "logging.h"
#include "battery.h"
#include "controller.h"
#include "webserver.h"
#include "read_energy_meter.h"

// ---------------------------------------------------------------------------
// Loop-timing helpers
// ---------------------------------------------------------------------------
static long looptimestamp = 0;
static long loopmscounter = 0;
static uint32_t rawLoopCount = 0;

// Exposed to webserver for the CPU-usage header badge (updated every 1 s)
float g_cpuLoad = 0.0f;

// ---------------------------------------------------------------------------
// OTA setup
// ---------------------------------------------------------------------------
static void setUpOverTheAirProgramming() {
  ArduinoOTA.setPassword("my-ota-password");
  ArduinoOTA.begin();
}

// ---------------------------------------------------------------------------
// Free-heap helper
// ---------------------------------------------------------------------------
static String FreeHeapOnThisESP() {
  char buf[20];
  ltoa(ESP.getFreeHeap(), buf, 10);
  return "FreeHeap : " + String(buf);
}

// ############################################################################
// #### setup() ###############################################################

void setup() {
  // GPIO and safe relay state first
  controllerInit();

  // Init log ring buffers
  for (int i = 0; i < BOOT_MAX_LINES;      i++) { BootLogLines[i][0]           = '\0'; }
  for (int i = 0; i < GEN_MAX_LINES;       i++) { GeneralLogLines[i][0]        = '\0'; }
  for (int i = 0; i < ERR_INIT_MAX_LINES;  i++) { ErrorInitialLogLines[i][0]   = '\0'; }
  for (int i = 0; i < ERR_ROLL_MAX_LINES;  i++) { ErrorRollingLogLines[i][0]   = '\0'; }

  Serial.begin(115200);
  Serial.println("\n##############################################");
  debugOutput("Booted. Setup starts...", 4, true);

  debugOutput("Loading config from flash...", 4, true);
  configInit();

  debugOutput("Connecting to WiFi (captive portal if needed)...", 4, true);
  connectWiFiWithManager();
  initSyslog(deviceHostname);

  debugOutput("Starting web server...", 4, true);
  setUpWebServer();

  debugOutput("Starting OTA service...", 4, true);
  setUpOverTheAirProgramming();

  if (ntpMode != NTP_OFF) {
    debugOutput("Syncing NTP time...", 4, true);
    configTime((long)ntpTzOffsetH * 3600L, 0, ntpServer);
  } else {
    debugOutput("NTP disabled (manual time mode)", 4, true);
  }

  batteryInit();
  energyMeterInit();

  debugOutput("Setup complete.", 4, true);
  debugOutput(FreeHeapOnThisESP(), 4, true);
  debugOutput("GLB Controller booted.", 5);
}


// ############################################################################
// #### loop() ################################################################

void loop() {
  rawLoopCount++;
  looptimestamp = millis();

  // ms counter reset and periodic syslog heartbeat
  EVERY_N_MILLISECONDS(1) {
    loopmscounter++;
    // LED heartbeat blinker function
    if (loopmscounter == 1)  { digitalWrite(iopin_LED, LOW);  }  // on
    if (loopmscounter == 55) { digitalWrite(iopin_LED, HIGH); }  // off
    // Reset counter and 1s heartbeat to syslog
    if (loopmscounter >= 1000) {
      loopmscounter -= 1000;

    }
    // ---------------------------------------------------------------------------
  }
  

  ArduinoOTA.handle();
  webServerHandle();
  energyMeterPoll();

  // 4 Hz – ADC read, voltage integration, SoC calc, battery status FSM
  EVERY_N_MILLISECONDS(250) {
    batteryTick250ms();
  }

  // 10 s – poll Shelly 3EM /status for grid/inverter/charger power
  EVERY_N_SECONDS(10) {
    energyMeterTick10s();
  }
  
  /* // moved to 1s-HB ouput
  // 60 s – log free heap to setup log
  EVERY_N_SECONDS(60) {
    debugOutput(FreeHeapOnThisESP(), 4, true);
  }
  */

  // 1 s – operation mode FSM, relay control, battery init sequencing
  EVERY_N_MILLISECONDS(1000) {
    controllerTick1s();
    batteryTick1s();
    // Estimate CPU-Utilization, Log raw loop count to syslog
    // As we have 1 ms events as fastest actions, we need at least 1000 loops per second
    // then the CPU is 100% utilized. If we have 2000 loops per second, the CPU is 50% utilized...
    // CPU-Load = 1000/rawLoopCount * 100% [%];
    // headroom_ticks = (rawLoopCount-1000)/10;  // 10 ticks = 1% CPU headroom
    float cpuLoad = 1000.0f / rawLoopCount * 100.0f;
    g_cpuLoad = cpuLoad;

    // Create 1 line heartbeat-log output per second. Following data shall be contained:
    //   up [seconds] - seconds since boot
    //   cpu [%] - CPU load in percent, format is ddd.d, may go over 100%
    //   loops [] - raw loop count per second, may go up to 50000
    //   heap [] - free RAM heap space in bytes, may go down to 0
    //   opermode [namestring] - current operation mode info in short:
    //       deactivated, battcheck, standby, charge_1, charge_2, charge_3, feed_1, feed_2, feed_3, unknown
    //   battstat [namestring] - current battery status info in short:
    //       init, failure, deactivated, normal, unknown
    //   volt [V] - battery voltage measured at system, e.g. 33.5V
    //   soc_v [%] - state of charge estimated by voltage
    //   soc_c [%] - state of charge by counting coulombs plus voltage limit considered
    //   trig_m [counter] - number of triggers (manual mode changes via web) since boot
    //   trig_t [counter] - number of trigger (timer based) since boot
    //   trig_r [counter] - number of trigger (rule based) since boot
    //
    // The example format of the data:
    // "HB up=12345s cpu=6.6% loops=12345 heap=12345 opmode=charge_2 battstat=normal volt=33.5V soc_v=55.5% soc_c=35.525% trig_m=3 trig_t=12 trig_r=0"

    // Build short opmode string
    char opmode_str[14];
    if (OperationMode == battery_charging)
      snprintf(opmode_str, sizeof(opmode_str), "charge_%d", level_charging);
    else if (OperationMode == line_feeding)
      snprintf(opmode_str, sizeof(opmode_str), "feed_%d", level_feeding);
    else { // we can simply map the 1st 3 index values to the short string names, as they are same order as the enum
      const char* om[] = {"deactivated", "battcheck", "standby"};
      snprintf(opmode_str, sizeof(opmode_str), "%s",
               (int)OperationMode < 3 ? om[(int)OperationMode] : "unknown");
    }

    // Short battery status names — declared in battery.h next to the eBatteryStatus enum
    const char* bstat = ((int)BatteryStatus >= 0 && (int)BatteryStatus < BattStatCount)
                        ? BattStatShort[(int)BatteryStatus] : "unknown";

    char hblogline[192];
    snprintf(hblogline, sizeof(hblogline),
      "HB up=%lus cpu=%.1f%% loops=%u heap=%u opmode=%s battstat=%s volt=%.2fV soc_v=%.1f%% soc_c=%.3f%% trig_m=%d trig_t=%d trig_r=%d",
      millis() / 1000UL,
      cpuLoad, rawLoopCount, ESP.getFreeHeap(),
      opmode_str, bstat,
      meanvoltage, SoC_Volt, SoC_Counted,
      trigger_manual_cntr, trigger_timer_cntr, trigger_rule_cntr);
    debugOutput(hblogline, 5);
    rawLoopCount = 0;

    // temp status debug
    /*
   debugOutput("*************************************", 5);
   debugOutput("battery_is_fully_charged=" + String(battery_is_fully_charged), 5);
   debugOutput("battery_is_fully_discharged=" + String(battery_is_fully_discharged), 5);
    */

  }
}

