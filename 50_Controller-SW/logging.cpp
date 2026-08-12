#include "logging.h"
#include "SimpleSyslog.h"
#include <time.h>

// ---------------------------------------------------------------------------
// 4-buffer storage  (total ~4000 bytes as per requirements)
// ---------------------------------------------------------------------------
// Buf-1  BootLogLines       15 x 80 = 1200 bytes  1-time-fill, boot phase
char BootLogLines[BOOT_MAX_LINES][LOG_LINE_LEN];
int  bootLogWritePtr = 0;
bool bootLogFull     = false;

// Buf-2  GeneralLogLines    15 x 80 = 1200 bytes  rolling ring buffer
char GeneralLogLines[GEN_MAX_LINES][LOG_LINE_LEN];
int  genLogWritePtr  = 0;

// Buf-3  ErrorInitialLogLines  10 x 80 = 800 bytes  1-time-fill, errors
char ErrorInitialLogLines[ERR_INIT_MAX_LINES][LOG_LINE_LEN];
int  errInitWritePtr = 0;
bool errInitFull     = false;

// Buf-4  ErrorRollingLogLines  10 x 80 = 800 bytes  rolling ring buffer
char ErrorRollingLogLines[ERR_ROLL_MAX_LINES][LOG_LINE_LEN];
int  errRollWritePtr = 0;

// ---------------------------------------------------------------------------
// Level names (string literals live in flash; only 8 pointers in RAM)
// ---------------------------------------------------------------------------
const char* const LOG_LEVEL_NAMES[] = {
  "OFF", "FATAL", "ERROR", "WARN", "INFO", "DEBUG", "TRACE", "ALL"
};
const int MIN_LOG_LEVEL = 7;

// Syslog severity per log level (index = our level 0-7)
static const uint8_t SYSLOG_SEV[] = {
  PRI_DEBUG,    // 0=OFF   (never reached; filtered before here)
  PRI_CRITICAL, // 1=FATAL
  PRI_ERROR,    // 2=ERROR
  PRI_WARNING,  // 3=WARN
  PRI_INFO,     // 4=INFO
  PRI_DEBUG,    // 5=DEBUG
  PRI_DEBUG,    // 6=TRACE
  PRI_DEBUG     // 7=ALL
};

// ---------------------------------------------------------------------------
// UDP Syslog – initialized once after WiFi connects
// ---------------------------------------------------------------------------
static SimpleSyslog* syslogPtr = nullptr;
static char          _sysHostname[32];

void initSyslog(const char* deviceHostname) {
  strlcpy(_sysHostname, deviceHostname, sizeof(_sysHostname));
  // Static instance – constructed once, lives forever.
  // Broadcasts to 255.255.255.255 so any listener on the LAN receives it.
  static SimpleSyslog instance(_sysHostname, "GLB", "255.255.255.255", 5140, 192);
  syslogPtr = &instance;
}

// ---------------------------------------------------------------------------
// Internal helpers
// ---------------------------------------------------------------------------
static void getTimeStr(char* buf, size_t len) {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) {
    strlcpy(buf, "??:??:??", len);
    return;
  }
  strftime(buf, len, "%H:%M:%S", &timeinfo);
}

static void doLog(const char* text, int logLevel, bool setupLog) {
  if (logLevel > MIN_LOG_LEVEL || logLevel < 0) return;
  if (logLevel > 7) logLevel = 7;

  // -- Serial output --
  Serial.println(text);

  // -- UDP syslog: stack-only, no heap allocation --
  if (syslogPtr) {
    syslogPtr->printf(FAC_LOCAL7, SYSLOG_SEV[logLevel],
                      "[%s] %s", LOG_LEVEL_NAMES[logLevel], text);
  }

  char timebuf[10];
  getTimeStr(timebuf, sizeof(timebuf));

  // -- Buf-1: BootLogLines – 1-time-fill, boot phase only (setupLog=true) --
//  if (setupLog && !bootLogFull) {
  if ( !bootLogFull) {
    snprintf(BootLogLines[bootLogWritePtr], LOG_LINE_LEN,
             "[%s][%s] %s", timebuf, LOG_LEVEL_NAMES[logLevel], text);
    bootLogWritePtr++;
    if (bootLogWritePtr >= BOOT_MAX_LINES) bootLogFull = true;
  }

  // -- Buf-2: GeneralLogLines – rolling ring buffer, always written --
  snprintf(GeneralLogLines[genLogWritePtr], LOG_LINE_LEN,
           "[%s][%s] %s", timebuf, LOG_LEVEL_NAMES[logLevel], text);
  genLogWritePtr = (genLogWritePtr + 1) % GEN_MAX_LINES;

  // -- Buf-3 / Buf-4: error buffers, FATAL (1) and ERROR (2) only --
  if (logLevel <= 2) {
    if (!errInitFull) {
      // Buf-3: 1-time-fill initial errors
      snprintf(ErrorInitialLogLines[errInitWritePtr], LOG_LINE_LEN,
               "[%s][%s] %s", timebuf, LOG_LEVEL_NAMES[logLevel], text);
      errInitWritePtr++;
      if (errInitWritePtr >= ERR_INIT_MAX_LINES) errInitFull = true;
    } else {
      // Buf-4: rolling errors after Buf-3 is full
      snprintf(ErrorRollingLogLines[errRollWritePtr], LOG_LINE_LEN,
               "[%s][%s] %s", timebuf, LOG_LEVEL_NAMES[logLevel], text);
      errRollWritePtr = (errRollWritePtr + 1) % ERR_ROLL_MAX_LINES;
    }
  }
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------
void debugOutput(const char* text, int logLevel, bool setupLog) {
  doLog(text, logLevel, setupLog);
}

void debugOutput(const String& text, int logLevel, bool setupLog) {
  doLog(text.c_str(), logLevel, setupLog);
}

