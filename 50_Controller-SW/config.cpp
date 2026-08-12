#include "config.h"
#include "logging.h"
#include "battery.h"
#include <LittleFS.h>

// ---------------------------------------------------------------------------
// Globals with safe defaults
// ---------------------------------------------------------------------------
eNtpMode   ntpMode       = NTP_ALWAYS;
char       ntpServer[64] = "pool.ntp.org";
int        ntpTzOffsetH  = 1;
TimerEvent timerEvents[TIMER_EVENT_COUNT] = {};  // zero-initialised → all disabled
char       deviceHostname[20] = "GLB-2026";

static const char CONFIG_PATH[] = "/config.txt";
static bool fsReady = false;

// ---------------------------------------------------------------------------
// Hostname validation – letters, digits, hyphen only; 1-19 chars.
// ---------------------------------------------------------------------------
static bool isValidHostnameChar(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '-';
}

bool setDeviceHostname(const char* newName) {
    if (!newName) return false;
    size_t len = strlen(newName);
    if (len == 0 || len > 19) return false;
    for (size_t i = 0; i < len; i++) {
        if (!isValidHostnameChar(newName[i])) return false;
    }
    strlcpy(deviceHostname, newName, sizeof(deviceHostname));
    return true;
}

// ---------------------------------------------------------------------------
// Writer – simple key=value text file
// ---------------------------------------------------------------------------
static void writeConfig(File &f) {
    char line[96];
    snprintf(line, sizeof(line), "ntp_mode=%d\n", (int)ntpMode);     f.print(line);
    snprintf(line, sizeof(line), "ntp_server=%s\n", ntpServer);       f.print(line);
    snprintf(line, sizeof(line), "ntp_tz=%d\n", ntpTzOffsetH);        f.print(line);
    snprintf(line, sizeof(line), "hostname=%s\n", deviceHostname);    f.print(line);
    snprintf(line, sizeof(line), "batt_cap_max=%ld\n", battery_current_capacity_max); f.print(line);
    for (int i = 0; i < TIMER_EVENT_COUNT; i++) {
        const TimerEvent &t = timerEvents[i];
        snprintf(line, sizeof(line), "timer_%d=%d:%d:%d:%d:%d:%d\n",
                 i, t.hour, t.minute, t.mode, t.level,
                 (int)t.duration_min, t.enabled ? 1 : 0);
        f.print(line);
    }
}

// ---------------------------------------------------------------------------
// Parser – one line at a time
// ---------------------------------------------------------------------------
static void parseLine(char *line) {
    char *eq = strchr(line, '=');
    if (!eq) return;
    *eq = '\0';
    const char *key = line;
    const char *val = eq + 1;

    if (strcmp(key, "ntp_mode") == 0) {
        ntpMode = (eNtpMode)constrain(atoi(val), 0, 2);
    } else if (strcmp(key, "ntp_server") == 0) {
        strlcpy(ntpServer, val, sizeof(ntpServer));
    } else if (strcmp(key, "ntp_tz") == 0) {
        ntpTzOffsetH = constrain(atoi(val), -12, 14);
    } else if (strcmp(key, "hostname") == 0) {
        setDeviceHostname(val);  // keeps default if the stored value is invalid
    } else if (strcmp(key, "batt_cap_max") == 0) {
        long v = atol(val);
        if (v > 0) battery_current_capacity_max = v;
    } else if (strncmp(key, "timer_", 6) == 0) {
        int idx = atoi(key + 6);
        if (idx < 0 || idx >= TIMER_EVENT_COUNT) return;
        TimerEvent &t = timerEvents[idx];
        int h = 0, m = 0, mo = 0, lv = 1, dur = 0, en = 0;
        if (sscanf(val, "%d:%d:%d:%d:%d:%d", &h, &m, &mo, &lv, &dur, &en) == 6) {
            t.hour         = (uint8_t)constrain(h,   0,  23);
            t.minute       = (uint8_t)constrain(m,   0,  59);
            t.mode         = (uint8_t)constrain(mo,  0,   5);
            t.level        = (uint8_t)constrain(lv,  1,   3);
            t.duration_min = (uint16_t)constrain(dur, 0, 480);
            t.enabled      = (en != 0);
        }
    }
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------
void configInit() {
    if (!LittleFS.begin()) {
        LittleFS.format();
        if (!LittleFS.begin()) {
            debugOutput("LittleFS init failed – using defaults", 2);
            return;
        }
    }
    fsReady = true;

    if (!LittleFS.exists(CONFIG_PATH)) {
        debugOutput("No config file – using defaults", 4);
        return;
    }
    File f = LittleFS.open(CONFIG_PATH, "r");
    if (!f) {
        debugOutput("Config open failed", 3);
        return;
    }
    char line[96];
    int pos = 0;
    while (f.available()) {
        char c = (char)f.read();
        if (c == '\n' || c == '\r') {
            if (pos > 0) { line[pos] = '\0'; parseLine(line); pos = 0; }
        } else if (pos < (int)sizeof(line) - 1) {
            line[pos++] = c;
        }
    }
    if (pos > 0) { line[pos] = '\0'; parseLine(line); }
    f.close();
    debugOutput("Config loaded from LittleFS", 4);
}

void configSave() {
    if (!fsReady) return;
    File f = LittleFS.open(CONFIG_PATH, "w");
    if (!f) { debugOutput("Config save failed", 3); return; }
    writeConfig(f);
    f.close();
    debugOutput("Config saved", 5);
}

String configExportText() {
    configSave();  // ensure the file on disk matches current RAM state
    if (!fsReady || !LittleFS.exists(CONFIG_PATH)) return String();
    File f = LittleFS.open(CONFIG_PATH, "r");
    if (!f) return String();
    String out;
    out.reserve(f.size() + 1);
    while (f.available()) out += (char)f.read();
    f.close();
    return out;
}

bool configImportText(const String &text) {
    if (!fsReady) return false;
    File f = LittleFS.open(CONFIG_PATH, "w");
    if (!f) { debugOutput("Config import failed", 3); return false; }
    f.print(text);
    f.close();
    configInit();  // reload every setting from the freshly written file
    debugOutput("Config imported", 4);
    return true;
}
