
#include <Arduino.h>

// ======================================
// ESP32 UART RECEIVER CONFIGURATION
// ======================================

#define RXD2 16
#define TXD2 17

HardwareSerial ECU(2);

// ======================================
// RECEIVED SENSOR DATA
// ======================================

float temperature = 0.0;
float batteryVoltage = 0.0;

int sensorFault = 0;
int tempFault = 0;
int batteryLowFault = 0;
int batteryHighFault = 0;

String receivedData = "";

// ======================================
// SETUP
// ======================================

void setup() {

  Serial.begin(115200);

  ECU.begin(115200, SERIAL_8N1, RXD2, TXD2);

  Serial.println();
  Serial.println("================================");
  Serial.println(" AUTOMOTIVE ECU RECEIVER");
  Serial.println(" ESP32 UART COMMUNICATION");
  Serial.println("================================");

  Serial.println("Waiting for ECU data...");
}

// ======================================
// PROCESS RECEIVED DATA
// ======================================

void processData(String data) {

  float temp;
  float battery;

  int sFault;
  int tFault;
  int lowFault;
  int highFault;

  int result = sscanf(
    data.c_str(),
    "%f,%f,%d,%d,%d,%d",
    &temp,
    &battery,
    &sFault,
    &tFault,
    &lowFault,
    &highFault
  );

  if (result == 6) {

    temperature = temp;
    batteryVoltage = battery;

    sensorFault = sFault;
    tempFault = tFault;
    batteryLowFault = lowFault;
    batteryHighFault = highFault;

    displayData();

  } else {

    Serial.println("Invalid data packet received!");

  }
}

// ======================================
// DISPLAY RECEIVED INFORMATION
// ======================================

void displayData() {

  Serial.println();
  Serial.println("========== VEHICLE DATA ==========");

  Serial.print("Temperature: ");
  Serial.print(temperature);
  Serial.println(" °C");

  Serial.print("Battery Voltage: ");
  Serial.print(batteryVoltage);
  Serial.println(" V");

  Serial.println("---------- FAULT STATUS ----------");

  if (sensorFault || tempFault ||
      batteryLowFault || batteryHighFault) {

    Serial.println("WARNING: VEHICLE FAULT DETECTED");

  } else {

    Serial.println("VEHICLE STATUS: NORMAL");

  }

  if (sensorFault)
    Serial.println("FAULT: Temperature Sensor");

  if (tempFault)
    Serial.println("FAULT: High Temperature");

  if (batteryLowFault)
    Serial.println("FAULT: Low Battery Voltage");

  if (batteryHighFault)
    Serial.println("FAULT: High Battery Voltage");

  Serial.println("==================================");
}

// ======================================
// MAIN LOOP
// ======================================

void loop() {

  while (ECU.available()) {

    char incomingChar = ECU.read();

    if (incomingChar == '\n') {

      receivedData.trim();

      if (receivedData.length() > 0) {
        processData(receivedData);
      }

      receivedData = "";

    } else if (incomingChar != '\r') {

      if (receivedData.length() < 100) {
        receivedData += incomingChar;
      } else {
        receivedData = "";
        Serial.println("Packet too long. Discarded.");
      }

    }
  }
}
