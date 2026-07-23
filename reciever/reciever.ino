#include <SPI.h>
#include <LoRa.h>

#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecureBearSSL.h>

#include <math.h>

//==================================================
// Feature Flags
//==================================================

// true  = Send API only when temperature changes
// false = Send API for every valid LoRa packet
const bool SEND_ONLY_WHEN_TEMP_CHANGES = true;

// true  = Add "%" to API name value: 25 becomes 25%
// false = Send the received value without adding "%"
const bool ADD_PERCENT_SYMBOL = true;

// Minimum difference considered a value change.
// Example: 25.00 and 26.00 will be treated as equal.
const float TEMP_CHANGE_TOLERANCE = 1.00f;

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

const char* ROUND_TYPE = "incident";
const char* LOCATION   = "[0,0]";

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

// Last successfully sent temperature
float lastSentTemperature = 0.0f;

// Becomes true after the first successful API request
bool hasLastSentTemperature = false;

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
// Validate and Convert Temperature
//==================================================

bool parseTemperature(
    String temperatureText,
    float& temperatureValue
)
{
    temperatureText.trim();

    // Allow received values such as 25 or 25%
    temperatureText.replace("%", "");
    temperatureText.trim();

    if (temperatureText.length() == 0)
    {
        return false;
    }

    char* endPointer = nullptr;

    temperatureValue = strtof(
        temperatureText.c_str(),
        &endPointer
    );

    // No valid numeric value found
    if (endPointer == temperatureText.c_str())
    {
        return false;
    }

    // Reject extra characters after the number
    if (*endPointer != '\0')
    {
        return false;
    }

    return true;
}

//==================================================
// Check Whether Temperature Changed
//==================================================

bool hasTemperatureChanged(float currentTemperature)
{
    // First valid reading must always be sent
    if (!hasLastSentTemperature)
    {
        return true;
    }

    float difference = fabs(
        currentTemperature -
        lastSentTemperature
    );

    return difference >= TEMP_CHANGE_TOLERANCE;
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

bool sendAPI(String temperature)
{
    if (WiFi.status() != WL_CONNECTED)
    {
        Serial.println("Wi-Fi not connected");
        return false;
    }

    temperature = formatTemperatureForAPI(temperature);

    if (temperature.length() == 0)
    {
        Serial.println("Temperature value is empty");
        return false;
    }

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
        ROUND_TYPE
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
        temperature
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

    Serial.print("API name value: ");
    Serial.println(temperature);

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
// Process Received LoRa Packet
//==================================================

void processPacket(String packet)
{
    packet.trim();

    Serial.print("RX -> ");
    Serial.println(packet);

    if (!packet.startsWith("TEMP:"))
    {
        Serial.println("Invalid packet");
        Serial.println("Expected format: TEMP:25");
        return;
    }

    String temperatureText = packet.substring(5);
    temperatureText.trim();

    float currentTemperature = 0.0f;

    if (!parseTemperature(
            temperatureText,
            currentTemperature
        ))
    {
        Serial.println("Invalid temperature value");
        return;
    }

    Serial.print("Current temperature value: ");
    Serial.println(currentTemperature, 2);

    // Skip API request when value has not changed
    if (
        SEND_ONLY_WHEN_TEMP_CHANGES &&
        !hasTemperatureChanged(currentTemperature)
    )
    {
        Serial.print("Value unchanged. Last sent value: ");
        Serial.println(lastSentTemperature, 2);

        Serial.println("API request skipped");
        return;
    }

    bool apiStatus = sendAPI(temperatureText);

    if (apiStatus)
    {
        // Update only after a successful API request.
        // If the request fails, the same value will be retried.
        lastSentTemperature = currentTemperature;
        hasLastSentTemperature = true;

        Serial.println("API data sent successfully");

        Serial.print("Saved last sent value: ");
        Serial.println(lastSentTemperature, 2);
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
    Serial.println("ESP8266 LoRa Gateway");
    Serial.println("========================");

    Serial.print("Send only when changed: ");
    Serial.println(
        SEND_ONLY_WHEN_TEMP_CHANGES
            ? "Enabled"
            : "Disabled"
    );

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