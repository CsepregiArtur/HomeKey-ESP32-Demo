// Wemos D1 mini (ESP8266) + relay shield access point for the HomeKey demo.
//
// This board hosts an isolated Wi-Fi network that the HomeKey device joins. When the
// HomeKey device unlocks (an accepted card tap, or any other unlock source), its
// firmware sends GET /unlock to this board and the relay is pulsed for RELAY_PULSE_MS.
//
// The access point is always on 192.168.4.1/24, which is also the address the HomeKey
// firmware targets by default (PROP_RELAY_URL in main/include/defaults.h). Keep them in
// sync if you change AP_IP.
//
// Board: "Wemos D1 mini" (esp8266:esp8266:d1_mini)
// Wiring: stack the relay shield on the D1 mini. The stock shield drives D1 (GPIO5).
//         A relay module wired by hand uses the same pin unless RELAY_PIN is changed.
//
// Endpoints:
//   GET  /            small page with a manual "OPEN" button
//   GET  /unlock      pulse the relay (optional ?ms=200..10000)
//   POST /unlock      same, safe for the HomeKey firmware to call
//   GET  /status      JSON: relay state, trigger count, station count, uptime
//   GET  /off         force the relay off
//
// Serial is 115200 baud, so `arduino-cli monitor -p <port>` or
// `pio device monitor` shows every trigger while the board is on the MacBook.

#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>

// ---------------------------------------------------------------------------
// Configuration
// ---------------------------------------------------------------------------

// WPA2 password: at least 8 characters. Update the HomeKey device's Wi-Fi settings
// (Setup AP -> captive portal -> Wi-Fi) to match these values.
static const char *AP_SSID = "HomeKey-Demo";
static const char *AP_PASSWORD = "homekey123";

// Wemos D1 mini relay shield: relay IN is D1 (GPIO5).
static const uint8_t RELAY_PIN = D1;
// Most relay modules energise the coil when IN is LOW. Set to false for active-high.
static const bool RELAY_ACTIVE_LOW = true;

// How long the relay stays energised for one unlock.
static const uint32_t RELAY_PULSE_MS = 2000;
// Longest ?ms= override accepted over HTTP.
static const uint32_t RELAY_MAX_PULSE_MS = 10000;

// Optional shared token. When non-empty the sketch requires an X-Relay-Token header
// (or ?token=) that matches it. Mirror the same value in PROP_RELAY_TOKEN on the
// HomeKey side. Leave empty to accept any request on the isolated AP.
static const char *RELAY_TOKEN = "";

// ---------------------------------------------------------------------------

ESP8266WebServer server(80);

bool relayOn = false;
uint32_t relayOffAt = 0;
uint32_t triggerCount = 0;

static void relayWrite(bool on) {
  if (RELAY_ACTIVE_LOW) {
    digitalWrite(RELAY_PIN, on ? LOW : HIGH);
  } else {
    digitalWrite(RELAY_PIN, on ? HIGH : LOW);
  }
}

static void pumpRelay() {
  // Non-blocking pulse: the HTTP server must stay responsive while the relay is on.
  if (relayOn && static_cast<int32_t>(millis() - relayOffAt) >= 0) {
    relayWrite(false);
    relayOn = false;
    Serial.println("[relay] OFF");
  }
}

static void startPulse(uint32_t ms) {
  relayWrite(true);
  relayOn = true;
  relayOffAt = millis() + ms;
  triggerCount++;
  Serial.printf("[relay] ON for %lu ms (trigger #%lu)\n",
                static_cast<unsigned long>(ms),
                static_cast<unsigned long>(triggerCount));
}

static bool tokenOk() {
  if (RELAY_TOKEN[0] == '\0') {
    return true;
  }
  if (server.hasHeader("X-Relay-Token") &&
      server.header("X-Relay-Token") == RELAY_TOKEN) {
    return true;
  }
  return server.hasArg("token") && server.arg("token") == RELAY_TOKEN;
}

static void sendJson(int status, const String &body) {
  server.send(status, "application/json", body);
}

static void handleUnlock() {
  if (!tokenOk()) {
    sendJson(403, F("{\"ok\":false,\"error\":\"bad token\"}"));
    return;
  }
  uint32_t ms = RELAY_PULSE_MS;
  if (server.hasArg("ms")) {
    long requested = server.arg("ms").toInt();
    if (requested > 0 && requested <= static_cast<long>(RELAY_MAX_PULSE_MS)) {
      ms = static_cast<uint32_t>(requested);
    }
  }
  startPulse(ms);
  char body[96];
  snprintf(body, sizeof(body), "{\"ok\":true,\"relay\":\"on\",\"ms\":%lu}",
           static_cast<unsigned long>(ms));
  sendJson(200, body);
}

