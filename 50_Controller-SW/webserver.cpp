#include "webserver.h"
#include "wifi.h"
#include "logging.h"
#include "battery.h"
#include "controller.h"
#include "config.h"
#include "website.h"
#include <time.h>
#include <ESP8266WiFi.h>

extern float g_cpuLoad;  // updated every 1 s in main.cpp loop

ESP8266WebServer server(80);

// ---------------------------------------------------------------------------
// Helper: JSON-escape a C-string into a fixed buffer
// ---------------------------------------------------------------------------
static void jsonEsc(char *out, size_t outlen, const char *in) {
    size_t j = 0;
    for (size_t i = 0; in[i] && j < outlen - 3; i++) {
        char c = in[i];
        if (c == '"' || c == '\\') { out[j++] = '\\'; out[j++] = c; }
        else if ((unsigned char)c >= 0x20) { out[j++] = c; }
    }
    out[j] = '\0';
}

static void sendOk()  { server.send(200, "application/json", "{\"ok\":true}"); }
static void sendErr(const char *msg) {
    char buf[128];
    snprintf(buf, sizeof(buf), "{\"ok\":false,\"err\":\"%s\"}", msg);
    server.send(400, "application/json", buf);
}

// ---------------------------------------------------------------------------
// GET /  →  single-page app from PROGMEM flash (zero heap cost)
// ---------------------------------------------------------------------------
static void handleRoot() {
    server.send_P(200, PSTR("text/html; charset=utf-8"), WEBSITE_HTML);
}

// ---------------------------------------------------------------------------
// GET /api/status
// ---------------------------------------------------------------------------
static void handleApiStatus() {
    char datebuf[12] = "??" "-??" "-??";
    char timebuf[10] = "??" ":??" ":??";
    struct tm ti;
    if (getLocalTime(&ti)) {
        strftime(datebuf, sizeof(datebuf), "%Y-%m-%d", &ti);
        strftime(timebuf, sizeof(timebuf), "%H:%M:%S", &ti);
    }

    int modeIdx = ((int)OperationMode >= 0 && (int)OperationMode < 6) ? (int)OperationMode : 0;
    int batIdx  = ((int)BatteryStatus >= 0 && (int)BatteryStatus < BattStatCount) ? (int)BatteryStatus : 0;

    char modeName[32], batName[32], hostName[40];
    jsonEsc(modeName, sizeof(modeName), OpModeName[modeIdx].c_str());
    jsonEsc(batName,  sizeof(batName),  BattStatName[batIdx].c_str());
    jsonEsc(hostName, sizeof(hostName), deviceHostname);

    char buf[440];
    snprintf(buf, sizeof(buf),
        "{\"hostname\":\"%s\",\"uptime_s\":%lu,\"date\":\"%s\",\"time\":\"%s\","
        "\"heap_free\":%u,\"cpu_pct\":%.1f,"
        "\"mode\":\"%s\",\"mode_id\":%d,"
        "\"level_charging\":%d,\"level_feeding\":%d,\"timer_s\":%ld,"
        "\"bat_status\":\"%s\",\"bat_status_id\":%d,"
        "\"voltage_v\":%.2f,\"soc_pct\":%.1f}",
        hostName,
        millis() / 1000UL, datebuf, timebuf,
        (unsigned)ESP.getFreeHeap(), (double)g_cpuLoad,
        modeName, modeIdx,
        level_charging, level_feeding, timer_to_standby,
        batName, batIdx,
        (double)meanvoltage, (double)SoC_Counted);

    server.send(200, "application/json", buf);
}

// ---------------------------------------------------------------------------
// GET /api/wifi
// ---------------------------------------------------------------------------
static void handleApiWifi() {
    bool connected = (WiFi.status() == WL_CONNECTED);
    char ssidBuf[36], ipBuf[20];
    jsonEsc(ssidBuf, sizeof(ssidBuf), WiFi.SSID().c_str());
    strlcpy(ipBuf, WiFi.localIP().toString().c_str(), sizeof(ipBuf));

    char buf[192];
    snprintf(buf, sizeof(buf),
        "{\"connected\":%s,\"ssid\":\"%s\",\"ip\":\"%s\",\"rssi\":%d}",
        connected ? "true" : "false",
        ssidBuf, ipBuf, (int)WiFi.RSSI());
    server.send(200, "application/json", buf);
}

