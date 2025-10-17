#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BMP085_U.h>
#include <DHT.h>
#include <WiFi.h>
#include "ThingSpeak.h"

// ------------------- Pin definitions -------------------
#define DHTPIN 4
#define DHTTYPE DHT22
#define PHOTO_PIN 34
#define HALL_RAIN 35
#define HALL_WIND_N 32
#define HALL_WIND_E 33
#define HALL_WIND_S 14  // moved from 25
#define HALL_WIND_W 26
#define ANEMO_PIN 27

// ------------------- WiFi & ThingSpeak -------------------
char ssid[] = "yea";
char pass[] = "yea";
unsigned long myChannelNumber = somthing;
const char * myWriteAPIKey = "lol";
WiFiClient client;
// ------------------- Sensors -------------------
DHT dht(DHTPIN, DHTTYPE);
Adafruit_BMP085_Unified bmp = Adafruit_BMP085_Unified(10085);

// ------------------- Wind vane -------------------
const char* windDirections[] = {"", "North", "East", "South", "West"};
String currentWindDir = "Unknown";
int lastHallState[4] = {0, 0, 0, 0};

// ------------------- Rain counter -------------------
float rainfallTotal = 0;
int lastRainState = 0;

// ------------------- Anemometer -------------------
volatile unsigned int anemoCount = 0;

// Wind speed mapping
int windMap[2][32] = {
  {2000,1400,1000,600,500,400,320,280,240,220,200,180,170,160,150,140,130,120,110,100,90,80,70,60,50,40,38,36,34,32,30,28},
  {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,20,23,25,29,34,41,51,54,57,60,64,68,73}
};

// ------------------- Upload timing -------------------
unsigned long lastUploadTime = 0;
const unsigned long uploadInterval = 20000; // 20 seconds

// ------------------- ISR -------------------
void IRAM_ATTR anemoISR() { anemoCount++; }

void setup() {
  Serial.begin(115200);

  // Pins
  pinMode(HALL_RAIN, INPUT);
  pinMode(HALL_WIND_N, INPUT);
  pinMode(HALL_WIND_E, INPUT);
  pinMode(HALL_WIND_S, INPUT);
  pinMode(HALL_WIND_W, INPUT);
  pinMode(PHOTO_PIN, INPUT);
  pinMode(ANEMO_PIN, INPUT_PULLUP);

  attachInterrupt(digitalPinToInterrupt(ANEMO_PIN), anemoISR, RISING);

  // Init sensors
  dht.begin();
  if (!bmp.begin()) {
    Serial.println("BMP180/BMP085 not found");
  }

  // Connect WiFi
  WiFi.begin(ssid, pass);
  Serial.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected");

  ThingSpeak.begin(client);
}

void loop() {
  // --- Wind vane ---
  int hallStates[4] = {
    digitalRead(HALL_WIND_N),
    digitalRead(HALL_WIND_E),
    digitalRead(HALL_WIND_S),
    digitalRead(HALL_WIND_W)
  };

  for (int i = 0; i < 4; i++) {
    if (hallStates[i] == HIGH && lastHallState[i] == LOW) {
      currentWindDir = windDirections[i + 1];
    }
    lastHallState[i] = hallStates[i];
  }

  // --- Rainfall ---
  int rainState = digitalRead(HALL_RAIN);
  if (rainState == HIGH && lastRainState == LOW) {
    rainfallTotal += 10.0; // 10mm per trigger
  }
  lastRainState = rainState;

  // --- Upload every interval ---
  if (millis() - lastUploadTime >= uploadInterval) {
    lastUploadTime = millis();

    // Light sensor
    int light = analogRead(PHOTO_PIN);

    // DHT22
    float tempDHT = dht.readTemperature();
    float humid = dht.readHumidity();

    // BMP180
    float tempBMP = -999, pressure = -999;
    sensors_event_t event;
    bmp.getEvent(&event);
    if (event.pressure) {
      pressure = event.pressure;
      float t;
      bmp.getTemperature(&t);
      tempBMP = t;
    }

    // Wind speed
    int counter = anemoCount;
    anemoCount = 0; // reset for next measurement
    int ave = 2000;
    if (counter > 1) ave = 6000 / (counter - 1);
    if (ave < 28) ave = 28;
    int index = 0;
    while (ave < windMap[0][index]) index++;
    int windSpeed = windMap[1][index];

    // Convert wind direction to numeric code
    int windDirCode = 0; // 0 = unknown
    if(currentWindDir == "North") windDirCode = 1;
    else if(currentWindDir == "East") windDirCode = 2;
    else if(currentWindDir == "South") windDirCode = 3;
    else if(currentWindDir == "West") windDirCode = 4;

    // Print
    Serial.println("-------- Sensor Readings --------");
    Serial.printf("Light: %d\n", light);
    Serial.printf("Temp (DHT): %.2f C\n", tempDHT);
    Serial.printf("Humidity: %.2f %%\n", humid);
    Serial.printf("Pressure: %.2f hPa\n", pressure);
    Serial.printf("Temp (BMP180): %.2f C\n", tempBMP);
    Serial.printf("Wind Speed: %d km/h\n", windSpeed);
    Serial.printf("Rainfall: %.1f mm\n", rainfallTotal);
    Serial.printf("Wind Direction: %s (%d)\n", currentWindDir.c_str(), windDirCode);
    Serial.println("--------------------------------");

    // Upload to ThingSpeak
    ThingSpeak.setField(1, light);
    ThingSpeak.setField(2, tempDHT);
    ThingSpeak.setField(3, humid);
    ThingSpeak.setField(4, pressure);
    ThingSpeak.setField(5, windSpeed);
    ThingSpeak.setField(6, rainfallTotal);
    ThingSpeak.setField(7, windDirCode); // numeric wind direction

    int x = ThingSpeak.writeFields(myChannelNumber, myWriteAPIKey);
    if (x == 200) Serial.println("ThingSpeak update successful");
    else Serial.printf("ThingSpeak update failed, HTTP error: %d\n", x);
  }
}

