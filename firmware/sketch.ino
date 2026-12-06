
/*
 * SenseCloud S26
 * ESP32-S3 + DHT22 -> Azure IoT Hub
 * MQTT over TLS, port 8883
 * SAS token generated automatically
 *
 * Scenario Card S26:
 * Device ID: s26-2026512845
 * Scenario:  S26
 * Interval:  40 seconds
 *
 * Libraries:
 *   PubSubClient
 *   DHT sensor library
 *   Adafruit Unified Sensor
 */

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <DHT.h>
#include <time.h>
#include <ctype.h>
#include <string.h>

#include "mbedtls/md.h"
#include "mbedtls/base64.h"

// --------------------------------------------------
// 1. Wi-Fi
// --------------------------------------------------

const char* WIFI_SSID     = "Wokwi-GUEST";
const char* WIFI_PASSWORD = "";

// --------------------------------------------------
// 2. Azure IoT Hub
// --------------------------------------------------

// Verify this hostname in Azure IoT Hub > Overview
const char* IOT_HUB_HOST =
  "shafayetiot.azure-devices.net";

// Scenario Card S26
const char* DEVICE_ID =
  "s26-2026512845";

const char* SCENARIO =
  "S26";

// IMPORTANT:
// Regenerate the exposed key in Azure Portal.
// Paste the NEW device primary key here.
const char* DEVICE_KEY =
  "T6KGRbEhmZU0LCcC1umsrbstTfAA5aggWvlcl3Ola0U=";

// --------------------------------------------------
// 3. Sensor and timing
// --------------------------------------------------

#define DHTPIN  21
#define DHTTYPE DHT22

DHT dht(DHTPIN, DHTTYPE);

// Scenario Card S26: 40 seconds
const unsigned long SEND_INTERVAL_MS = 40000;

// SAS token expires after 1 hour
const unsigned long SAS_TTL_SECONDS = 3600;

// --------------------------------------------------
// 4. DigiCert Global Root G2 certificate
// Use the original certificate from your code.
// --------------------------------------------------

static const char ROOT_CA[] PROGMEM = R"EOF(
-----BEGIN CERTIFICATE-----
MIIDjjCCAnagAwIBAgIQAzrx5qcRqaC7KGSxHQn65TANBgkqhkiG9w0BAQsFADBh
MQswCQYDVQQGEwJVUzEVMBMGA1UEChMMRGlnaUNlcnQgSW5jMRkwFwYDVQQLExB3
d3cuZGlnaWNlcnQuY29tMSAwHgYDVQQDExdEaWdpQ2VydCBHbG9iYWwgUm9vdCBH
MjAeFw0xMzA4MDExMjAwMDBaFw0zODAxMTUxMjAwMDBaMGExCzAJBgNVBAYTAlVT
MRUwEwYDVQQKEwxEaWdpY2VydCBJbmMxGTAXBgNVBAsTEHd3dy5kaWdpY2VydC5j
b20xIDAeBgNVBAMTF0RpZ2lDZXJ0IEdsb2JhbCBSb290IEcyMIIBIjANBgkqhkiG
9w0BAQEFAAOCAQ8AMIIBCgKCAQEAuzfNNNx7a8myaJCtSnX/RrohCgiN9RlUyfuI
2/Ou8jqJkTx65qsGGmvPrC3oXgkkRLpimn7Wo6h+4FR1IAWsULecYxpsMNzaHxmx
1x7e/dfgy5SDN67sH0NO3Xss0r0upS/kqbitOtSZpLYl6ZtrAGCSYP9PIUkY92eQ
q2EGnI/yuum06ZIya7XzV+hdG82MHauVBJVJ8zUtluNJbd134/tJS7SsVQepj5Wz
tCO7TG1F8PapspUwtP1MVYwnSlcUfIKdzXOS0xZKBgyMUNGPHgm+F6HmIcr9g+UQ
vIOlCsRnKPZzFBQ9RnbDhxSJITRNrw9FDKZJobq7nMWxM4MphQIDAQABo0IwQDAP
BgNVHRMBAf8EBTADAQH/MA4GA1UdDwEB/wQEAwIBhjAdBgNVHQ4EFgQUTiJUIBiV
5uNu5g/6+rkS7QYXjzkwDQYJKoZIhvcNAQELBQADggEBAGBnKJRvDkhj6zHd6mcY
1Yl9PMWLSn/pvtsrF9+wX3N3KjITOYFnQoQj8kVnNeyIv/iPsGEMNKSuIEyExtv4
NeF22d+mQrvHRAiGfzZ0JFrabA0UWTW98kndth/Jsw1HKj2ZL7tcu7XUIOGZX1NG
Fdtom/DzMNU+MeKNhJ7jitralj41E6Vf8PlwUHBHQRFXGU7Aj64GxJUTFy8bJZ91
8rGOmaFvE7FBcf6IKshPECBV1/MUReXgRPTqh5Uykw7+U0b6LJ3/iyK5S9kJRaTe
pLiaWN0bfVKfjllDiIGknibVb63dDcY3fe0Dkhvld1927jyNxF1WW6LZZm6zNTfl
MrY=
-----END CERTIFICATE-----
)EOF";

