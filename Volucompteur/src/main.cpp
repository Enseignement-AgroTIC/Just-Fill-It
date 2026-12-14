#include <Arduino.h>

// Broche de lecture du signal (GPIO 27)
constexpr uint8_t FLOW_SENSOR_PIN = 27;

// Facteurs de calibration (Fréquence Hz = facteur * Débit L/min)
constexpr float FACTOR_ZJ_DN50 = 0.20f;    // Noir (10 - 200 L/min)  -> 12 imp/L
constexpr float FACTOR_ZJSUS_DN50 = 0.25f; // Inox (60 - 1100 L/min) -> 15 imp/L

// Variables de comptage sécurisées pour interruption ESP32
volatile uint32_t pulseCount = 0;
portMUX_TYPE timerMux = portMUX_INITIALIZER_UNLOCKED;

// État courant de la mesure
float activeFactor = FACTOR_ZJ_DN50;
const char *activeSensorName = "ZJ-DN50 (Noir | 10-200 L/min)";
uint32_t totalPulses = 0;
unsigned long lastMeasureTime = 0;

// Routine d'interruption exécutée en RAM à chaque front descendant
void IRAM_ATTR onFlowPulse() {
  portENTER_CRITICAL_ISR(&timerMux);
  pulseCount++;
  portEXIT_CRITICAL_ISR(&timerMux);
}

void printHelp() {
  Serial.println("\n=== COMMANDES DISPONIBLES ===");
  Serial.println(
      "  [1] Selectionner ZJ-DN50    (Noir, facteur 0.20, 12 imp/L)");
  Serial.println(
      "  [2] Selectionner ZJSUS-DN50 (Inox, facteur 0.25, 15 imp/L)");
  Serial.println("  [r] Remettre a zero le volume cumule");
  Serial.println("=============================\n");
}

void handleSerialCommands() {
  while (Serial.available() > 0) {
    char cmd = Serial.read();
    if (cmd == '1') {
      activeFactor = FACTOR_ZJ_DN50;
      activeSensorName = "ZJ-DN50 (Noir | 10-200 L/min)";
      Serial.println(">> Capteur actif : ZJ-DN50 (facteur = 0.20)");
    } else if (cmd == '2') {
      activeFactor = FACTOR_ZJSUS_DN50;
      activeSensorName = "ZJSUS-DN50 (Inox | 60-1100 L/min)";
      Serial.println(">> Capteur actif : ZJSUS-DN50 (facteur = 0.25)");
    } else if (cmd == 'r' || cmd == 'R') {
      totalPulses = 0;
      Serial.println(">> Compteur de volume remis a zero.");
    } else if (cmd == 'h' || cmd == '?') {
      printHelp();
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(FLOW_SENSOR_PIN, INPUT);
  attachInterrupt(digitalPinToInterrupt(FLOW_SENSOR_PIN), onFlowPulse, FALLING);

  Serial.println("\nInitialisation du banc de test debitmetres...");
  printHelp();
  Serial.print("Mode initial : ");
  Serial.println(activeSensorName);

  lastMeasureTime = millis();
}

void loop() {
  handleSerialCommands();

  unsigned long currentTime = millis();
  unsigned long elapsedMs = currentTime - lastMeasureTime;

  // Relevé toutes les 1000 ms (1 seconde)
  if (elapsedMs >= 1000) {
    uint32_t currentPulses = 0;

    // Lecture et remise à zéro atomique du compteur d'impulsions
    portENTER_CRITICAL(&timerMux);
    currentPulses = pulseCount;
    pulseCount = 0;
    portEXIT_CRITICAL(&timerMux);

    lastMeasureTime = currentTime;
    totalPulses += currentPulses;

    // Calculs
    float elapsedSec = elapsedMs / 1000.0f;
    float frequencyHz = currentPulses / elapsedSec;
    float flowRateLmin = frequencyHz / activeFactor;
    float flowRateM3h = (flowRateLmin * 60.0f) / 1000.0f;

    // Nombre d'impulsions par litre = activeFactor * 60
    float pulsesPerLiter = activeFactor * 60.0f;
    float totalVolumeLiters = totalPulses / pulsesPerLiter;

    // Affichage formaté sur le moniteur série
    Serial.printf("[%s] Impulsions/s: %4u | Freq: %6.2f Hz | Debit: %7.2f "
                  "L/min (%5.2f m3/h) | Volume cumule: %7.3f L\n",
                  (activeFactor == FACTOR_ZJ_DN50) ? "ZJ-DN50" : "ZJSUS-DN50",
                  currentPulses, frequencyHz, flowRateLmin, flowRateM3h,
                  totalVolumeLiters);
  }
}