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
#define WATER_LEVEL_ADC_PIN         1     // GPIO1 (ADC1_CH1)
const float WATER_LEVEL_BURDEN_OHMS = 150.0f;
const float WATER_LEVEL_SENSOR_MIN_MA = 4.0f;
const float WATER_LEVEL_SENSOR_MAX_MA = 20.0f;
const float WATER_LEVEL_SENSOR_RANGE_M = 5.0f;   // Sensor's physical range (0-5m)

// ADC reference / resolution for ESP32-C3 (12-bit, 0-3.3V nominal)
const float ADC_MAX_COUNTS  = 4095.0f;
const float ADC_REF_VOLTAGE = 3.30f;

// Current outside this window means the sensor is disconnected,
// shorted, or faulty (a healthy loop is always 4-20mA).
const float WATER_LEVEL_FAULT_LOW_MA  = 3.5f;
const float WATER_LEVEL_FAULT_HIGH_MA = 21.0f;

#define WELL_TYPE 1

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
void initWaterLevelSensor()
{
    analogReadResolution(12);
    pinMode(WATER_LEVEL_ADC_PIN, INPUT);

    Serial.println("Water level sensor ready (KIT0139, 4-20mA)");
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
// Read Water Level
//==================================================

bool readWaterLevel(float &levelMeters)
{
    int rawAdc = analogRead(WATER_LEVEL_ADC_PIN);

    float voltage = (rawAdc / ADC_MAX_COUNTS) * ADC_REF_VOLTAGE;
    float currentMa = (voltage / WATER_LEVEL_BURDEN_OHMS) * 1000.0f;

    if (currentMa < WATER_LEVEL_FAULT_LOW_MA ||
        currentMa > WATER_LEVEL_FAULT_HIGH_MA)
    {
        Serial.print("ERROR : Water Level Sensor Fault, current = ");
        Serial.print(currentMa, 2);
        Serial.println("mA");
        return false;
    }

    // Clamp into the valid 4-20mA band before mapping
    float clampedMa = currentMa;
    if (clampedMa < WATER_LEVEL_SENSOR_MIN_MA) clampedMa = WATER_LEVEL_SENSOR_MIN_MA;
    if (clampedMa > WATER_LEVEL_SENSOR_MAX_MA) clampedMa = WATER_LEVEL_SENSOR_MAX_MA;

    levelMeters = (clampedMa - WATER_LEVEL_SENSOR_MIN_MA) /
                  (WATER_LEVEL_SENSOR_MAX_MA - WATER_LEVEL_SENSOR_MIN_MA) *
                  WATER_LEVEL_SENSOR_RANGE_M;

    return true;
}

//==================================================
void sendReading(float temperature, float waterLevel)
{
    String packet = "TEMP:" + String(temperature, 2) +
                    ",LEVEL:" + String(waterLevel, 2) +
                    ",WELL:" + String(WELL_TYPE);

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
    Serial.println("ESP32-C3 Temperature + Water Level Sender");
    Serial.print("Well Type : ");
    Serial.println(WELL_TYPE);
    Serial.println("==============================");

    if (!initTemperatureSensor())
    {
        while (1);
    }

    initWaterLevelSensor();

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
        float waterLevel;

        bool tempOk  = readTemperature(temperature);
        bool levelOk = readWaterLevel(waterLevel);

        if (tempOk && levelOk)
        {
            sendReading(temperature, waterLevel);
        }
        else if (levelOk && !tempOk)
        {
            // Still send water level even if temperature sensor fails,
            // since level alerts are the priority requirement.
            Serial.println("Sending with fallback temperature value");
            sendReading(-999.0f, waterLevel);
        }
        else
        {
            Serial.println("Skipping send: water level reading invalid");
        }
    }
}