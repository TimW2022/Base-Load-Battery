/*
  Shelly 3EM with fixed IP address 192.168.178.129 — async polling via ESPAsyncTCP.

  Polls a single endpoint per cycle instead of 3 separate /emeter/N calls:

    http://192.168.x.x/status

  ...which contains all 3 channel readings in one "emeters" array, e.g. (excerpt):

    "emeters":[{"power":0.00,...,"is_valid":true,...},
               {"power":0.00,...,"is_valid":true,...},
               {"power":0.00,...,"is_valid":true,...}]

  emeters[0] = total power to grid (in/out)
  emeters[1] = power output of the grid inverter section (used for guidance value)
  emeters[2] = power input to the PSU charging units
*/

#include "read_energy_meter.h"
#include <ESP8266WiFi.h>
#include <ESPAsyncTCP.h>
#include "logging.h"

static const char*    SHELLY_IP = "192.168.x.x";
static const uint16_t SHELLY_PORT = 80;
// Shelly's Gen1 HTTP server occasionally stalls for a few seconds (observed up to
// ~3.2 s regularly, and rarely up to ~6 s, even from a plain browser request — this
// is Shelly-side, not a defect in our polling). 2000 ms was aborting many requests
// that would have succeeded a moment later; 3500 ms covers the common slow case
// while still leaving margin before the next 10 s tick.
static const uint32_t STATUS_TIMEOUT_MS = 3500;   // watchdog for the whole /status request
static const int      GUIDANCE_WINDOW_TICKS = 18; // 3 min @ 10 s ticks
static const size_t   RESPONSE_BUF_SIZE = 1200;    // /status body + headers is ~950 bytes

// ---------------------------------------------------------------------------
// Public state
// ---------------------------------------------------------------------------
String EM_Power_Grid     = "na";
String EM_Power_Inverter = "na";
String EM_Power_Charger  = "na";
int    Inverter_Guidance_Level = -1;

// ---------------------------------------------------------------------------
// Guidance accumulation state (based on the inverter channel only)
// ---------------------------------------------------------------------------
static int  guidance_tick_cnt  = 0;
static int  guidance_fail_cnt  = 0;
static int  guidance_valid_cnt = 0;
static long guidance_sum       = 0;

// ---------------------------------------------------------------------------
// Some Debug Counters as Shelly's IP communication throws many errors
// ---------------------------------------------------------------------------
long shelly_ip_total_error_cnt = 0;
long shelly_ip_error_caused_guidance_loss = 0;

// ---------------------------------------------------------------------------
// Async polling state
// ---------------------------------------------------------------------------
enum PollState { POLL_IDLE, POLL_CONNECTING, POLL_WAITING_DATA };
static PollState    pollState = POLL_IDLE;
// Incremented on every startPoll(). Each async callback captures the generation it
// was registered for and ignores itself if that no longer matches the live one.
// This is needed in addition to the pollState==POLL_IDLE checks below: a callback
// for an already-aborted attempt (e.g. force-aborted by the watchdog) can still
// arrive late from the TCP stack *after* a new cycle has already started and is
// legitimately non-idle — pollState alone can't tell that apart from a stale event.
static uint32_t     pollGeneration = 0;
static uint32_t     pollStartedAt = 0;
static char         responseBuf[RESPONSE_BUF_SIZE];
static int          responseLen = 0;
static AsyncClient* client = nullptr;

// Extract the 3 "power" values from the "emeters":[...] array of a Shelly /status reply.
static bool parseEmeters(const char* json, float& p0, float& p1, float& p2) {
  const char* arr = strstr(json, "\"emeters\":[");
  if (!arr) return false;
  const char* arrEnd = strchr(arr, ']');
  if (!arrEnd) return false;

  size_t arrLen = arrEnd - arr;
  char buf[420];
  if (arrLen >= sizeof(buf)) arrLen = sizeof(buf) - 1;
  memcpy(buf, arr, arrLen);
  buf[arrLen] = '\0';

  float* powers[3] = { &p0, &p1, &p2 };
  const char* p = buf;
  for (int i = 0; i < 3; i++) {
    const char* pw = strstr(p, "\"power\":");
    if (!pw) return false;
    pw += 8; // length of "\"power\":"
    char* end = nullptr;
    *powers[i] = strtof(pw, &end);
    if (end == pw) return false;
    p = pw; // advance past this value so the next search finds the next channel
  }
  return true;
}

