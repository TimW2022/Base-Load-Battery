#include "battery.h"
#include "logging.h"
#include <math.h>

// ---------------------------------------------------------------------------
// Hardware pin
// ---------------------------------------------------------------------------
static const int adcpin = 0;  // A0

// ---------------------------------------------------------------------------
// Calibration & cell geometry
// ---------------------------------------------------------------------------
static const float adc_calibration_value = 45.0f;  // volts at ADC full-scale (1024)
static const int   cellcount             = 12;

// ---------------------------------------------------------------------------
// SoC look-up table (cell voltage → % SoC)
// ---------------------------------------------------------------------------
static const int   socpoints   = 13;
static const float cellvolt[]  = { 0.000f, 2.500f, 2.600f, 2.700f, 2.800f, 2.900f, 3.000f,
                                   3.100f, 3.200f, 3.300f, 3.400f, 3.500f, 3.600f };
static const float cellpsoc[]  = { 0, 0, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110 };

// ---------------------------------------------------------------------------
// Voltage integration buffer (16 samples = 4 s at 4 Hz)
// ---------------------------------------------------------------------------
static const int voltintegrationcycles = 16;
static float     voltintbuffer[voltintegrationcycles];
static int       voltintbuffptr = 0;

// ---------------------------------------------------------------------------
// Battery energy (Ws) – initialised from SoC at boot
// ---------------------------------------------------------------------------
// static const long battery_energy_max = 31680000L;  // 8800 Wh in Ws
// static long       battery_energy     = 0;

// ---------------------------------------------------------------------------
// Battery energy (Ws) – initialised from SoC at boot
// ---------------------------------------------------------------------------
 long       battery_current_capacity_max = 230 * 1000 * 3600; // [mAs] 230 Ah
 long       battery_current_capacity = 0; // in mAs

// ---------------------------------------------------------------------------
// Status FSM internal state
// ---------------------------------------------------------------------------
static enum eBatteryStatus newBatteryStatus = deactivated;
static enum eBatteryStatus oldBatteryStatus = deactivated;
static int                 BattStatCntr     = 0;

// ---------------------------------------------------------------------------
// Initialization delay
// ---------------------------------------------------------------------------
static const int batt_init_delay = 5;  // seconds
static int       batt_init_cntr  = 0;

// SoC FSM hysteresis threshold (cycles at 4 Hz → ~5 s)
static const int BATT_STAT_HYSTERESIS = 20;

// ---------------------------------------------------------------------------
// Public state
// ---------------------------------------------------------------------------
enum eBatteryStatus BatteryStatus = initializing;

float meanvoltage = 0.0f;
float SoC_Volt    = 0.0f;
float SoC_Counted = 0.0f;
float meancellvoltage = 0.0f;

// We have severe voltage drop of about 100 mV per A in the wiring harness to the remote battery.
// As we do SoC estimation and status/emergency cut-off based on this local voltage measurement,
// we use the estimated current flow to compensate this.
// The current needs to be set by the controller-function that switches the feeders and PSUs on/off
// Battery charging is positive current-for-correction value, and feeding/discharging is negative.
int battery_current = 0; // current in mA to correct the voltage drop


// See battery.h for explanation of these flags.
bool battery_is_fully_charged = false;
bool battery_is_fully_discharged = false;

// ---------------------------------------------------------------------------
// Map a mean cell voltage to a battery status (a mini FSM)
// ---------------------------------------------------------------------------
/*
 
* It is purely based on measured system voltage, we have no BMS connectivity
* currently without hysteresis, may be added to avoid status flickering/toggling

Current BMS settings for the Battery (we shall avoid reaching the cut-off voltages):
3.530 V --> high cut-off , no charging possible any more
3.430 V --> high cut-off return point , charging possible again if falling below this voltage
2.695 V --> low cut-off  return point , surging possible again if climbing above this voltage
2.650 V --> low cut-off , surging not possible any more

Our Batt-Status mappings:

"Normal Operation" , charging and feeding possible on L1, L2 and L3
  --> 3.405 V (40.86 V) 125 mV distance to BMS cut-off <<<<  cut at ??? SoC=91% ???
  --> 3.420 V (41.04 V) 110 mV distance to BMS cut-off <<<< cut at SoC=96%
  --> 3.415 V (40.98 V) 115 mV distance to BMS cut-off
  --> 3.379 V (40.55 V) <<< Slow-Charge @ SoC~86%
    --> "High-Voltage Operation" , charging L1 only
      --> 3.450 V (41.40 V) 80 mV distance to BMS cut-off
      --> 3.382 V (40.58 V) <<<< stop @ SoC~91%
        --> "High-Voltage Stop" , no more charging
          --> 3.600 V (43.20 V)
            --> "Over-Voltage Cutoff" , just info for logging, we did not charge

"Normal Operation" , charging and feeding possible on L1, L2 and L3
  --> 2.880 V (34.56 V) 230mV distance to BMS cut-off
    --> "Low-Voltage Operation" , surging L1 only
      --> 2.750 V (33.00 V) 100 mV distance to BMS cut-off
        --> "Low-Voltage Stop" , no more surging
          --> 2.600 V (31.20 V)
            --> "Under-Voltage Cutoff" , just info for logging, we did not surge
*/


