#include "wifi.h"
#include "logging.h"
#include "config.h"
#include <WiFiManager.h>

// ---------------------------------------------------------------------------
// Wi-Fi connection via WiFiManager (captive portal on first boot / unknown AP)
// ---------------------------------------------------------------------------
void connectWiFiWithManager() {
  WiFi.hostname(deviceHostname);
  WiFiManager wm;

  debugOutput("Starting WiFiManager...", 4, true);

  // autoConnect: tries saved credentials first; opens captive portal AP if they fail
  // if (!wm.autoConnect("GLBattery")) {  <<<< use this to remove initial password
  if (!wm.autoConnect("GLBattery", "CHANGE_ME_PORTAL_PASSWORD")) {
    debugOutput("WiFiManager portal timed out. Rebooting...", 3, true);
    delay(1000);
    ESP.restart();
  }

  String ipaddr = "Connected to WLAN. IP = " + WiFi.localIP().toString();
  debugOutput(ipaddr, 4, true);
}

// ---------------------------------------------------------------------------
// Clears saved credentials and restarts so the captive portal opens again
// ---------------------------------------------------------------------------
void resetWifiAndRestart() {
  WiFiManager wm;
  wm.resetSettings();
  debugOutput("Wi-Fi settings reset. Rebooting...", 3, true);
  delay(1000);
  ESP.restart();
}
