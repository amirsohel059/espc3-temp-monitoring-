#include <SPI.h>
#include <LoRa.h>

#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecureBearSSL.h>

#include <math.h>

//==================================================
// Feature Flags
//==================================================

// true  = Send API only when temperature/level changes
// false = Send API for every valid LoRa packet
const bool SEND_ONLY_WHEN_VALUE_CHANGES = true;

// true  = Add "%" to API temperature value: 25 becomes 25%
// false = Send the received value without adding "%"
const bool ADD_PERCENT_SYMBOL = true;

// Minimum difference considered a value change.
const float TEMP_CHANGE_TOLERANCE  = 1.00f;   // degrees C
const float LEVEL_CHANGE_TOLERANCE = 0.02f;   // meters

const int   NUM_WELL_TYPES = 4;
const float WELL_ALERT_THRESHOLD_M[NUM_WELL_TYPES] = {
    0.0f,   // unused
    0.30f,  // Well Type 1 (1m well)
    0.50f,  // Well Type 2 (2m well)
    0.75f   // Well Type 3 (3m well)
};

const int ALERT_PIN = -1;   // e.g. D1, or -1 to disable

//==================================================
// Wi-Fi Configuration
//==================================================

const char* WIFI_SSID     = "Blue";
const char* WIFI_PASSWORD = "welcome1";

//==================================================
// API Configuration
//==================================================

const char* API_BASE_URL =
    "https://beatmonitor.in/api/device/geo";

const char* API_TOKEN =
    "eyJ0eXAiOiJKV1QiLCJhbGciOiJIUzI1NiJ9.eyJpc3MiOiI2N2M2ZmVkMzhjZGU4MzgzYmU4YzM2YTgifQ.jgTbvX1aiIdXD5H3PwQsWdVKQx6gvQlWj_Jwm5es6oI";

const char* ROUND_TYPE       = "incident";
const char* ALERT_ROUND_TYPE = "alert";
const char* LOCATION         = "[0,0]";

//==================================================
// LoRa Pins — ESP8266 NodeMCU
//==================================================

#define LORA_SCK   D5
#define LORA_MISO  D6
#define LORA_MOSI  D7
#define LORA_CS    D8
#define LORA_RST   D0
#define LORA_DIO0  D2

#define LORA_FREQ 433E6

//==================================================
// Runtime Variables
//==================================================

unsigned long wifiReconnectTimer = 0;

// Last successfully sent values
float lastSentTemperature = 0.0f;
float lastSentLevel       = 0.0f;
bool  hasLastSentReading  = false;

//==================================================
// Wi-Fi Connection
//==================================================

void connectWiFi()
{
    Serial.println("Connecting to Wi-Fi...");

    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    while (WiFi.status() != WL_CONNECTED)
    {
        Serial.print(".");
        delay(500);
        yield();
    }

    Serial.println();
    Serial.println("Wi-Fi connected");

    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());
}

//==================================================
// Wi-Fi Reconnection
//==================================================