// ---------------------------------------------------------------------------
// POST /api/wifi/reset
// ---------------------------------------------------------------------------
static void handleApiWifiReset() {
    sendOk();
    delay(200);
    resetWifiAndRestart();
}

// ---------------------------------------------------------------------------
// POST /api/wifi/connect  – ssid=...&pass=...
// ---------------------------------------------------------------------------
static void handleApiWifiConnect() {
    if (!server.hasArg("ssid")) { sendErr("missing ssid"); return; }
    String ssid = server.arg("ssid");
    String pass = server.arg("pass");
    ssid.trim();
    if (ssid.length() == 0 || ssid.length() > 32) { sendErr("invalid ssid"); return; }
    if (pass.length() > 64) { sendErr("password too long"); return; }

    sendOk();
    delay(200);
    WiFi.persistent(true);
    WiFi.begin(ssid.c_str(), pass.c_str());
    delay(200);
    ESP.restart();
}

// ---------------------------------------------------------------------------
// GET /api/logs/boot  →  { "lines":[...] }
// Serves Buf-1 BootLogLines (1-time-filled, sequential, not a ring buffer)
// ---------------------------------------------------------------------------
static void handleApiLogsBoot() {
    String json = "{\"lines\":[";
    bool first = true;
    for (int i = 0; i < bootLogWritePtr; i++) {
        char esc[LOG_LINE_LEN + 8];
        jsonEsc(esc, sizeof(esc), BootLogLines[i]);
        if (!first) json += ',';
        json += '"'; json += esc; json += '"';
        first = false;
    }
    json += "]}";
    server.send(200, "application/json", json);
}

// ---------------------------------------------------------------------------
// GET /api/logs/errors  →  { "initial":[...], "rolling":[...] }
// Serves Buf-3 ErrorInitialLogLines (1-time-fill) + Buf-4 ErrorRollingLogLines (ring)
// ---------------------------------------------------------------------------
static void handleApiLogsErrors() {
    String json = "{\"initial\":[";
    bool first = true;
    for (int i = 0; i < errInitWritePtr; i++) {
        char esc[LOG_LINE_LEN + 8];
        jsonEsc(esc, sizeof(esc), ErrorInitialLogLines[i]);
        if (!first) json += ',';
        json += '"'; json += esc; json += '"';
        first = false;
    }
    json += "],\"rolling\":[";
    first = true;
    // errRollWritePtr already points at the oldest surviving entry once the
    // ring buffer has wrapped (it's the slot about to be overwritten next).
    int readptr = errRollWritePtr % ERR_ROLL_MAX_LINES;
    for (int i = 0; i < ERR_ROLL_MAX_LINES; i++) {
        if (ErrorRollingLogLines[readptr][0]) {
            char esc[LOG_LINE_LEN + 8];
            jsonEsc(esc, sizeof(esc), ErrorRollingLogLines[readptr]);
            if (!first) json += ',';
            json += '"'; json += esc; json += '"';
            first = false;
        }
        readptr = (readptr + 1) % ERR_ROLL_MAX_LINES;
    }
    json += "]}";
    server.send(200, "application/json", json);
}

// ---------------------------------------------------------------------------
// GET /api/logs/running  →  { "lines":[...] }
// Serves Buf-2 GeneralLogLines (rolling ring buffer, all levels)
// ---------------------------------------------------------------------------
static void handleApiLogsRunning() {
    String json = "{\"lines\":[";
    bool first = true;
    // genLogWritePtr already points at the oldest surviving entry once the
    // ring buffer has wrapped (it's the slot about to be overwritten next).
    int readptr = genLogWritePtr % GEN_MAX_LINES;
    for (int i = 0; i < GEN_MAX_LINES; i++) {
        if (GeneralLogLines[readptr][0]) {
            char esc[LOG_LINE_LEN + 8];
            jsonEsc(esc, sizeof(esc), GeneralLogLines[readptr]);
            if (!first) json += ',';
            json += '"'; json += esc; json += '"';
            first = false;
        }
        readptr = (readptr + 1) % GEN_MAX_LINES;
    }
    json += "]}";
    server.send(200, "application/json", json);
}

