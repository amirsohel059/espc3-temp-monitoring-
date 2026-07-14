#include <SPI.h>
#include <LoRa.h>
#include <OneWire.h>
#include <DallasTemperature.h>

//==================================================
// LoRa Pins
//==================================================
#define LORA_SCK   4
#define LORA_MISO  5
#define LORA_MOSI  6
#define LORA_CS    7
#define LORA_RST   8
#define LORA_DIO0  10

//==================================================
// DS18B20
//==================================================
#define ONE_WIRE_BUS 2

OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);

//==================================================
// Configuration
//==================================================
#define LORA_FREQ       433E6
#define SEND_INTERVAL   2000

unsigned long previousMillis = 0;

//==================================================

bool initLoRa()
{
    SPI.begin(LORA_SCK, LORA_MISO, LORA_MOSI, LORA_CS);

    LoRa.setPins(LORA_CS, LORA_RST, LORA_DIO0);

    Serial.println("Initializing LoRa...");

    if (!LoRa.begin(LORA_FREQ))
    {
        Serial.println("ERROR : LoRa Init Failed");
        return false;
    }

    Serial.println("LoRa Ready");
    return true;
}

//==================================================

bool initTemperatureSensor()
{
    sensors.begin();

    if (sensors.getDeviceCount() == 0)
    {
        Serial.println("ERROR : DS18B20 Not Found");
        return false;
    }

    sensors.setResolution(12);

    Serial.print("DS18B20 Found : ");
    Serial.println(sensors.getDeviceCount());

    return true;
}

//==================================================

bool readTemperature(float &temperature)
{
    sensors.requestTemperatures();

    temperature = sensors.getTempCByIndex(0);

    if (temperature == DEVICE_DISCONNECTED_C)
    {
        Serial.println("ERROR : Sensor Disconnected");
        return false;
    }

    if (temperature < -55 || temperature > 125)
    {
        Serial.println("ERROR : Invalid Temperature");
        return false;
    }

    return true;
}

//==================================================

void sendTemperature(float temperature)
{
    String packet = "TEMP:" + String(temperature, 2);

    LoRa.beginPacket();
    LoRa.print(packet);
    LoRa.endPacket();

    Serial.print("TX -> ");
    Serial.println(packet);
}

//==================================================

void setup()
{
    Serial.begin(115200);

    delay(1000);

    Serial.println();
    Serial.println("==============================");
    Serial.println("ESP32-C3 Temperature Sender");
    Serial.println("==============================");

    if (!initTemperatureSensor())
    {
        while (1);
    }

    if (!initLoRa())
    {
        while (1);
    }
}

//==================================================

void loop()
{
    if (millis() - previousMillis >= SEND_INTERVAL)
    {
        previousMillis = millis();

        float temperature;

        if (readTemperature(temperature))
        {
            sendTemperature(temperature);
        }
    }
}