static void finishCycle(bool ok, float grid, float inverter, float charger) {
  // Re-entrancy guard: ESPAsyncTCP's AsyncClient::_error() invokes both the
  // onError AND onDisconnect callbacks synchronously for a single TCP error
  // event (see _error() in ESPAsyncTCP.cpp). Both callbacks call finishCycle()
  // here, which would otherwise count one real failure as two ticks and
  // shrink the GUIDANCE_WINDOW_TICKS averaging window (180s) to ~90s whenever
  // failures occur. Once a cycle has been finished, pollState is POLL_IDLE,
  // so ignore any further callback for the same (already-finished) attempt.
  if (pollState == POLL_IDLE) return;

  EM_Power_Grid     = ok ? String(grid, 1)     : "na";
  EM_Power_Inverter = ok ? String(inverter, 1) : "na";
  EM_Power_Charger  = ok ? String(charger, 1)  : "na";

  guidance_tick_cnt++;
  if (ok) {
    guidance_valid_cnt++;
    guidance_sum += (long)inverter;
  } else {
    guidance_fail_cnt++;
  }
  int windowFailCnt = guidance_fail_cnt; // snapshot for logging, before any reset below
  if (guidance_tick_cnt >= GUIDANCE_WINDOW_TICKS) {
    Inverter_Guidance_Level =
      (guidance_fail_cnt >= 5) ? -1 :
      (guidance_valid_cnt > 0) ? (int)(guidance_sum / guidance_valid_cnt) : -1;
    guidance_tick_cnt  = 0;
    guidance_fail_cnt  = 0;
    guidance_valid_cnt = 0;
    guidance_sum       = 0;
    if (Inverter_Guidance_Level == -1) {
      shelly_ip_error_caused_guidance_loss++;
    }
  }

  char dbg[128];
  snprintf(dbg, sizeof(dbg), "EnergyMeter: grid=%s inverter=%s charger=%s guidance=%d valids=%d fails=%d totalerrors=%d guideloss=%d",
           EM_Power_Grid.c_str(), EM_Power_Inverter.c_str(), EM_Power_Charger.c_str(),
           Inverter_Guidance_Level, guidance_valid_cnt, windowFailCnt, shelly_ip_total_error_cnt, shelly_ip_error_caused_guidance_loss);
  debugOutput(dbg, 4);

  pollState = POLL_IDLE;
  if (client) client->close();
}