// --------------------------------------------------
// 5. MQTT objects and variables
// --------------------------------------------------

WiFiClientSecure net;
PubSubClient mqtt(net);

char mqttUsername[200];
char telemetryTopic[200];
char sasToken[500];

unsigned long sasExpiry = 0;
unsigned long lastSendMs = 0;
unsigned long messageCount = 0;

// --------------------------------------------------
// 6. URL encode
// --------------------------------------------------

void urlEncode(
  const char* input,
  char* output,
  size_t outputSize
) {
  static const char hex[] = "0123456789ABCDEF";

  size_t j = 0;

  for (
    size_t i = 0;
    input[i] != '\0' && j + 4 < outputSize;
    i++
  ) {
    unsigned char c = (unsigned char)input[i];

    if (
      isalnum(c) ||
      c == '-' ||
      c == '_' ||
      c == '.' ||
      c == '~'
    ) {
      output[j++] = c;
    } else {
      output[j++] = '%';
      output[j++] = hex[c >> 4];
      output[j++] = hex[c & 0x0F];
    }
  }

  output[j] = '\0';
}

// --------------------------------------------------
// 7. Generate SAS token
// --------------------------------------------------

bool generateSasToken(
  const char* host,
  const char* deviceId,
  const char* base64Key,
  unsigned long expiry,
  char* output,
  size_t outputSize
) {
  char resourceUri[200];

  snprintf(
    resourceUri,
    sizeof(resourceUri),
    "%s/devices/%s",
    host,
    deviceId
  );

  // Azure SAS resource URI should be lowercase
  for (size_t i = 0; resourceUri[i] != '\0'; i++) {
    resourceUri[i] =
      (char)tolower((unsigned char)resourceUri[i]);
  }

  char encodedUri[300];

  urlEncode(
    resourceUri,
    encodedUri,
    sizeof(encodedUri)
  );

  char stringToSign[400];

  snprintf(
    stringToSign,
    sizeof(stringToSign),
    "%s\n%lu",
    encodedUri,
    expiry
  );

  // Decode Base64 device key
  unsigned char key[64];
  size_t keyLength = 0;

  int result = mbedtls_base64_decode(
    key,
    sizeof(key),
    &keyLength,
    (const unsigned char*)base64Key,
    strlen(base64Key)
  );

  if (result != 0) {
    Serial.println("Base64 device key decode failed");
    return false;
  }

  // HMAC SHA256
  unsigned char hmac[32];

  const mbedtls_md_info_t* md =
    mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);

  if (md == nullptr) {
    Serial.println("SHA256 unavailable");
    return false;
  }

  result = mbedtls_md_hmac(
    md,
    key,
    keyLength,
    (const unsigned char*)stringToSign,
    strlen(stringToSign),
    hmac
  );

  if (result != 0) {
    Serial.println("HMAC generation failed");
    return false;
  }

  // Base64 encode signature
  unsigned char signatureBase64[64];
  size_t signatureLength = 0;

  result = mbedtls_base64_encode(
    signatureBase64,
    sizeof(signatureBase64) - 1,
    &signatureLength,
    hmac,
    sizeof(hmac)
  );

  if (result != 0) {
    Serial.println("Signature Base64 failed");
    return false;
  }

  signatureBase64[signatureLength] = '\0';

  char encodedSignature[200];

  urlEncode(
    (const char*)signatureBase64,
    encodedSignature,
    sizeof(encodedSignature)
  );

  int n = snprintf(
    output,
    outputSize,
    "SharedAccessSignature sr=%s&sig=%s&se=%lu",
    encodedUri,
    encodedSignature,
    expiry
  );

  return n > 0 && (size_t)n < outputSize;
}

// --------------------------------------------------
// 8. Wi-Fi connection
// --------------------------------------------------

void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) {
    return;
  }

  Serial.println("Connecting to Wokwi Wi-Fi...");

  WiFi.mode(WIFI_STA);

  // Wokwi-GUEST channel 6
  WiFi.begin(
    WIFI_SSID,
    WIFI_PASSWORD,
    6
  );

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();

  Serial.print("Wi-Fi connected. IP: ");
  Serial.println(WiFi.localIP());
}

// --------------------------------------------------
// 9. NTP time synchronization
// --------------------------------------------------

