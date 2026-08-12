#pragma once

#include <Arduino.h>
#include <ESP8266WebServer.h>

extern ESP8266WebServer server;

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

// Register all routes and start the server.
void setUpWebServer();

// Must be called regularly in loop() to dispatch HTTP requests.
// (Thin wrapper kept here so main.cpp doesn't need to include WebServer.)
inline void webServerHandle() { server.handleClient(); }