static void startPoll() {
  if (!client) client = new AsyncClient();

  responseLen = 0;
  pollState = POLL_CONNECTING;
  pollStartedAt = millis();
  uint32_t myGen = ++pollGeneration; // captured by value below to detect staleness

  client->onConnect([myGen](void*, AsyncClient* c) {
    if (myGen != pollGeneration) return; // stale callback from an aborted attempt
    char req[64];
    snprintf(req, sizeof(req), "GET /status HTTP/1.0\r\nHost: %s\r\n\r\n", SHELLY_IP);
    c->write(req);
    pollState = POLL_WAITING_DATA;
  }, nullptr);

  client->onData([myGen](void*, AsyncClient*, void* data, size_t len) {
    if (myGen != pollGeneration) return; // stale callback from an aborted attempt
    int copyLen = min((int)len, (int)RESPONSE_BUF_SIZE - responseLen - 1);
    if (copyLen > 0) {
      memcpy(responseBuf + responseLen, data, copyLen);
      responseLen += copyLen;
      responseBuf[responseLen] = '\0';
    }
  }, nullptr);

  client->onDisconnect([myGen](void*, AsyncClient*) {
    // ESPAsyncTCP fires onError immediately before onDisconnect for the same
    // TCP error event (see finishCycle() comment). Once that first callback
    // has finished the cycle, pollState is POLL_IDLE — skip this duplicate
    // callback entirely so we don't log a misleading generic message on top
    // of the specific error already reported below. The generation check also
    // rejects late events from an attempt aborted earlier by the watchdog.
    if (myGen != pollGeneration || pollState == POLL_IDLE) return;
    float grid, inverter, charger;
    bool ok = (responseLen > 0) && parseEmeters(responseBuf, grid, inverter, charger);
    if (!ok) {
      char dbg[128];
      snprintf(dbg, sizeof(dbg),
               "EnergyMeter: disconnect without valid data (state=%s, responseLen=%d)",
               pollState == POLL_CONNECTING ? "connecting" : "waiting-data", responseLen);
      debugOutput(dbg, 3);
      shelly_ip_total_error_cnt++;
    }
    finishCycle(ok, ok ? grid : 0.0f, ok ? inverter : 0.0f, ok ? charger : 0.0f);
  }, nullptr);

  client->onError([myGen](void*, AsyncClient* c, int8_t err) {
    if (myGen != pollGeneration || pollState == POLL_IDLE) return; // see onDisconnect comment above
    char dbg[128];
    snprintf(dbg, sizeof(dbg), "EnergyMeter: TCP error: %s (err=%d, state=%s)",
             c->errorToString(err), err,
             pollState == POLL_CONNECTING ? "connecting" : "waiting-data");
    debugOutput(dbg, 3);
    shelly_ip_total_error_cnt++;
    finishCycle(false, 0.0f, 0.0f, 0.0f);
  }, nullptr);

  client->onTimeout([myGen](void*, AsyncClient*, uint32_t time) {
    if (myGen != pollGeneration || pollState == POLL_IDLE) return;
    char dbg[96];
    snprintf(dbg, sizeof(dbg), "EnergyMeter: ACK timeout after %u ms", (unsigned)time);
    debugOutput(dbg, 3);
    shelly_ip_total_error_cnt++;
    finishCycle(false, 0.0f, 0.0f, 0.0f);
  }, nullptr);

  client->connect(SHELLY_IP, SHELLY_PORT);
}

void energyMeterInit() {
  EM_Power_Grid = EM_Power_Inverter = EM_Power_Charger = "na";
  Inverter_Guidance_Level = -1;
  guidance_tick_cnt  = 0;
  guidance_fail_cnt  = 0;
  guidance_valid_cnt = 0;
  guidance_sum       = 0;
  pollState = POLL_IDLE;
}

void energyMeterTick10s() {
  if (WiFi.status() != WL_CONNECTED) {
    EM_Power_Grid = EM_Power_Inverter = EM_Power_Charger = "na";
    Inverter_Guidance_Level = -1;
    return;
  }
  if (pollState != POLL_IDLE) {
    char dbg[112];
    snprintf(dbg, sizeof(dbg),
             "EnergyMeter: previous cycle still in progress at next tick (state=%s) — force-abort",
             pollState == POLL_CONNECTING ? "connecting" : "waiting-data");
    debugOutput(dbg, 3);
    finishCycle(false, 0.0f, 0.0f, 0.0f); // previous cycle still stuck — force-abort
  }
  startPoll();
}

void energyMeterPoll() {
  if (pollState != POLL_IDLE && millis() - pollStartedAt > STATUS_TIMEOUT_MS) {
    char dbg[112];
    snprintf(dbg, sizeof(dbg),
             "EnergyMeter: request watchdog timeout after %lu ms (state=%s)",
             (unsigned long)(millis() - pollStartedAt),
             pollState == POLL_CONNECTING ? "connecting" : "waiting-data");
    debugOutput(dbg, 3);
    shelly_ip_total_error_cnt++;
    finishCycle(false, 0.0f, 0.0f, 0.0f);
  }
}
