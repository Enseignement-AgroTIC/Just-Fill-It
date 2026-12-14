#include <Arduino.h>
#include "electrovanne.h"

const int PIN_RELAIS = 25;
const bool ACTIVE_LOW = true;  // la plupart des modules relais collent à LOW

void ouvrir() { digitalWrite(PIN_RELAIS, ACTIVE_LOW ? LOW : HIGH); }
void fermer() { digitalWrite(PIN_RELAIS, ACTIVE_LOW ? HIGH : LOW); }

void setup() {
  fermer();                      // on fixe l'état avant de configurer la broche
  pinMode(PIN_RELAIS, OUTPUT);
}

void loop() {
    if (electrovanne::start()==true){
        ouvrir();
}
    if (electrovanne::volumeLitres() >= electrovanne::volumeDesireLitres()) {
        fermer();
}
  ouvrir();
}
