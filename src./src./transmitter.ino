
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Preferences.h>
#include <math.h>

// ============== PIN CONFIGURATION ==============
#define TEMP_PIN 4
#define BATTERY_PIN 34
#define RED_LED 19
#define GREEN_LED 18

// ============== SENSOR OBJECTS ==============
OneWire oneWire(TEMP_PIN);
DallasTemperature tempSensor(&oneWire);
Preferences prefs;

// ============== THRESHOLDS ==============
const float TEMP_LIMIT = 100.0;
const float BATTERY_LOW = 11.5;
const float BATTERY_HIGH = 14.8;
const float MAX_BATTERY_VOLTAGE = 16.0;

// ============== HISTORY CONFIGURATION ==============
const int MAX_HISTORY = 20;

// ============== SENSOR DATA ==============
float temperature = NAN;
float batteryVoltage = 0.0;
int adcValue = 0;

// ============== FAULT FLAGS ==============
bool sensorFault = false;
bool temperatureFault = false;
bool batteryLowFault = false;
bool batteryHighFault = false;
bool anyFault = false;

// ============== DTC STRUCTURE ==============
struct DTC {
  const char* code;
  const char* description;
  bool active;
  bool previouslyActive;
};

DTC faults[] = {
  {"ECU-T001", "Engine temperature HIGH", false, false},
  {"ECU-B001", "Battery voltage LOW", false, false},
  {"ECU-B002", "Battery voltage HIGH", false, false},
  {"ECU-S001", "Temperature sensor FAILURE", false, false}
};

const int FAULT_COUNT = sizeof(faults) / sizeof(faults[0]);

// ============== HISTORY RECORD ==============
struct FaultRecord {
  uint32_t eventNumber;
  char code[10];
  uint8_t eventType;  // 1 = ACTIVE, 0 = CLEARED
  float temperature;
  float batteryVoltage;
};

// ============== SAVE FAULT EVENT ==============
void saveFaultEvent(int index, bool isActive) {

  FaultRecord record;

  uint32_t total = prefs.getUInt("total", 0);

  record.eventNumber = total + 1;

  strncpy(record.code, faults[index].code,
          sizeof(record.code) - 1);
  record.code[sizeof(record.code) - 1] = '\0';

  record.eventType = isActive ? 1 : 0;
  record.temperature = temperature;
  record.batteryVoltage = batteryVoltage;

  // Circular buffer position
  int slot = total % MAX_HISTORY;

  char key[8];
  snprintf(key, sizeof(key), "rec%d", slot);

  size_t saved = prefs.putBytes(
    key, &record, sizeof(record)
  );

  if (saved == sizeof(record)) {
    prefs.putUInt("total", total + 1);

    Serial.print("SAVED TO FLASH: ");
    Serial.println(record.code);
  } else {
    Serial.println("ERROR: Could not save fault event");
  }
}

// ============== READ SENSOR DATA ==============
void readSensors() {

  tempSensor.requestTemperatures();
  temperature = tempSensor.getTempCByIndex(0);

  adcValue = analogRead(BATTERY_PIN);

  batteryVoltage =
    (adcValue / 4095.0f) * MAX_BATTERY_VOLTAGE;
}

// ============== ECU FAULT DETECTION ==============
void processECU() {

  sensorFault =
    (temperature == DEVICE_DISCONNECTED_C ||
     isnan(temperature) ||
     temperature < -55.0 ||
     temperature > 125.0);

  temperatureFault =
    (!sensorFault && temperature > TEMP_LIMIT);

  batteryLowFault =
    (batteryVoltage < BATTERY_LOW);

  batteryHighFault =
    (batteryVoltage >= BATTERY_HIGH);

  anyFault =
    sensorFault ||
    temperatureFault ||
    batteryLowFault ||
    batteryHighFault;
}

// ============== UPDATE DTC AND HISTORY ==============
void updateDTCs() {

  bool currentStatus[FAULT_COUNT] = {
    temperatureFault,
    batteryLowFault,
    batteryHighFault,
    sensorFault
  };

  for (int i = 0; i < FAULT_COUNT; i++) {

    faults[i].active = currentStatus[i];

    // New fault detected
    if (faults[i].active &&
        !faults[i].previouslyActive) {

      Serial.print("NEW FAULT: ");
      Serial.println(faults[i].code);

      saveFaultEvent(i, true);
    }

    // Fault has been cleared
    if (!faults[i].active &&
        faults[i].previouslyActive) {

      Serial.print("FAULT CLEARED: ");
      Serial.println(faults[i].code);

      saveFaultEvent(i, false);
    }

    // Save current active status
    if (faults[i].active != faults[i].previouslyActive) {
      prefs.putBool(
        i == 0 ? "act0" :
        i == 1 ? "act1" :
        i == 2 ? "act2" : "act3",
        faults[i].active
      );
    }

    faults[i].previouslyActive = faults[i].active;
  }
}

