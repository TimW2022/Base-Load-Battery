---

## Hardware Reality: ESP8266 (ESP-12E)

This is the tightest constraint. After the WiFi stack, you typically have **~40–50 KB free heap**. The current approach of concatenating `String` objects on every request is already eating into that. A redesigned multi-tab page needs a smarter architecture.

---

## Feasibility Tab by Tab

| Requirement | Feasible? | Notes |
|---|---|---|
| **Header: uptime** | Yes | `millis()` |
| **Header: date/time** | Yes | NTP already set up |
| **Header: RAM usage** | Yes | `ESP.getFreeHeap()` |
| **Header: CPU usage** | No | ESP8266 has no CPU load metric; homebrew one used |
| **Header: mode status** | Yes | `OperationMode` / `OpModeName[]` already public |
| **Header: battery status** | Yes | `BatteryStatus` / `BattStatName[]` already public |
| **Header: voltage / SoC** | Yes | `meanvoltage`, `SoC` already public |
| **Header: tabs + reboot** | Yes | Pure HTML/CSS tabs; reboot already handled |
| **WLAN tab** | Yes | `WiFiManager` already handles the hard part |
| **Boot-Log** | Partial | Ring buffer is only 8×64 chars currently; can expand if heap allows |
| **Error-Log** | Yes | Add a second small ring buffer, filter on log level |
| **Clock / NTP settings** | Yes | `configTime()` is already there; needs persistence (LittleFS) |
| **Manual Status Set** | Yes | Already fully implemented in `/manualcontrols` |
| **Timer Events** | Yes | Needs a new data structure (array of `{time, action, enabled}`) |
| **Rules** | Yes | Empty placeholder tab costs nothing |

---

## Recommended Architecture: JSON API + Static SPA

The key design decision is to **not build HTML on the ESP**. Instead:

```
Browser                          ESP8266
  │  GET /                         │
  │◄────── index.html (once) ──────│  served from PROGMEM or LittleFS
  │                                 │
  │  GET /api/status  (every 2s)   │
  │◄────── small JSON ─────────────│  ~200 bytes, heap-safe
  │                                 │
  │  POST /api/mode                │
  │─────── {mode, level, min} ────►│  write to global vars
```

**Why this is better than the HTML-on-ESP approach:**

- The browser renders HTML — the ESP only sends tiny JSON blobs
- A single `GET /` serves the whole page from flash (`PROGMEM`/LittleFS), not from heap
- No `String` concatenation on every request
- The tab UI is pure client-side CSS/JS — zero server cost to switch tabs

---

## API Endpoints to Add

```
GET  /api/status        → uptime, time, heap, mode, battery status, voltage, SoC
GET  /api/logs/boot     → boot ring-buffer (JSON array)
GET  /api/logs/errors   → error ring-buffer (JSON array)
GET  /api/timers        → list of timer events
POST /api/mode          → {mode, level, duration_min}
POST /api/timer         → create/update a timer event
POST /api/wifi/reset    → trigger WiFiManager reset
POST /api/clock         → {ntp_mode, manual_time}
POST /api/reboot        → reboot
```

Each response is a small JSON object, well within heap limits.

---

## RAM Budget Guidance

- **`/api/status` response**: ~200 bytes — safe
- **Static HTML page** in `PROGMEM`: stored in flash, costs 0 heap at rest
- **Boot log buffer**: current 8×64 = 512 bytes; could go to 20×80 = 1600 bytes and still be fine
- **Error log buffer**: 10×80 = 800 bytes — fine
- **Timer events** (say 16 entries): ~64 bytes each = 1 KB — fine
- **Avoid**: `AsyncWebServer` + WebSockets — the async libs consume significantly more heap on 8266

---

## Practical Recommendation

1. **HTML/CSS/JS**: Write as a single minified file stored in `PROGMEM` (a `const char[]` in flash). For development comfort, keep the source in a `data/` folder and have a build step to embed it.
2. **Data flow**: All live data goes through `/api/status` polled every 2 s. Actions go through small `POST` endpoints.
3. **Log separation**: Add a second ring buffer in logging.h filtered to level ≥ critical (e.g., level ≥ 3) for the error log tab.
4. **Timer events**: Add a simple `struct TimerEvent { uint8_t hour, min; uint8_t action; bool enabled; }` array in controller.h, persisted to LittleFS as JSON.
5. **LittleFS**: Already available on ESP8266 Arduino framework — useful for persisting clock settings and timer events across reboots.

The design is completely achievable on the ESP-12E with careful RAM discipline. The biggest win is moving from server-rendered HTML strings to a static SPA + JSON API pattern.
