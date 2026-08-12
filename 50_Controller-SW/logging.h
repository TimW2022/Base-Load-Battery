#pragma once

#include <Arduino.h>

// ---------------------------------------------------------------------------
// Common line length for all log buffers
// ---------------------------------------------------------------------------
static const int LOG_LINE_LEN = 192;

// ---------------------------------------------------------------------------
// Buf-1  BootLogLines  (18 x 192 = 3456 bytes)
// Boot-phase messages, all log levels, 1-time-filled – stops writing when full.
// Written only when debugOutput(..., setupLog=true) is called.
// ---------------------------------------------------------------------------
static const int BOOT_MAX_LINES = 18;
extern char BootLogLines[BOOT_MAX_LINES][LOG_LINE_LEN];
extern int  bootLogWritePtr;   // number of lines written so far
extern bool bootLogFull;

// ---------------------------------------------------------------------------
// Buf-2  GeneralLogLines  (25 x 192 = 4800 bytes)
// All log levels, rolling ring buffer, always written.
// ---------------------------------------------------------------------------
static const int GEN_MAX_LINES = 25;
extern char GeneralLogLines[GEN_MAX_LINES][LOG_LINE_LEN];
extern int  genLogWritePtr;

// ---------------------------------------------------------------------------
// Buf-3  ErrorInitialLogLines  (10 x 192 = 1920 bytes)
// FATAL+ERROR only (logLevel <= 2), 1-time-filled – stops when full.
// Once full, error writes switch automatically to Buf-4.
// ---------------------------------------------------------------------------
static const int ERR_INIT_MAX_LINES = 10;
extern char ErrorInitialLogLines[ERR_INIT_MAX_LINES][LOG_LINE_LEN];
extern int  errInitWritePtr;
extern bool errInitFull;

// ---------------------------------------------------------------------------
// Buf-4  ErrorRollingLogLines  (10 x 192 = 1920 bytes)
// FATAL+ERROR only (logLevel <= 2), rolling ring buffer.
// Active only after Buf-3 is full.
// ---------------------------------------------------------------------------
static const int ERR_ROLL_MAX_LINES = 10;
extern char ErrorRollingLogLines[ERR_ROLL_MAX_LINES][LOG_LINE_LEN];
extern int  errRollWritePtr;

// ---------------------------------------------------------------------------
// Log level names
// ---------------------------------------------------------------------------
extern const char* const LOG_LEVEL_NAMES[];
extern const int MIN_LOG_LEVEL;

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

// Call once after WiFi is connected to enable UDP syslog broadcast.
void initSyslog(const char* deviceHostname);

// Log a message.
//   setupLog=true  -> also written to BootLogLines (Buf-1)
//   logLevel 1-2   -> also written to ErrorInitialLogLines or ErrorRollingLogLines
void debugOutput(const char* text, int logLevel = 4, bool setupLog = false);
void debugOutput(const String& text, int logLevel = 4, bool setupLog = false);
