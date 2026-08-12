#pragma once
#include <Arduino.h>

// ---------------------------------------------------------------------------
// NTP sync mode
// ---------------------------------------------------------------------------
enum eNtpMode : uint8_t {
    NTP_OFF    = 0,  // no time sync
    NTP_ONCE   = 1,  // sync on boot only (SNTP resyncs are still active internally)
    NTP_ALWAYS = 2   // explicit periodic configTime calls (same SNTP behaviour)
};

// ---------------------------------------------------------------------------
// Timer events (daily, time-of-day trigger)
// ---------------------------------------------------------------------------
#define TIMER_EVENT_COUNT 16

struct TimerEvent {
    uint8_t  hour;          // 0–23
    uint8_t  minute;        // 0–59
    uint8_t  mode;          // eOperationMode cast to uint8_t (0=off,2=standby,3=charging,4=feeding)
    uint8_t  level;         // power level 1–3 (charging or feeding); ignored for off/standby
    uint16_t duration_min;  // minutes before auto-standby reverts; 0 = no auto-revert
    bool     enabled;
};

extern eNtpMode   ntpMode;
extern char       ntpServer[64];
extern int        ntpTzOffsetH;
extern TimerEvent timerEvents[TIMER_EVENT_COUNT];

// Device hostname – used for WiFi hostname and as the syslog source identifier.
// Kept short (max 19 chars) since it is prepended to every syslog line.
extern char deviceHostname[20];

// Mount LittleFS and load saved config. Call once in setup() before setUpWebServer().
void configInit();

// Persist current config to LittleFS. Called internally after each API change.
void configSave();

// Validate (1-19 chars, [A-Za-z0-9-]) and apply a new device hostname.
// Returns false and leaves deviceHostname unchanged if newName is invalid.
bool setDeviceHostname(const char* newName);

// Return the persisted config file's raw text (key=value lines), for
// download/backup via the website. Saves current state first so the export
// always reflects the live in-memory values. Returns "" on failure.
String configExportText();

// Overwrite the config file with the given raw text and reload all settings
// from it. Unknown/malformed lines are ignored (same tolerant parser used at
// boot). Returns false if the file could not be written.
bool configImportText(const String &text);