// ---------------------------------------------------------------------------
// GET /api/clock
// ---------------------------------------------------------------------------
static void handleApiClockGet() {
    char serverBuf[68];
    jsonEsc(serverBuf, sizeof(serverBuf), ntpServer);
    char buf[160];
    snprintf(buf, sizeof(buf),
        "{\"ntp_mode\":%d,\"ntp_server\":\"%s\",\"tz_h\":%d}",
        (int)ntpMode, serverBuf, ntpTzOffsetH);
    server.send(200, "application/json", buf);
}

// ---------------------------------------------------------------------------
// POST /api/clock  – ntp_mode=&ntp_server=&tz_h=&manual_time=
// ---------------------------------------------------------------------------
static void handleApiClockSet() {
    if (server.hasArg("ntp_mode")) {
        ntpMode = (eNtpMode)constrain(server.arg("ntp_mode").toInt(), 0, 2);
    }
    if (server.hasArg("ntp_server")) {
        String s = server.arg("ntp_server");
        s.trim();
        if (s.length() > 0 && s.length() < 64) {
            strlcpy(ntpServer, s.c_str(), sizeof(ntpServer));
        }
    }
    if (server.hasArg("tz_h")) {
        ntpTzOffsetH = constrain(server.arg("tz_h").toInt(), -12, 14);
    }

    if (ntpMode != NTP_OFF) {
        configTime((long)ntpTzOffsetH * 3600L, 0, ntpServer);
    }

    // Manual time: only applied when NTP is off
    if (server.hasArg("manual_time") && ntpMode == NTP_OFF) {
        String ts = server.arg("manual_time");
        ts.trim();
        if (ts.length() >= 19) {  // "YYYY-MM-DD HH:MM:SS"
            struct tm t = {};
            if (sscanf(ts.c_str(), "%d-%d-%d %d:%d:%d",
                       &t.tm_year, &t.tm_mon, &t.tm_mday,
                       &t.tm_hour, &t.tm_min, &t.tm_sec) == 6) {
                t.tm_year -= 1900;
                t.tm_mon  -= 1;
                time_t epoch = mktime(&t);
                struct timeval tv = { epoch, 0 };
                settimeofday(&tv, nullptr);
            }
        }
    }

    configSave();
    sendOk();
}

// ---------------------------------------------------------------------------
// POST /api/mode  – mode=&level=&duration=
// ---------------------------------------------------------------------------
static void handleApiMode() {
    if (!server.hasArg("mode")) { sendErr("missing mode"); return; }

    int mode     = constrain(server.arg("mode").toInt(), 0, 5);
    int level    = constrain(server.arg("level").toInt(), 1, 3);
    int duration = constrain(server.arg("duration").toInt(), 0, 480);
    trigger_manual_cntr++;  // count manual mode changes via webserver

    // Target_OperationMode = (eOperationMode)mode;  >>> not used any more
    OperationMode = (eOperationMode)mode;
    level_charging = (mode == (int)battery_charging) ? level : 0;
    level_feeding  = (mode == (int)line_feeding)  ? level : 0;
    timer_to_standby = (long)duration * 60L;
    if (OperationMode == battery_charging) {
        ResetRelayProtectionTimer(); // Prevent rapid re-powering of PSU
    }
    sendOk();
}

