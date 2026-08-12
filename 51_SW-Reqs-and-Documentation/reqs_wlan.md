# WLAN Feature

The system needs its WLAN for connectivity for following purposes

1) User essential setup and tuning of the system
2) UDP debug system
3) Getting live data for improved data driven operation

## Realization

The most popular and polished solution for ESP8266 is the WiFiManager library. It replaces your manual EEPROM + AP code and gives you a captive portal — when the device starts in AP mode, any phone that connects to it gets a browser popup automatically (no need to type the IP), showing a list of scanned networks to pick from.

How it works:

On first boot (or after credentials fail), ESP starts the AP
Phone connects → OS auto-opens the config page (captive portal magic)
User picks SSID from a list, enters password → saved to flash
ESP connects and never needs AP mode again unless credentials change

Add to platformio.ini
lib_deps =
    tzapu/WiFiManager @ ^0.16.0

Then your entire WiFi setup in main.cpp collapses to ~5 lines:

#include <WiFiManager.h>

// in setup():
WiFiManager wm;
wm.setHostname("ESP12-GLBatt-Controller");
if (!wm.autoConnect("GLBattery", "CHANGE_ME_PORTAL_PASSWORD")) {
    ESP.restart();  // restart and retry if portal timed out
}
// if we get here, WiFi is connected


To re-enter credentials later, you can add a "reset WiFi" button or call wm.resetSettings() on a long-press — then it opens the portal again on next boot. (not implemented)


WiFiManager runs a DNS server on the ESP that answers every DNS query with the ESP's own IP (192.168.4.1). So no matter what URL your phone tries, it resolves to the ESP. The OS gets an unexpected response → detects captive portal → automatically pops up a browser pointed at the ESP's config page.

Flow in sequence:

Phone                          ESP (WiFiManager)
  |-- DNS: connectivitycheck? -->|
  |<-- 192.168.4.1 (lies!) -----|
  |-- HTTP GET / ------------->  |
  |<-- WiFiManager config page - |
  |   [popup appears on phone]   |
  |-- POST ssid+password ------> |
  |<-- OK, rebooting... ---------|
                                 ESP saves creds, reboots, connects to home WiFi

                                 
The key trick is the lying DNS server — it intercepts all lookups and returns itself, so the OS's probe fails in the "right way" and triggers the popup without you having to manually type 192.168.4.1.

If the popup doesn't appear automatically, you can always open any browser on the phone (while connected to "GLBattery") and navigate to any http:// URL — it will redirect to the config page.


WiFiManager doesn't use EEPROM — it calls the ESP8266 SDK's built-in wifi_station_set_config(), which saves the SSID and password to a dedicated flash sector managed by the SDK (around address 0x79000 on a 512KB flash, or 0x3FE000 on 4MB). This is completely separate from your EEPROM area.

The WiFi stack restores them automatically on every boot, which is why autoConnect() can try them before opening the portal.

wm.resetSettings() clears them by calling WiFi.disconnect(true) — the true flag erases the stored credentials from that flash sector.
