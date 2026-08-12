#pragma once

#include <Arduino.h>

// ---------------------------------------------------------------------------
// Shelly 3EM readings, polled via a single async GET /status request.
// "na" if the device is unreachable or the reply could not be parsed.
// ch0 = total grid power (in/out), ch1 = inverter output, ch2 = charger input
// ---------------------------------------------------------------------------
extern String EM_Power_Grid;
extern String EM_Power_Inverter;
extern String EM_Power_Charger;

// -1  = no valid guidance available currently
// 0   = inverter group has no meaningful power delivery
// 1..2800 = mean inverter power (W) over the averaging window
extern int Inverter_Guidance_Level;

// Call once from setup().
void energyMeterInit();

// Call every 10 s from the main loop to start a new /status poll.
void energyMeterTick10s();

// Call every loop() iteration (cheap) to service the request watchdog.
void energyMeterPoll();