// ============== LED CONTROL ==============
void updateOutputs() {

  digitalWrite(RED_LED, anyFault ? HIGH : LOW);
  digitalWrite(GREEN_LED, anyFault ? LOW : HIGH);
}

// ============== DISPLAY CURRENT STATUS ==============
void printDiagnostics() {

  Serial.println("\n========== ECU REPORT ==========");

  if (sensorFault) {
    Serial.println("Temperature: SENSOR ERROR");
  } else {
    Serial.print("Temperature: ");
    Serial.print(temperature);
    Serial.println(" C");
  }

  Serial.print("ADC value: ");
  Serial.println(adcValue);

  Serial.print("Battery voltage: ");
  Serial.print(batteryVoltage);
  Serial.println(" V");

  Serial.println("\n--- ACTIVE DTCs ---");

  bool foundFault = false;

  for (int i = 0; i < FAULT_COUNT; i++) {

    if (faults[i].active) {

      Serial.print("DTC: ");
      Serial.println(faults[i].code);

      Serial.print("Description: ");
      Serial.println(faults[i].description);

      Serial.println("Status: ACTIVE");
      foundFault = true;
    }
  }

  if (!foundFault) {
    Serial.println("No active DTCs");
  }

  Serial.print("\nECU STATUS: ");
  Serial.println(anyFault ? "FAULT DETECTED" : "NORMAL");

  Serial.println("================================");
}

// ============== DISPLAY SAVED HISTORY ==============
void printFaultHistory() {

  Serial.println("\n====== PERSISTENT FAULT HISTORY ======");

  uint32_t total = prefs.getUInt("total", 0);

  int count = total < MAX_HISTORY ?
              total : MAX_HISTORY;

  if (count == 0) {
    Serial.println("No fault history available.");
    Serial.println("======================================");
    return;
  }

  uint32_t firstEvent = total - count + 1;

  for (uint32_t event = firstEvent;
       event <= total; event++) {

    int slot = (event - 1) % MAX_HISTORY;

    char key[8];
    snprintf(key, sizeof(key), "rec%d", slot);

    FaultRecord record;

    size_t readSize = prefs.getBytes(
      key, &record, sizeof(record)
    );

    if (readSize != sizeof(record)) {
      Serial.println("History record read error");
      continue;
    }

    Serial.print("\nEvent Number: ");
    Serial.println(record.eventNumber);

    Serial.print("DTC: ");
    Serial.println(record.code);

    Serial.print("Event: ");
    Serial.println(
      record.eventType == 1 ? "ACTIVE" : "CLEARED"
    );

    Serial.print("Temperature: ");
    if (isnan(record.temperature)) {
      Serial.println("INVALID");
    } else {
      Serial.print(record.temperature);
      Serial.println(" C");
    }

    Serial.print("Battery: ");
    Serial.print(record.batteryVoltage);
    Serial.println(" V");

    Serial.println("--------------------------");
  }

  Serial.println("======================================");
}

// ============== SETUP ==============
void setup() {

  Serial.begin(115200);

  pinMode(RED_LED, OUTPUT);
  pinMode(GREEN_LED, OUTPUT);

  digitalWrite(RED_LED, LOW);
  digitalWrite(GREEN_LED, LOW);

  tempSensor.begin();

  analogReadResolution(12);
  analogSetPinAttenuation(BATTERY_PIN, ADC_11db);

  // Open ESP32 non-volatile storage
  if (!prefs.begin("ecu_diag", false)) {
    Serial.println("ERROR: Preferences initialization failed");
    while (true) {
      delay(1000);
    }
  }

  // Restore previously saved active states
  for (int i = 0; i < FAULT_COUNT; i++) {

    faults[i].previouslyActive = prefs.getBool(
      i == 0 ? "act0" :
      i == 1 ? "act1" :
      i == 2 ? "act2" : "act3",
      false
    );
  }

  Serial.println("\nAUTOMOTIVE ECU DIAGNOSTIC SYSTEM");
  Serial.println("Stage 2.2: Persistent Fault History");

  printFaultHistory();
}

// ============== MAIN LOOP ==============
void loop() {

  readSensors();

  processECU();

  updateDTCs();

  updateOutputs();

  printDiagnostics();

  // Type h in Serial Monitor to view saved history
  if (Serial.available()) {

    char command = Serial.read();

    if (command == 'h' || command == 'H') {
      printFaultHistory();
    }
  }

  delay(1000);
}