void checkWiFi()
{
    if (WiFi.status() == WL_CONNECTED)
    {
        return;
    }

    if (millis() - wifiReconnectTimer < 5000)
    {
        return;
    }

    wifiReconnectTimer = millis();

    Serial.println("Wi-Fi disconnected. Reconnecting...");

    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

//==================================================
// LoRa Initialization
//==================================================

bool initLoRa()
{
    SPI.begin();

    LoRa.setPins(
        LORA_CS,
        LORA_RST,
        LORA_DIO0
    );

    Serial.println("Initializing LoRa...");

    if (!LoRa.begin(LORA_FREQ))
    {
        Serial.println("LoRa initialization failed");
        return false;
    }

    Serial.println("LoRa ready");

    return true;
}

//==================================================
// Get Alert Threshold For Well Type
//==================================================

bool getAlertThreshold(int wellType, float& threshold)
{
    if (wellType < 1 || wellType >= NUM_WELL_TYPES)
    {
        return false;
    }

    threshold = WELL_ALERT_THRESHOLD_M[wellType];
    return true;
}

//==================================================
// Check Whether Values Changed
//==================================================

bool hasReadingChanged(float currentTemperature, float currentLevel)
{
    if (!hasLastSentReading)
    {
        return true;
    }

    float tempDiff  = fabs(currentTemperature - lastSentTemperature);
    float levelDiff = fabs(currentLevel - lastSentLevel);

    return (tempDiff >= TEMP_CHANGE_TOLERANCE) ||
           (levelDiff >= LEVEL_CHANGE_TOLERANCE);
}

//==================================================
// Add Multipart Form Field
//==================================================

void addFormField(
    String& body,
    const String& boundary,
    const String& fieldName,
    const String& fieldValue
)
{
    body += "--";
    body += boundary;
    body += "\r\n";

    body += "Content-Disposition: form-data; name=\"";
    body += fieldName;
    body += "\"\r\n\r\n";

    body += fieldValue;
    body += "\r\n";
}

//==================================================
// Format API Name Value
//==================================================

String formatTemperatureForAPI(String temperature)
{
    temperature.trim();
    temperature.replace("%", "");
    temperature.trim();

    if (ADD_PERCENT_SYMBOL)
    {
        temperature += "%";
    }

    return temperature;
}

//==================================================
// Send API Request
//==================================================
// NOTE: field names "waterLevel", "wellType" and "alert" below are
// placeholders — confirm with your backend/API team what field
// names beatmonitor.in expects for water level data, and rename
// the addFormField() calls to match.

bool sendAPI(
    String temperature,
    float waterLevel,
    int wellType,
    bool isAlert
)
{
    if (WiFi.status() != WL_CONNECTED)
    {
        Serial.println("Wi-Fi not connected");
        return false;
    }

    String formattedTemperature = formatTemperatureForAPI(temperature);

    String apiUrl =
        String(API_BASE_URL) +
        "?token=" +
        String(API_TOKEN);

    const String boundary =
        "----ESP8266LoRaGatewayBoundary";

    String requestBody;

    addFormField(
        requestBody,
        boundary,
        "roundType",
        isAlert ? ALERT_ROUND_TYPE : ROUND_TYPE
    );

    addFormField(
        requestBody,
        boundary,
        "loc",
        LOCATION
    );

    addFormField(
        requestBody,
        boundary,
        "name",
        formattedTemperature
    );

    addFormField(
        requestBody,
        boundary,
        "waterLevel",
        String(waterLevel, 2)
    );

    addFormField(
        requestBody,
        boundary,
        "wellType",
        String(wellType)
    );

    addFormField(
        requestBody,
        boundary,
        "alert",
        isAlert ? "1" : "0"
    );

    // End multipart body
    requestBody += "--";
    requestBody += boundary;
    requestBody += "--\r\n";

    std::unique_ptr<BearSSL::WiFiClientSecure> client(
        new BearSSL::WiFiClientSecure
    );

    // Skip HTTPS certificate verification
    client->setInsecure();

    HTTPClient http;

    Serial.println();
    Serial.println("Sending API request...");

    Serial.print("Temperature: ");
    Serial.print(formattedTemperature);
    Serial.print(" | Water Level: ");
    Serial.print(waterLevel, 2);
    Serial.print("m | Well Type: ");
    Serial.print(wellType);
    Serial.print(" | Alert: ");
    Serial.println(isAlert ? "YES" : "no");

    if (!http.begin(*client, apiUrl))
    {
        Serial.println("HTTP begin failed");
        return false;
    }

    http.addHeader(
        "Content-Type",
        "multipart/form-data; boundary=" + boundary
    );

    http.addHeader(
        "Accept",
        "application/json"
    );

    int httpCode = http.POST(
        reinterpret_cast<uint8_t*>(
            const_cast<char*>(
                requestBody.c_str()
            )
        ),
        requestBody.length()
    );

    Serial.print("HTTP response code: ");
    Serial.println(httpCode);

    bool success = false;

    if (httpCode > 0)
    {
        String response = http.getString();

        Serial.println("Server response:");
        Serial.println(response);

        success =
            httpCode >= 200 &&
            httpCode < 300;
    }
    else
    {
        Serial.print("HTTP request failed: ");
        Serial.println(
            http.errorToString(httpCode)
        );
    }

    http.end();

    return success;
}

//==================================================
// Parse a "KEY:VALUE" field out of a comma-separated packet
//==================================================

bool extractField(const String& packet, const String& key, String& value)
{
    int startIndex = packet.indexOf(key);

    if (startIndex == -1)
    {
        return false;
    }

    startIndex += key.length();

    int endIndex = packet.indexOf(',', startIndex);
    if (endIndex == -1)
    {
        endIndex = packet.length();
    }

    value = packet.substring(startIndex, endIndex);
    value.trim();

    return value.length() > 0;
}

//==================================================
// Process Received LoRa Packet
//==================================================
// Expected format:
//   TEMP:25.00,LEVEL:0.42,WELL:1

void processPacket(String packet)
{
    packet.trim();

    Serial.print("RX -> ");
    Serial.println(packet);

    String tempText, levelText, wellText;

    bool hasTemp  = extractField(packet, "TEMP:", tempText);
    bool hasLevel = extractField(packet, "LEVEL:", levelText);
    bool hasWell  = extractField(packet, "WELL:", wellText);

    if (!hasLevel || !hasWell)
    {
        Serial.println("Invalid packet: missing LEVEL or WELL field");
        Serial.println("Expected format: TEMP:25.00,LEVEL:0.42,WELL:1");
        return;
    }

    float currentTemperature = hasTemp ? tempText.toFloat() : -999.0f;
    float currentLevel       = levelText.toFloat();
    int   wellType            = wellText.toInt();

    float threshold;

    if (!getAlertThreshold(wellType, threshold))
    {
        Serial.print("Invalid WELL type received: ");
        Serial.println(wellType);
        return;
    }

    bool isAlert = currentLevel <= threshold;

    Serial.print("Water Level: ");
    Serial.print(currentLevel, 2);
    Serial.print("m | Well Type: ");
    Serial.print(wellType);
    Serial.print(" | Threshold: ");
    Serial.print(threshold, 2);
    Serial.print("m | Status: ");
    Serial.println(isAlert ? "*** ALERT ***" : "OK");

    if (ALERT_PIN != -1)
    {
        digitalWrite(ALERT_PIN, isAlert ? HIGH : LOW);
    }

    // Alerts are always sent immediately, bypassing the
    // change-detection throttle used for routine readings.
    bool shouldSend =
        isAlert ||
        !SEND_ONLY_WHEN_VALUE_CHANGES ||
        hasReadingChanged(currentTemperature, currentLevel);

    if (!shouldSend)
    {
        Serial.println("Value unchanged. API request skipped");
        return;
    }

    bool apiStatus = sendAPI(
        String(currentTemperature, 2),
        currentLevel,
        wellType,
        isAlert
    );

    if (apiStatus)
    {
        lastSentTemperature = currentTemperature;
        lastSentLevel       = currentLevel;
        hasLastSentReading  = true;

        Serial.println("API data sent successfully");
    }
    else
    {
        Serial.println("API data sending failed");
        Serial.println("Value will be retried on next packet");
    }
}

//==================================================
// Receive LoRa Packet
//==================================================

void receiveLoRa()
{
    int packetSize = LoRa.parsePacket();

    if (!packetSize)
    {
        return;
    }

    String packet = "";

    while (LoRa.available())
    {
        packet += static_cast<char>(
            LoRa.read()
        );
    }

    Serial.println();
    Serial.println("------------------------");

    Serial.print("Packet size: ");
    Serial.println(packetSize);

    Serial.print("RSSI: ");
    Serial.println(LoRa.packetRssi());

    Serial.print("SNR: ");
    Serial.println(LoRa.packetSnr());

    processPacket(packet);

    Serial.println("------------------------");
}

//==================================================
// Setup
//==================================================

void setup()
{
    Serial.begin(115200);

    delay(1000);

    Serial.println();
    Serial.println("========================");
    Serial.println("ESP8266 LoRa Gateway (Temp + Water Level)");
    Serial.println("========================");

    Serial.print("Send only when changed: ");
    Serial.println(
        SEND_ONLY_WHEN_VALUE_CHANGES
            ? "Enabled"
            : "Disabled"
    );

    if (ALERT_PIN != -1)
    {
        pinMode(ALERT_PIN, OUTPUT);
        digitalWrite(ALERT_PIN, LOW);
    }

    connectWiFi();

    if (!initLoRa())
    {
        Serial.println(
            "System stopped because LoRa initialization failed"
        );

        while (true)
        {
            delay(1000);
            yield();
        }
    }
}

//==================================================
// Main Loop
//==================================================

void loop()
{
    checkWiFi();
    receiveLoRa();

    yield();
}