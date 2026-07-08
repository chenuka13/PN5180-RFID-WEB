#include <WiFi.h>
#include <WebSocketsServer.h>
#include <SPI.h>
#include <PN5180.h>
#include <PN5180ISO14443.h>
#include <esp_task_wdt.h>

// ---- Wi-Fi Configuration ----
const char* ssid = "YOUR_WIFI_SSID";
const char* password = "YOUR_WIFI_PASSWORD";

// ---- WebSocket Server on port 81 ----
WebSocketsServer webSocket = WebSocketsServer(81);

// ---- SPI / pin definitions for ESP32-S3 Freenove ----
#define SPI_SCK     6
#define SPI_MISO    8
#define SPI_MOSI    7
#define PN5180_NSS   9
#define PN5180_BUSY  5
#define PN5180_RST   4

// ---- Watchdog config ----
#define WDT_TIMEOUT_S   3     // seconds before watchdog forces a reset
#define MAX_FAILED_READS 10   // consecutive "no tag" reads before a full hardware purge

PN5180ISO14443 nfc(PN5180_NSS, PN5180_BUSY, PN5180_RST);

uint32_t failedReadStreak = 0;

// Helper function to broadcast state to all connected WebSocket clients
void broadcastState(const char* status, const char* uid = "") {
  String json = "{\"status\":\"" + String(status) + "\"";
  if (strlen(uid) > 0) {
    json += ",\"uid\":\"" + String(uid) + "\"";
  }
  json += "}";
  webSocket.broadcastTXT(json);
}

// WebSocket event handler
void webSocketEvent(uint8_t num, WStype_t type, uint8_t * payload, size_t length) {
  switch(type) {
    case WStype_DISCONNECTED:
      Serial.printf("[%u] Disconnected!\n", num);
      break;
    case WStype_CONNECTED: {
      IPAddress ip = webSocket.remoteIP(num);
      Serial.printf("[%u] Connected from %d.%d.%d.%d url: %s\n", num, ip[0], ip[1], ip[2], ip[3], payload);
      // Send current state upon connection
      broadcastState("idle");
      break;
    }
  }
}

// Full hardware + SPI purge - use only for real recovery
void initSystem() {
  Serial.println("[initSystem] Full hardware/SPI purge starting...");
  broadcastState("processing"); // Notify web app of processing/mitigation state

  // 1.Physical hardware reset
  digitalWrite(PN5180_RST, LOW);
  delay(100);
  digitalWrite(PN5180_RST, HIGH);
  delay(100);

  // 2.Tear down and rebuild the SPI bus
  SPI.end();
  delay(50);
  SPI.begin(SPI_SCK, SPI_MISO, SPI_MOSI, PN5180_NSS);
  delay(50);

  // 3.Reinitialize firmware configuration
  nfc.begin();
  nfc.reset();
  nfc.setupRF();

  failedReadStreak = 0;
  Serial.println("[initSystem] Purge complete.");
  
  // Return to idle state on web UI after mitigation
  broadcastState("idle");
}

// Lightweight reset used after a normal successful read.
void softReset() {
  nfc.reset();
  nfc.setupRF();
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("GOWERFID (ISO14443A) Scanner Init...");
  pinMode(PN5180_RST, OUTPUT);

  // Connect to Wi-Fi
  Serial.print("Connecting to Wi-Fi...");
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected.");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());

  // Start WebSocket Server
  webSocket.begin();
  webSocket.onEvent(webSocketEvent);
  Serial.println("WebSocket server started on port 81");

  // Configure the ESP32 task watchdog
  esp_task_wdt_deinit();               // clear any prior config, avoids re-init errors
  esp_task_wdt_config_t wdt_config = {
    .timeout_ms = WDT_TIMEOUT_S * 1000,
    .idle_core_mask = 0,
    .trigger_panic = true
  };
  esp_task_wdt_init(&wdt_config);
  esp_task_wdt_add(NULL);              // watch the current (loop) task

  // Run the full initialization sequence once at boot
  initSystem();
  Serial.println("System Ready. Place your GOWERFID tag near the reader.");
}

void loop() {
  webSocket.loop();      // Handle WebSocket client connections and messages
  esp_task_wdt_reset();  // feed the watchdog every iteration

  uint8_t uid[8] = {0};
  uint8_t uidLength = nfc.readCardSerial(uid);

  esp_task_wdt_reset();  // feed again immediately after the (potentially slow) call

  if (uidLength > 0) {
    failedReadStreak = 0;

    // Format UID as string for WebSocket
    char uidStr[32] = "";
    char temp[4];
    for (uint8_t i = 0; i < uidLength; i++) {
      sprintf(temp, "%02X ", uid[i]);
      strcat(uidStr, temp);
    }
    
    Serial.print("GOWERFID Tag Detected! UID: ");
    Serial.println(uidStr);

    // Notify Web App
    broadcastState("detected", uidStr);

    Serial.println("Resetting reader state (soft)...");
    softReset();

    delay(2000); // time to move the card away
    
    // Return to idle state
    broadcastState("idle");
  }
  else {
    failedReadStreak++;
    
    // Optional: avoid spamming serial for every failed read to keep logs clean
    if (failedReadStreak == 1 || failedReadStreak >= MAX_FAILED_READS) {
       Serial.println("No ISO14443A tag detected.");
    }

    if (failedReadStreak >= MAX_FAILED_READS) {
      Serial.println("Failure streak threshold reached - running full purge.");
      initSystem(); // this handles broadcasting 'processing' and then 'idle'
    }
    delay(250);
  }

  esp_task_wdt_reset();
}
