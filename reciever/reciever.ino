#include <SPI.h>
#include <LoRa.h>

#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecureBearSSL.h>

//==================================================
// WiFi
//==================================================

const char* WIFI_SSID = "Blue";
const char* WIFI_PASSWORD = "welcome1";

//==================================================
// API
//==================================================

const char* API_URL =
"https://beatmonitor.in/api/device/geo?token=eyJ0eXAiOiJKV1QiLCJhbGciOiJIUzI1NiJ9.eyJpc3MiOiI2OTM2YmU0ZDhjYjU1OTA3OWEwNWI0OWQifQ.-Z8Hm8Sik3I5CUZy6pSUk_vYvqCluVXFBm1AnekqZxc";

//==================================================
// LoRa Pins
//==================================================

#define LORA_SCK   D5
#define LORA_MISO  D6
#define LORA_MOSI  D7
#define LORA_CS    D8
#define LORA_RST   D0
#define LORA_DIO0  D2

#define LORA_FREQ 433E6

//==================================================

unsigned long wifiReconnectTimer = 0;

//==================================================

void connectWiFi()
{
    Serial.println("Connecting WiFi...");

    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    while (WiFi.status() != WL_CONNECTED)
    {
        Serial.print(".");
        delay(500);
    }

    Serial.println();
    Serial.print("WiFi Connected : ");
    Serial.println(WiFi.localIP());
}

//==================================================

void checkWiFi()
{
    if (WiFi.status() == WL_CONNECTED)
        return;

    if (millis() - wifiReconnectTimer < 5000)
        return;

    wifiReconnectTimer = millis();

    Serial.println("WiFi Lost");

    WiFi.disconnect();

    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

//==================================================

bool initLoRa()
{
    SPI.begin();

    LoRa.setPins(LORA_CS, LORA_RST, LORA_DIO0);

    Serial.println("Initializing LoRa...");

    if (!LoRa.begin(433E6))
    {
        Serial.println("LoRa Init Failed");
        return false;
    }

    Serial.println("LoRa Ready");

    return true;
}
//==================================================

bool sendAPI(String temperature)
{
    if (WiFi.status() != WL_CONNECTED)
    {
        Serial.println("WiFi Not Connected");
        return false;
    }

    std::unique_ptr<BearSSL::WiFiClientSecure> client(new BearSSL::WiFiClientSecure);

    client->setInsecure();

    HTTPClient http;

    if (!http.begin(*client, API_URL))
    {
        Serial.println("HTTP Begin Failed");
        return false;
    }

    http.addHeader("Content-Type", "application/x-www-form-urlencoded");

    String body =
        "loc=[0,0]"
        "&roundType=Temprature"
        "&scanType=regular"
        "&name=" + temperature;

    int httpCode = http.POST(body);

    Serial.print("HTTP Code : ");
    Serial.println(httpCode);

    if (httpCode > 0)
    {
        Serial.println(http.getString());
    }

    http.end();

    return (httpCode == 200);
}

//==================================================

void processPacket(String packet)
{
    Serial.print("RX -> ");
    Serial.println(packet);

    if (!packet.startsWith("TEMP:"))
    {
        Serial.println("Invalid Packet");
        return;
    }

    String temperature = packet.substring(5);

    Serial.print("Temperature : ");
    Serial.println(temperature);

    sendAPI(temperature);
}

//==================================================

void receiveLoRa()
{
    int packetSize = LoRa.parsePacket();

    if (!packetSize)
        return;

    String packet = "";

    while (LoRa.available())
    {
        packet += (char)LoRa.read();
    }

    Serial.print("RSSI : ");
    Serial.println(LoRa.packetRssi());

    processPacket(packet);
}

//==================================================

void setup()
{
    Serial.begin(115200);

    delay(1000);

    Serial.println();
    Serial.println("========================");
    Serial.println("ESP8266 LoRa Gateway");
    Serial.println("========================");

    connectWiFi();

    if (!initLoRa())
    {
        while (1);
    }
}

//==================================================

void loop()
{
    checkWiFi();

    receiveLoRa();
}