#pragma once

#include <stdint.h>

namespace Boutons {

enum class Action { Aucune, Demarrer, Arreter };
enum class Etat { Reglage, Remplissage, Fermeture };

void initialiser();
Action actualiser();
uint8_t capteurChoisi();
float volumeConsigneLitres();
void afficherEtat(Etat nouvelEtat);
void afficherVolume(float litres);

}  // namespace Boutons