static enum eBatteryStatus batteryStatusFromCellVoltage(float meancellvoltage) {
  if      (meancellvoltage <= 2.600f)  return under_voltage_cutoff;
  else if (meancellvoltage <= 2.750f)  return low_voltage_stop;
  else if (meancellvoltage <= 2.880f)  return low_voltage_operation;
  else if (meancellvoltage <= 3.379f)  return normal;
  else if (meancellvoltage <= 3.382f)  return high_voltage_operation;
  else if (meancellvoltage <= 3.600f)  return high_voltage_stop;
  else return over_voltage_cutoff;
}


// ---------------------------------------------------------------------------
// Init
// ---------------------------------------------------------------------------
void batteryInit() {
  // Originally we fill the buffer with zeroes and wait 10+ secs for stabilization
  // Stabilization was also needed as we have some RC-Filtering in the EE-design.
  // for (int i = 0; i < voltintegrationcycles; i++) { voltintbuffer[i] = 0.0f; }

  // New Approach is to get single point measurement immediately and fill
  // As we have many SW-components that initialize before this call, the EE-RC time is not needed any more.
  float voltage        = (float)analogRead(adcpin) / 1024.0f * adc_calibration_value;
  for (int i = 0; i < voltintegrationcycles; i++) { voltintbuffer[i] = voltage; }
}

