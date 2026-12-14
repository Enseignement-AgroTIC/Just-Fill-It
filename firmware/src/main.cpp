#include <Arduino.h>

constexpr int debit = 27;
constexpr float impulsionsParLitre = 12.0f;
// f = 0.2*Q où f est le nombre d'impulsions par seconde et Q est le débit en L/min
// sauf que nous on veut pas Q mais un volume (L passés en une seconde)
// donc f = 0.2*V*60 = 12*V 
// et ainsi V = f/12 donne les litres passés pendant une seconde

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
    pinMode(debit, INPUT);
    attachInterrupt(debit, compterImpulsion, RISING);
    Serial.println("LIRE pour afficher le volume");
}

void loop() {
    if (!Serial.available()) {
        return;
    }

    String commande = Serial.readStringUntil('\n');
    commande.trim();
    commande.toUpperCase();

    if (commande == "LIRE") {
        portENTER_CRITICAL(&verrou);
        const uint32_t total = impulsions;
        //total est le volume cumulé : quantité d'eau passée dans le debitmetre
        portEXIT_CRITICAL(&verrou);

        const float volumeLitres = total / impulsionsParLitre;

        Serial.print("Impulsions cumulees : ");
        Serial.println(total);
        Serial.print("Volume cumule (L) : ");
        Serial.println(volumeLitres, 2);
    } else if (commande.length() > 0) {
        Serial.println("Commande inconnue. Tape LIRE.");
    }
}