// ---------------------------------------------------------------------------
// GET /api/timers
// ---------------------------------------------------------------------------
static void handleApiTimersGet() {
    String json = "{\"timers\":[";
    for (int i = 0; i < TIMER_EVENT_COUNT; i++) {
        const TimerEvent &t = timerEvents[i];
        char entry[88];
        snprintf(entry, sizeof(entry),
            "{\"hour\":%d,\"min\":%d,\"mode\":%d,\"level\":%d,"
            "\"duration_min\":%d,\"enabled\":%s}",
            t.hour, t.minute, t.mode, t.level, t.duration_min,
            t.enabled ? "true" : "false");
        if (i > 0) json += ',';
        json += entry;
    }
    json += "]}";
    server.send(200, "application/json", json);
}

// ---------------------------------------------------------------------------
// POST /api/timer  – idx=&hour=&min=&mode=&level=&duration=&enabled=
// ---------------------------------------------------------------------------
static void handleApiTimerSet() {
    if (!server.hasArg("idx")) { sendErr("missing idx"); return; }
    int idx = server.arg("idx").toInt();
    if (idx < 0 || idx >= TIMER_EVENT_COUNT) { sendErr("idx out of range"); return; }

    TimerEvent &t = timerEvents[idx];
    if (server.hasArg("hour"))     t.hour         = (uint8_t) constrain(server.arg("hour").toInt(),     0,  23);
    if (server.hasArg("min"))      t.minute       = (uint8_t) constrain(server.arg("min").toInt(),      0,  59);
    if (server.hasArg("mode"))     t.mode         = (uint8_t) constrain(server.arg("mode").toInt(),     0,   5);
    if (server.hasArg("level"))    t.level        = (uint8_t) constrain(server.arg("level").toInt(),    1,   3);
    if (server.hasArg("duration")) t.duration_min = (uint16_t)constrain(server.arg("duration").toInt(), 0, 480);
    if (server.hasArg("enabled"))  t.enabled      = (server.arg("enabled") == "1");

    configSave();
    sendOk();
}

// ---------------------------------------------------------------------------
// GET /api/dashboard
// ---------------------------------------------------------------------------
static void handleApiDashboardGet() {
    char hostBuf[24];
    jsonEsc(hostBuf, sizeof(hostBuf), deviceHostname);
    double battCapAh    = (double)battery_current_capacity / 1000.0 / 3600.0;
    double battCapMaxAh = (double)battery_current_capacity_max / 1000.0 / 3600.0;
    char buf[160];
    snprintf(buf, sizeof(buf),
        "{\"hostname\":\"%s\",\"batt_cap_ah\":%.3f,\"batt_cap_max_ah\":%.3f,\"soc_counted_pct\":%.3f}",
        hostBuf, battCapAh, battCapMaxAh, (double)SoC_Counted);
    server.send(200, "application/json", buf);
}

// ---------------------------------------------------------------------------
// POST /api/dashboard  – hostname=...
// ---------------------------------------------------------------------------
static void handleApiDashboardSet() {
    if (!server.hasArg("hostname")) { sendErr("missing hostname"); return; }
    String h = server.arg("hostname");
    h.trim();
    if (!setDeviceHostname(h.c_str())) {
        sendErr("invalid hostname (1-19 chars: a-z A-Z 0-9 -)");
        return;
    }
    configSave();
    sendOk();
}

// ---------------------------------------------------------------------------
// POST /api/battery/capacity  – value_ah=...
// Sets the current battery capacity (runtime only, not persisted).
// ---------------------------------------------------------------------------
static void handleApiBattCapacitySet() {
    if (!server.hasArg("value_ah")) { sendErr("missing value_ah"); return; }
    float ah = server.arg("value_ah").toFloat();
    if (ah < 0.0f || ah > 10000.0f) { sendErr("value out of range"); return; }
    battery_current_capacity = (long)(ah * 1000.0f * 3600.0f);
    if (battery_current_capacity > battery_current_capacity_max) {
        battery_current_capacity = battery_current_capacity_max;
    }
    sendOk();
}

