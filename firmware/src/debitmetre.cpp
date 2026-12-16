#include "debitmetre.h"

#include <Arduino.h>
#include <cmath>

namespace {

struct Capteur {
    volatile uint32_t impulsions;
    float impulsionsParLitre;
};

Capteur capteurs[] = {{0, 12.0f}, {0, 15.0f}};
portMUX_TYPE verrou = portMUX_INITIALIZER_UNLOCKED;

Capteur* capteurActif = nullptr;
float consigneLitres = 0.0f;
bool enCours = false;
bool initialise = false;

void ARDUINO_ISR_ATTR compterImpulsion(void* contexte) {
    auto* capteur = static_cast<Capteur*>(contexte);
    portENTER_CRITICAL_ISR(&verrou);
    ++capteur->impulsions;
    portEXIT_CRITICAL_ISR(&verrou);
}

}  // Fin du bloc privé

namespace Debitmetre {

void initialiser(uint8_t broche1, uint8_t broche2) {
    if (initialise || broche1 == broche2) {
        return;
    }

    pinMode(broche1, INPUT);
    pinMode(broche2, INPUT);
    attachInterruptArg(broche1, compterImpulsion, &capteurs[0], RISING);
    attachInterruptArg(broche2, compterImpulsion, &capteurs[1], RISING);
    initialise = true;
}

bool demarrer(uint8_t numeroCapteur, float volumeDesireLitres) {
    if (!initialise || enCours || numeroCapteur < 1 || numeroCapteur > 2 ||
        !std::isfinite(volumeDesireLitres) || volumeDesireLitres <= 0.0f) {
        return false;
    }

    capteurActif = &capteurs[numeroCapteur - 1];
    consigneLitres = volumeDesireLitres;

    portENTER_CRITICAL(&verrou);
    capteurActif->impulsions = 0;
    portEXIT_CRITICAL(&verrou);

    enCours = true;
    return true;
}

bool actualiser() {
    if (!enCours || volumeLitres() < consigneLitres) {
        return false;
    }

    enCours = false;
    return true;
}

void annuler() {
    enCours = false;
}

Mesure lireMesure() {
    if (capteurActif == nullptr) {
        return {0, 0.0f};
    }

    portENTER_CRITICAL(&verrou);
    const uint32_t total = capteurActif->impulsions;
    portEXIT_CRITICAL(&verrou);

    return {total, total / capteurActif->impulsionsParLitre};
}

float impulsionsParLitre() {
    return capteurActif != nullptr ? capteurActif->impulsionsParLitre : 0.0f;
}

float volumeLitres() {
    return lireMesure().volumeLitres;
}

}  // namespace Debitmetre

// f = 0.2*Q où f est le nombre d'impulsions par seconde et Q est le débit en L/min
// sauf que nous on veut pas Q mais un volume (L passés en une seconde)
// donc f = 0.2*V*60 = 12*V 
// et ainsi V = f/12 donne les litres passés pendant une seconde
// et pour le second debitmetre meme principe sauf que c'est f = 0.25*q donc ça donne V = f/15