static void handleOff() {
  if (!tokenOk()) {
    sendJson(403, F("{\"ok\":false,\"error\":\"bad token\"}"));
    return;
  }
  relayWrite(false);
  relayOn = false;
  Serial.println("[relay] forced OFF");
  sendJson(200, F("{\"ok\":true,\"relay\":\"off\"}"));
}

static void handleStatus() {
  char body[256];
  snprintf(body, sizeof(body),
           "{\"ok\":true,\"relay\":\"%s\",\"trigger_count\":%lu,"
           "\"uptime_ms\":%lu,\"stations\":%u,\"ssid\":\"%s\",\"ip\":\"%s\"}",
           relayOn ? "on" : "off",
           static_cast<unsigned long>(triggerCount),
           static_cast<unsigned long>(millis()),
           static_cast<unsigned>(WiFi.softAPgetStationNum()),
           AP_SSID,
           WiFi.softAPIP().toString().c_str());
  sendJson(200, body);
}

static void handleRoot() {
  // Deliberately tiny: this page is a manual test tool, not the product UI.
  String html = F(
      "<!doctype html><html><head><meta charset=utf-8>"
      "<meta name=viewport content='width=device-width,initial-scale=1'>"
      "<title>HomeKey relay</title>"
      "<style>body{font-family:system-ui,sans-serif;text-align:center;margin:3rem}"
      "button{font-size:2rem;padding:1rem 3rem;border-radius:1rem;border:0;"
      "background:#2563eb;color:#fff;cursor:pointer}"
      "p{color:#555}</style></head><body>"
      "<h1>HomeKey relay</h1>"
      "<p>Press the button to pulse the relay manually.</p>"
      "<form action=/unlock method=post><button type=submit>OPEN</button></form>"
      "<p id=s>loading...</p>"
      "<script>setInterval(async()=>{const r=await fetch('/status');"
      "document.getElementById('s').textContent=await r.text()},1000)</script>"
      "</body></html>");
  server.send(200, "text/html", html);
}

static void handleNotFound() {
  sendJson(404, F("{\"ok\":false,\"error\":\"not found\"}"));
}

void setup() {
  Serial.begin(115200);
  delay(200);

  pinMode(RELAY_PIN, OUTPUT);
  relayWrite(false);

  // Don't write AP settings to flash on every boot; the config is fixed in this sketch.
  WiFi.persistent(false);
  WiFi.mode(WIFI_AP);

  // Pin the subnet so the address the HomeKey firmware calls never changes.
  IPAddress gateway(192, 168, 4, 1);
  IPAddress subnet(255, 255, 255, 0);
  WiFi.softAPConfig(gateway, gateway, subnet);

  const bool apOk = WiFi.softAP(AP_SSID, AP_PASSWORD, 1, false, 4);

  Serial.println();
  Serial.println("=== HomeKey relay access point ===");
  Serial.printf("AP:        %s\n", apOk ? "up" : "FAILED TO START");
  Serial.printf("SSID:      %s\n", AP_SSID);
  Serial.printf("IP:        %s\n", WiFi.softAPIP().toString().c_str());
  Serial.printf("Relay pin: D1 (GPIO%u), active-%s\n", RELAY_PIN,
                RELAY_ACTIVE_LOW ? "low" : "high");
  Serial.printf("Pulse:     %lu ms\n", static_cast<unsigned long>(RELAY_PULSE_MS));
  Serial.printf("Trigger:   http://%s/unlock\n", WiFi.softAPIP().toString().c_str());

  server.on("/", HTTP_GET, handleRoot);
  server.on("/unlock", HTTP_GET, handleUnlock);
  server.on("/unlock", HTTP_POST, handleUnlock);
  server.on("/trigger", HTTP_GET, handleUnlock); // alias for convenience
  server.on("/trigger", HTTP_POST, handleUnlock);
  server.on("/status", HTTP_GET, handleStatus);
  server.on("/off", HTTP_GET, handleOff);
  server.onNotFound(handleNotFound);
  server.begin();
  Serial.println("HTTP server started on port 80.");
}

void loop() {
  server.handleClient();
  pumpRelay();

  static uint32_t lastReport = 0;
  if (millis() - lastReport >= 10000) {
    lastReport = millis();
    Serial.printf("[status] stations=%u relay=%s triggers=%lu heap=%u\n",
                  static_cast<unsigned>(WiFi.softAPgetStationNum()),
                  relayOn ? "on" : "off",
                  static_cast<unsigned long>(triggerCount),
                  static_cast<unsigned>(ESP.getFreeHeap()));
  }
}
