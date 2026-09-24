/*
  ESP32-C3 Water-Level and Temperature Monitor

  Water level:
    DFRobot KIT0139
    SEN0262 Signal -> GPIO0

  Temperature:
    DS18B20 Data -> GPIO4
    4.7k resistor between GPIO4 and 3.3V

  OLED:
    SDA -> GPIO5
    SCL -> GPIO6
    128x32 SSD1306
*/

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <OneWire.h>
#include <DallasTemperature.h>

// ---------------------------------
// Pin configuration
// ---------------------------------

#define WATER_SENSOR_PIN 0
#define DS18B20_PIN       4
#define OLED_SDA_PIN      5
#define OLED_SCL_PIN      6

// ---------------------------------
// OLED configuration
// ---------------------------------

#define SCREEN_WIDTH  128
#define SCREEN_HEIGHT 32
#define OLED_RESET    -1
#define OLED_ADDRESS  0x3C //I2C address

Adafruit_SSD1306 display(
  SCREEN_WIDTH,
  SCREEN_HEIGHT,
  &Wire,
  OLED_RESET
);

// ---------------------------------
// DS18B20 configuration
// ---------------------------------

OneWire oneWire(DS18B20_PIN);
DallasTemperature temperatureSensor(&oneWire);

// ---------------------------------
// Water-level configuration
// ---------------------------------

// SEN0262 internal sensing resistor
const float SENSE_RESISTOR_OHM = 120.0;

// Current measured when sensor is outside water
const float ZERO_CURRENT_MA = 4.14;

// 4–20mA sensor measurement span
const float CURRENT_SPAN_MA = 16.0;

// Sensor maximum range
const float SENSOR_RANGE_MM = 5000.0;

// Set this according to the actual tank height
const float TANK_HEIGHT_MM = 5000.0;

// Number of ADC samples
const int SAMPLE_COUNT = 64;

// ---------------------------------
// Variables
// ---------------------------------

float voltageMV = 0;
float currentMA = 0;
float waterLevelMM = 0;
float waterLevelCM = 0;
float waterLevelM = 0;
float tankPercentage = 0;
float temperatureC = 0;

bool temperatureValid = false;
bool waterSensorFault = false;
bool waterSensorOverRange = false;

void setup()
{
  Serial.begin(115200);
  delay(1000);

  // Configure water-level ADC
  pinMode(WATER_SENSOR_PIN, INPUT);
  analogReadResolution(12);
  analogSetPinAttenuation(
    WATER_SENSOR_PIN,
    ADC_11db
  );

  // Configure DS18B20
  temperatureSensor.begin();

  // Use 10-bit resolution for faster readings
  temperatureSensor.setResolution(10);

  // Start OLED I2C
  Wire.begin(OLED_SDA_PIN, OLED_SCL_PIN);

  if (!display.begin(
        SSD1306_SWITCHCAPVCC,
        OLED_ADDRESS))
  {
    Serial.println("OLED initialization failed!");

    // while (true)
    // {
    //   delay(1000);
    // }
  }

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextWrap(false);

  display.setTextSize(1);
  display.setCursor(5, 5);
  display.println("WATER MONITOR");

  display.setCursor(27, 18);
  display.println("Starting...");

  display.display();

  Serial.println();
  Serial.println("Water Level and Temperature Monitor");
  Serial.println("-----------------------------------");

  delay(2000);
}

void readWaterLevel()
{
  uint32_t millivoltTotal = 0;

  for (int i = 0; i < SAMPLE_COUNT; i++)
  {
    millivoltTotal +=
      analogReadMilliVolts(WATER_SENSOR_PIN);

    delay(5);
  }

  voltageMV =
    millivoltTotal / (float)SAMPLE_COUNT;

  // mV divided by ohms gives mA
  currentMA =
    voltageMV / SENSE_RESISTOR_OHM;

  waterSensorFault = currentMA < 3.5;
  waterSensorOverRange = currentMA > 21.5;

  waterLevelMM =
    (currentMA - ZERO_CURRENT_MA) *
    SENSOR_RANGE_MM /
    CURRENT_SPAN_MA;

  if (waterLevelMM < 0)
  {
    waterLevelMM = 0;
  }

  if (waterLevelMM > SENSOR_RANGE_MM)
  {
    waterLevelMM = SENSOR_RANGE_MM;
  }

  waterLevelCM = waterLevelMM / 10.0;
  waterLevelM = waterLevelMM / 1000.0;

  tankPercentage =
    waterLevelMM /
    TANK_HEIGHT_MM *
    100.0;

  if (tankPercentage < 0)
  {
    tankPercentage = 0;
  }

  if (tankPercentage > 100)
  {
    tankPercentage = 100;
  }
}

void readTemperature()
{
  temperatureSensor.requestTemperatures();

  temperatureC =
    temperatureSensor.getTempCByIndex(0);

  // -127 means disconnected
  // 85 can indicate an incomplete conversion
  temperatureValid =
    temperatureC != DEVICE_DISCONNECTED_C &&
    temperatureC > -55.0 &&
    temperatureC < 125.0 &&
    temperatureC != 85.0;
}

void printSerialData()
{
  Serial.print("Voltage: ");
  Serial.print(voltageMV / 1000.0, 3);
  Serial.print(" V");

  Serial.print(" | Current: ");
  Serial.print(currentMA, 2);
  Serial.print(" mA");

  Serial.print(" | Water: ");
  Serial.print(waterLevelCM, 1);
  Serial.print(" cm");

  Serial.print(" | Percentage: ");
  Serial.print(tankPercentage, 1);
  Serial.print("%");

  Serial.print(" | Temperature: ");

  if (temperatureValid)
  {
    Serial.print(temperatureC, 1);
    Serial.println(" C");
  }
  else
  {
    Serial.println("Sensor error");
  }

  if (waterSensorFault)
  {
    Serial.println(
      "FAULT: Water sensor current too low."
    );
  }

  if (waterSensorOverRange)
  {
    Serial.println(
      "FAULT: Water sensor over-range."
    );
  }
}

void updateOLED()
{
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextWrap(false);

  if (waterSensorFault)
  {
    display.setTextSize(1);

    display.setCursor(21, 4);
    display.println("WATER SENSOR");

    display.setCursor(45, 14);
    display.println("FAULT");

    display.setCursor(15, 24);
    display.println("CHECK CONNECTION");

    display.display();
    return;
  }

  if (waterSensorOverRange)
  {
    display.setTextSize(1);

    display.setCursor(14, 5);
    display.println("WATER OVER-RANGE");

    display.setCursor(22, 18);
    display.println("CHECK SENSOR");

    display.display();
    return;
  }

  // First line: percentage and temperature
  display.setTextSize(1);
  display.setCursor(0, 0);

  display.print("LEVEL:");
  display.print(tankPercentage, 0);
  display.print("%");

  display.setCursor(75, 0);
  display.print("T:");

  if (temperatureValid)
  {
    display.print(temperatureC, 1);
    display.print("C");
  }
  else
  {
    display.print("--.-C");
  }

  // Second line: large water level
  display.setTextSize(2);
  display.setCursor(0, 8);

  display.print(waterLevelCM, 1);
  display.print("cm");

  // Third line: current and voltage
  display.setTextSize(1);
  display.setCursor(0, 24);

  display.print(currentMA, 1);
  display.print("mA");

  display.setCursor(65, 24);
  display.print(voltageMV / 1000.0, 2);
  display.print("V");

  display.display();
}

void loop()
{
  readWaterLevel();
  readTemperature();
  printSerialData();
  updateOLED();

  delay(1000);
}