// ---------------------------------------------------------------------------
// 250 ms tick – ADC read, voltage integration, SoC calc, status FSM
// ---------------------------------------------------------------------------
void batteryTick250ms() {

  // --- ADC read & voltage calculation ---
  int   adc_value      = analogRead(adcpin);
  float voltage        = (float)adc_value / 1024.0f * adc_calibration_value;
  
  // compensate voltage drop in wiring harness
  // On charging the measured voltage to too high, so we subtract the positive compensation value.
  voltage -= (float)battery_current * 0.000095f;

  // Calculate the Voltage Rolling-Average over 16 Samples / 4 seconds.
  voltintbuffer[voltintbuffptr] = voltage;
  voltintbuffptr++;
  if (voltintbuffptr >= voltintegrationcycles) { voltintbuffptr = 0; }
  meanvoltage = 0.0f;
  for (int i = 0; i < voltintegrationcycles; i++) { meanvoltage += voltintbuffer[i]; }
  meanvoltage /= voltintegrationcycles;

  meancellvoltage = meanvoltage / cellcount;


  /*  not used any more, maybe later again if we see volt-curves makes sense to do interpolation
  // --- SoC interpolation from lookup table ---
  float cvoltp_lo = cellvolt[0];
  float cvoltp_hi = 0.0f;
  float csocpo_lo = cellpsoc[0];
  float csocpo_hi = 0.0f;
  for (int i = 1; i < socpoints; i++) {
    if (meancellvoltage > cellvolt[i - 1]) {
      cvoltp_lo = cvoltp_hi;
      csocpo_lo = csocpo_hi;
      cvoltp_hi = cellvolt[i];
      csocpo_hi = cellpsoc[i];
    }
  }
  float voltgap             = cvoltp_hi - cvoltp_lo;
  float socgap              = csocpo_hi - csocpo_lo;
  float voltrelativeposition = (voltgap != 0.0f) ? (meancellvoltage - cvoltp_lo) / voltgap : 0.0f;
  SoC_Volt = csocpo_lo + (voltrelativeposition * socgap);
  */

  // --- Battery status FSM (skip while deactivated or still initializing) ---
  if ((BatteryStatus == deactivated) || (BatteryStatus == initializing)) return;

/*  if      (SoC_Volt <= -0.1f)  newBatteryStatus = failure;
  else if (SoC_Volt <=  5.0f)  newBatteryStatus = under_voltage_cutoff;
  else if (SoC_Volt <= 10.0f)  newBatteryStatus = low_voltage;
  else if (SoC_Volt <= 90.0f)  newBatteryStatus = normal;
  else if (SoC_Volt <= 95.0f)  newBatteryStatus = high_voltage;
  else if (SoC_Volt <= 100.1f) newBatteryStatus = over_voltage_cutoff;
  else newBatteryStatus = failure; */

  newBatteryStatus = batteryStatusFromCellVoltage(meancellvoltage);

  // Hysteresis: require BATT_STAT_HYSTERESIS (5 sec) consecutive identical readings
  if (newBatteryStatus == oldBatteryStatus) {
    if (BattStatCntr < 255) { BattStatCntr++; }
    if (BattStatCntr == BATT_STAT_HYSTERESIS) {
      BatteryStatus = newBatteryStatus;
      debugOutput("Batt-Status-FSM : New Battery Status set to '" + BattStatName[BatteryStatus] + "'", 6, false);
      // Maintain the fully charged/discharged flags based on the current battery status
      if (BatteryStatus == high_voltage_stop || BatteryStatus == over_voltage_cutoff) {battery_is_fully_charged = true;}
      if (BatteryStatus == low_voltage_stop || BatteryStatus == under_voltage_cutoff) {battery_is_fully_discharged = true;}
      if (BatteryStatus == high_voltage_operation || BatteryStatus == high_voltage_stop || BatteryStatus == over_voltage_cutoff) {battery_is_fully_discharged = false;}
      if (BatteryStatus == low_voltage_operation || BatteryStatus == low_voltage_stop || BatteryStatus == under_voltage_cutoff) {battery_is_fully_charged = false;}
    }
  } else { // one glitch or status change --> reset counter
    oldBatteryStatus = newBatteryStatus;
    BattStatCntr = 0;
  }
}

// ---------------------------------------------------------------------------
// 1 s tick – initialization phase: wait for stable SoC then set energy
// ---------------------------------------------------------------------------
void batteryTick1s() {

  // --- Battery Current Capacity Calculation , plus SoC value in % ---
  battery_current_capacity = battery_current_capacity + battery_current;
  if (battery_current_capacity < 0) { battery_current_capacity = 0; }
  if (battery_current_capacity > battery_current_capacity_max) { battery_current_capacity = battery_current_capacity_max; }
  SoC_Counted = 100.0f * ((float)battery_current_capacity / (float)battery_current_capacity_max);

  // Initialization phase starts here if batt-status = unknown after boot/reset
  if (BatteryStatus != initializing) return;
  
  // wait for 15s for stable SoC then set status etc.
  batt_init_cntr++;
  if (batt_init_cntr < batt_init_delay) return;

  // one-time run after 15s of initialization delay
  enum eBatteryStatus initStatus = batteryStatusFromCellVoltage(meancellvoltage);
  BatteryStatus     = initStatus;
  oldBatteryStatus  = initStatus;
  newBatteryStatus  = initStatus;
  BattStatCntr      = 255;

  // If the current capacity is not set (after reset etc),
  // then do an initial one-time set here based on voltage.
  // A calibration of the current capacity is done by the user via the web interface,
  // or when a power cut-off from BMS occurs on 0% or 100%.
  if (battery_current_capacity == 0) {
    battery_current_capacity = (long)trunc(SoC_Volt * battery_current_capacity_max / 100.0f);
  }

  char buf[75];
  snprintf(buf, sizeof(buf), "Battery-Init : SoC = %5.1f %%", SoC_Volt);
  debugOutput(buf, 6, false);
  // snprintf(buf, sizeof(buf), "Battery-Init : Energy = %ld Ws", battery_energy);
  // debugOutput(buf, 6, false);
  debugOutput("Battery-Init :  Status set to '" + BattStatName[BatteryStatus] + "'", 6, false);
}
