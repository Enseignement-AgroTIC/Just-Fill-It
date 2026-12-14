#include <Arduino.h>
#include "debitmetre.h"

void setup() {
    Serial.begin(115200);
    Serial.println("TEST AFFICHAGE EN DIRECT");

    Debitmetre::initialiser(27, 26);

    if (!Debitmetre::demarrer(1, 20.0f)) {
        Serial.println("Le demarrage de la mesure a ete refuse.");
    }
}

void loop() {
    if (Debitmetre::actualiser()) {
        Serial.println("Volume atteint. Demande de fermeture.");
    }

    static unsigned long dernierAffichage = 0;
    const unsigned long maintenant = millis();

    if (maintenant - dernierAffichage >= 500) {
        dernierAffichage = maintenant;

        const Debitmetre::Mesure mesure = Debitmetre::lireMesure();

        Serial.print("Impulsions : ");
        Serial.print(mesure.impulsions);
        Serial.print(" | Volume : ");
        Serial.print(mesure.volumeLitres, 2);
        Serial.println(" L");
    }
}