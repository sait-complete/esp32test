#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>

namespace {

constexpr char WIFI_SSID[] = "YOUR_WIFI_SSID";
constexpr char WIFI_PASSWORD[] = "YOUR_WIFI_PASSWORD";
constexpr uint16_t HTTP_PORT = 80;
constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 20000;
constexpr uint32_t WIFI_RETRY_DELAY_MS = 5000;
constexpr uint32_t TASK_STACK_SIZE = 4096;
constexpr int LED_PIN = 2;

WebServer server(HTTP_PORT);
bool ledState = false;

String uptimeSeconds() {
  return String(millis() / 1000UL);
}

void setLed(bool enabled) {
  ledState = enabled;
  digitalWrite(LED_PIN, ledState ? HIGH : LOW);
}

String jsonStatus() {
  String body;
  body.reserve(192);
  body += "{";
  body += "\"ip\":\"";
  body += WiFi.localIP().toString();
  body += "\",\"rssi\":";
  body += String(WiFi.RSSI());
  body += ",\"uptime_seconds\":";
  body += uptimeSeconds();
  body += ",\"led\":";
  body += ledState ? "true" : "false";
  body += "}";
  return body;
}

void handleIndex() {
  static const char html[] PROGMEM = R"HTML(
<!DOCTYPE html>
<html>
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>ESP32 Control</title>
  <style>
    body { font-family: sans-serif; margin: 2rem; background: #f3f4f6; color: #111827; }
    main { max-width: 32rem; margin: 0 auto; padding: 1.5rem; background: #ffffff; border-radius: 1rem; box-shadow: 0 10px 30px rgba(0,0,0,0.08); }
    h1 { margin-top: 0; }
    .row { display: flex; gap: 0.75rem; margin-top: 1rem; }
    button { border: 0; border-radius: 0.75rem; padding: 0.8rem 1rem; cursor: pointer; font-size: 1rem; }
    .on { background: #16a34a; color: white; }
    .off { background: #dc2626; color: white; }
    pre { background: #111827; color: #e5e7eb; padding: 1rem; border-radius: 0.75rem; overflow: auto; }
  </style>
</head>
<body>
  <main>
    <h1>ESP32 Web Server</h1>
    <p>Control the onboard LED and view live device status.</p>
    <div class="row">
      <button class="on" onclick="toggleLed('on')">LED On</button>
      <button class="off" onclick="toggleLed('off')">LED Off</button>
    </div>
    <h2>Status</h2>
    <pre id="status">Loading...</pre>
  </main>
  <script>
    async function refreshStatus() {
      const response = await fetch('/api/status');
      const data = await response.json();
      document.getElementById('status').textContent = JSON.stringify(data, null, 2);
    }

    async function toggleLed(state) {
      await fetch('/led/' + state, { method: 'POST' });
      refreshStatus();
    }

    refreshStatus();
    setInterval(refreshStatus, 2000);
  </script>
</body>
</html>
)HTML";

  server.send_P(200, "text/html", html);
}

void handleRoot() {
  String body;
  body.reserve(160);
  body += "ESP32 web server is running.\n";
  body += "IP: ";
  body += WiFi.localIP().toString();
  body += "\nUptime (ms): ";
  body += String(millis());

  server.send(200, "text/plain", body);
}

void handleStatus() {
  server.send(200, "application/json", jsonStatus());
}

void handleLedOn() {
  setLed(true);
  server.send(200, "application/json", jsonStatus());
}

void handleLedOff() {
  setLed(false);
  server.send(200, "application/json", jsonStatus());
}

void handleNotFound() {
  server.send(404, "text/plain", "Not found");
}

bool connectToWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  const uint32_t startMs = millis();
  while (WiFi.status() != WL_CONNECTED &&
         millis() - startMs < WIFI_CONNECT_TIMEOUT_MS) {
    delay(500);
    Serial.print('.');
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println();
    Serial.print("WiFi connected, IP: ");
    Serial.println(WiFi.localIP());
    return true;
  }

  Serial.println();
  Serial.println("WiFi connect timeout");
  WiFi.disconnect(true, true);
  return false;
}

void webServerTask(void* parameter) {
  (void)parameter;

  server.on("/", HTTP_GET, handleIndex);
  server.on("/text", HTTP_GET, handleRoot);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/led/on", HTTP_POST, handleLedOn);
  server.on("/led/off", HTTP_POST, handleLedOff);
  server.onNotFound(handleNotFound);
  server.begin();

  Serial.print("HTTP server started on port ");
  Serial.println(HTTP_PORT);

  for (;;) {
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("WiFi lost, reconnecting...");
      server.stop();

      while (!connectToWifi()) {
        vTaskDelay(pdMS_TO_TICKS(WIFI_RETRY_DELAY_MS));
      }

      server.begin();
      Serial.println("HTTP server restarted");
    }

    server.handleClient();
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(1000);
  pinMode(LED_PIN, OUTPUT);
  setLed(false);

  Serial.println();
  Serial.println("Booting ESP32 web server...");

  while (!connectToWifi()) {
    Serial.println("Retrying WiFi...");
    delay(WIFI_RETRY_DELAY_MS);
  }

  xTaskCreatePinnedToCore(
      webServerTask,
      "WebServerTask",
      TASK_STACK_SIZE,
      nullptr,
      1,
      nullptr,
      1);
}

void loop() {
  vTaskDelay(pdMS_TO_TICKS(1000));
}