// ---------------------------------------------------------------------------
// POST /api/battery/capacity_max  – value_ah=...
// Sets the maximum battery capacity and persists it to the config file.
// ---------------------------------------------------------------------------
static void handleApiBattCapacityMaxSet() {
    if (!server.hasArg("value_ah")) { sendErr("missing value_ah"); return; }
    float ah = server.arg("value_ah").toFloat();
    if (ah <= 0.0f || ah > 10000.0f) { sendErr("value out of range"); return; }
    battery_current_capacity_max = (long)(ah * 1000.0f * 3600.0f);
    if (battery_current_capacity > battery_current_capacity_max) {
        battery_current_capacity = battery_current_capacity_max;
    }
    configSave();
    sendOk();
}

// ---------------------------------------------------------------------------
// POST /api/battery/soc_counted  – value_pct=...
// Sets the counted SoC (runtime only, not persisted).
// ---------------------------------------------------------------------------
static void handleApiSocCountedSet() {
    if (!server.hasArg("value_pct")) { sendErr("missing value_pct"); return; }
    float pct = server.arg("value_pct").toFloat();
    if (pct < 0.0f || pct > 110.0f) { sendErr("value out of range"); return; }
    // SoC_Counted = pct; // the soc value is calculated only every second, based on the current capacity and max capacity
    battery_current_capacity = battery_current_capacity_max * (pct / 100.0f);
    sendOk();
}

// ---------------------------------------------------------------------------
// GET /api/config/export  →  raw config file, offered as a browser download
// ---------------------------------------------------------------------------
static void handleApiConfigExport() {
    String text = configExportText();
    if (text.length() == 0) { sendErr("export failed"); return; }
    server.sendHeader("Content-Disposition", "attachment; filename=\"glb-config.txt\"");
    server.send(200, "text/plain", text);
}

// ---------------------------------------------------------------------------
// POST /api/config/import  – raw config text file content as request body
// ---------------------------------------------------------------------------
static void handleApiConfigImport() {
    if (!server.hasArg("plain")) { sendErr("empty body"); return; }
    String body = server.arg("plain");
    if (body.length() == 0) { sendErr("empty body"); return; }
    if (body.length() > 4096) { sendErr("file too large"); return; }
    if (!configImportText(body)) { sendErr("import failed"); return; }
    sendOk();
}

// ---------------------------------------------------------------------------
// POST /api/reboot
// ---------------------------------------------------------------------------
static void handleApiReboot() {
    sendOk();
    delay(200);
    ESP.restart();
}

// ---------------------------------------------------------------------------
// Registration
// ---------------------------------------------------------------------------
void setUpWebServer() {
    server.on("/",                 HTTP_GET,  handleRoot);
    server.on("/api/status",       HTTP_GET,  handleApiStatus);
    server.on("/api/dashboard",    HTTP_GET,  handleApiDashboardGet);
    server.on("/api/dashboard",    HTTP_POST, handleApiDashboardSet);
    server.on("/api/battery/capacity",     HTTP_POST, handleApiBattCapacitySet);
    server.on("/api/battery/capacity_max", HTTP_POST, handleApiBattCapacityMaxSet);
    server.on("/api/battery/soc_counted",  HTTP_POST, handleApiSocCountedSet);
    server.on("/api/wifi",         HTTP_GET,  handleApiWifi);
    server.on("/api/wifi/reset",   HTTP_POST, handleApiWifiReset);
    server.on("/api/wifi/connect", HTTP_POST, handleApiWifiConnect);
    server.on("/api/logs/boot",    HTTP_GET,  handleApiLogsBoot);
    server.on("/api/logs/errors",  HTTP_GET,  handleApiLogsErrors);
    server.on("/api/logs/running", HTTP_GET,  handleApiLogsRunning);
    server.on("/api/clock",        HTTP_GET,  handleApiClockGet);
    server.on("/api/clock",        HTTP_POST, handleApiClockSet);
    server.on("/api/mode",         HTTP_POST, handleApiMode);
    server.on("/api/timers",       HTTP_GET,  handleApiTimersGet);
    server.on("/api/timer",        HTTP_POST, handleApiTimerSet);
    server.on("/api/config/export", HTTP_GET,  handleApiConfigExport);
    server.on("/api/config/import", HTTP_POST, handleApiConfigImport);
    server.on("/api/reboot",       HTTP_POST, handleApiReboot);
    server.begin();
}
