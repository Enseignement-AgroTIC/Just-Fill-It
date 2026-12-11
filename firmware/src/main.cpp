#include <Arduino.h>

constexpr int brocheDebit = 27;
volatile uint32_t impulsions = 0;
portMUX_TYPE verrou = portMUX_INITIALIZER_UNLOCKED;

void ARDUINO_ISR_ATTR compterImpulsion() {
    portENTER_CRITICAL_ISR(&verrou);
    ++impulsions;
    portEXIT_CRITICAL_ISR(&verrou);
}

void setup() {
    Serial.begin(115200);
    Serial.setTimeout(100);
    pinMode(brocheDebit, INPUT);
    attachInterrupt(brocheDebit, compterImpulsion, RISING);
    Serial.println("Pret. Tape PING ou LIRE.");
}

void loop() {
    if (!Serial.available()) {
        return;
    }

    String commande = Serial.readStringUntil('\n');
    commande.trim();
    commande.toUpperCase();

    if (commande == "PING") {
        Serial.println("PONG");
    } else if (commande == "LIRE") {
        portENTER_CRITICAL(&verrou);
        const uint32_t total = impulsions;
        portEXIT_CRITICAL(&verrou);

        Serial.print("Impulsions cumulees : ");
        Serial.println(total);
    } else if (commande.length() > 0) {
        Serial.println("Commande inconnue. Tape PING ou LIRE.");
    }
}