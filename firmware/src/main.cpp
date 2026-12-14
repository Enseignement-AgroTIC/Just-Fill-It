#include <Arduino.h>
#include "debitmetre.h"

void setup() {
    Serial.begin(115200);

    Debitmetre::initialiser(27, 26);  // Capteur 1 sur D27, capteur 2 sur D26
    Debitmetre::demarrer(1, 2.0f);   // Capteur 1 ou 2, consigne de volume en L
}

void loop() {
    if (Debitmetre::actualiser()) {
        Serial.print("Volume atteint : ");
        Serial.print(Debitmetre::volumeLitres(), 2);
        Serial.println(" L. Demande de fermeture.");
    }
}