void syncTime() {
  configTime(
    0,
    0,
    "pool.ntp.org",
    "time.google.com"
  );

  Serial.println("Syncing time with NTP...");

  time_t now = time(nullptr);

  while (now < 1700000000) {
    delay(500);
    Serial.print(".");
    now = time(nullptr);
  }

  Serial.println();

  Serial.printf(
    "Time synced: %lu\n",
    (unsigned long)now
  );
}

// --------------------------------------------------
// 10. Connect Azure IoT Hub
// --------------------------------------------------

bool connectIoTHub() {
  unsigned long now =
    (unsigned long)time(nullptr);

  sasExpiry = now + SAS_TTL_SECONDS;

  if (!generateSasToken(
        IOT_HUB_HOST,
        DEVICE_ID,
        DEVICE_KEY,
        sasExpiry,
        sasToken,
        sizeof(sasToken)
      )) {
    Serial.println("SAS token generation failed");
    return false;
  }

  Serial.printf(
    "Connecting to Azure: %s\n",
    IOT_HUB_HOST
  );

  if (
    mqtt.connect(
      DEVICE_ID,
      mqttUsername,
      sasToken
    )
  ) {
    Serial.println("Azure IoT Hub connected!");
    return true;
  }

  int state = mqtt.state();

  Serial.printf(
    "MQTT connection failed. State: %d\n",
    state
  );

  if (state == 4 || state == 5) {
    Serial.println(
      "Authentication failed: check device ID/key/time"
    );
  } else if (state == -2) {
    Serial.println(
      "Network/TLS failure: check Wi-Fi, host, port and CA"
    );
  }

  return false;
}

// --------------------------------------------------
// 11. Send S26 telemetry
// --------------------------------------------------

void sendTelemetry() {
  float temperature = dht.readTemperature();
  float humidity = dht.readHumidity();

  if (isnan(temperature) || isnan(humidity)) {
    Serial.println("DHT22 read failed. Check wiring.");
    return;
  }

  messageCount++;

  char payload[250];

  snprintf(
    payload,
    sizeof(payload),
    "{\"deviceId\":\"%s\","
    "\"scenario\":\"%s\","
    "\"temperature\":%.2f,"
    "\"humidity\":%.2f,"
    "\"msgCount\":%lu,"
    "\"timestamp\":%lu}",
    DEVICE_ID,
    SCENARIO,
    temperature,
    humidity,
    messageCount,
    (unsigned long)time(nullptr)
  );

  bool published = mqtt.publish(
    telemetryTopic,
    payload
  );

  Serial.printf(
    "[%s] %s\n",
    published ? "SENT" : "FAILED",
    payload
  );
}

// --------------------------------------------------
// 12. Arduino setup
// --------------------------------------------------

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println();
  Serial.println("SenseCloud Scenario S26");
  Serial.println("ESP32-S3 + DHT22 -> Azure IoT Hub");

  dht.begin();

  connectWiFi();
  syncTime();

  // IoT Hub MQTT username
  snprintf(
    mqttUsername,
    sizeof(mqttUsername),
    "%s/%s/?api-version=2021-04-12",
    IOT_HUB_HOST,
    DEVICE_ID
  );

  // Telemetry topic with JSON content type
  snprintf(
    telemetryTopic,
    sizeof(telemetryTopic),
    "devices/%s/messages/events/$.ct=application%%2Fjson&$.ce=utf-8",
    DEVICE_ID
  );

  // TLS certificate verification
  net.setCACert(ROOT_CA);

  mqtt.setServer(
    IOT_HUB_HOST,
    8883
  );

  mqtt.setBufferSize(1024);
  mqtt.setKeepAlive(60);
  mqtt.setSocketTimeout(30);

  Serial.println("Setup complete.");
}

// --------------------------------------------------
// 13. Main loop
// --------------------------------------------------

void loop() {
  // Reconnect Wi-Fi if disconnected
  if (WiFi.status() != WL_CONNECTED) {
    connectWiFi();
  }

  // Renew SAS token 5 minutes before expiry
  if (
    mqtt.connected() &&
    (unsigned long)time(nullptr) > sasExpiry - 300
  ) {
    Serial.println("SAS token expiring. Reconnecting...");
    mqtt.disconnect();
  }

  // Reconnect MQTT if disconnected
  if (!mqtt.connected()) {
    if (!connectIoTHub()) {
      delay(5000);
      return;
    }
  }

  mqtt.loop();

  // Send telemetry every 40 seconds
  if (
    lastSendMs == 0 ||
    millis() - lastSendMs >= SEND_INTERVAL_MS
  ) {
    lastSendMs = millis();
    sendTelemetry();
  }
}
