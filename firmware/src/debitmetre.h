#pragma once

#include <stdint.h>

namespace Debitmetre {

// À appeler une seule fois dans setup(), avec les deux GPIO de signal.
void initialiser(uint8_t broche1, uint8_t broche2);

// À appeler avant d'ouvrir la vanne. Le choix reste fixé pendant le cycle.
bool demarrer(uint8_t numeroCapteur, float volumeDesireLitres);

// À appeler à chaque tour de loop(). Renvoie true une fois par cycle.
bool actualiser();

// Termine la mesure sur arrêt manuel ou absence de débit.
void annuler();


struct Mesure {
    uint32_t impulsions;
    float volumeLitres;
};

Mesure lireMesure();

// Coefficient du capteur sélectionné, ou 0 avant le premier départ.
float impulsionsParLitre();


// Volume mesuré depuis le début du dernier remplissage.
float volumeLitres();

}  // namespace Debitmetre
