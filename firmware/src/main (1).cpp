#include <Arduino.h>
#include <cstring>

#include "debitmetre.h"
#include "electrovanne.h"

namespace {

constexpr uint8_t numeroCapteur = 1;
constexpr float volumeConsigneLitres = 50.0f;
constexpr unsigned long delaiSansImpulsionMs = 10000;
constexpr unsigned long intervalleAffichageMs = 500;
constexpr unsigned long dureeSuiviFermetureMs = 5000;
constexpr unsigned long intervalleSuiviFermetureMs = 1000;

bool remplissageEnCours = false;
unsigned long derniereImpulsionMs = 0;
uint32_t derniereValeurCompteur = 0;

struct SuiviFermeture {
    bool actif = false;
    unsigned long debutMs = 0;
    unsigned long dernierReleveMs = 0;
    float volumeInitialLitres = 0.0f;
    float dernierVolumeLitres = 0.0f;
};

SuiviFermeture suiviFermeture;

void arreterRemplissage(const char* message) {
    if (remplissageEnCours) {
        const float volume = Debitmetre::volumeLitres();
        const unsigned long maintenant = millis();
        suiviFermeture.actif = true;
        suiviFermeture.debutMs = maintenant;
        suiviFermeture.dernierReleveMs = maintenant;
        suiviFermeture.volumeInitialLitres = volume;
        suiviFermeture.dernierVolumeLitres = volume;
    }

    electrovanne::fermer();
    Debitmetre::annuler();
    remplissageEnCours = false;
    Serial.println(message);
}

void afficherSuiviFermeture(unsigned long maintenant, float volumeLitres) {
    const unsigned long ecouleMs = maintenant - suiviFermeture.debutMs;
    const unsigned long intervalleMs = maintenant - suiviFermeture.dernierReleveMs;
    if (intervalleMs < intervalleSuiviFermetureMs && ecouleMs < dureeSuiviFermetureMs) {
        return;
    }

    const float volumeApresFermeture = volumeLitres - suiviFermeture.volumeInitialLitres;
    const float volumeIntervalle = volumeLitres - suiviFermeture.dernierVolumeLitres;
    const float debitIntervalle = volumeIntervalle * 60000.0f / intervalleMs;

    Serial.print("Depuis ordre de fermeture (s) : ");
    Serial.print(ecouleMs / 1000.0f, 2);
    Serial.print(" | Debit moyen sur intervalle (L/min) : ");
    Serial.print(debitIntervalle, 2);
    Serial.print(" | Volume ajoute (L) : ");
    Serial.println(volumeApresFermeture, 3);

    suiviFermeture.dernierReleveMs = maintenant;
    suiviFermeture.dernierVolumeLitres = volumeLitres;

    if (ecouleMs >= dureeSuiviFermetureMs) {
        const float debitMoyen = volumeApresFermeture * 60000.0f / ecouleMs;
        Serial.print("Bilan apres ordre de fermeture | Volume ajoute (L) : ");
        Serial.print(volumeApresFermeture, 3);
        Serial.print(" | Debit moyen (L/min) : ");
        Serial.println(debitMoyen, 2);
        suiviFermeture.actif = false;
    }
}

void traiterCommande(const char* commande) {
    if (std::strcmp(commande, "STOP") == 0) {
        arreterRemplissage("STOP : fermeture commandee.");
    } else if (std::strcmp(commande, "START") == 0) {
        if (suiviFermeture.actif) {
            Serial.println("Attends la fin du suivi de fermeture avant START.");
            return;
        }

        if (remplissageEnCours ||
            !Debitmetre::demarrer(numeroCapteur, volumeConsigneLitres)) {
            Serial.println("Depart refuse.");
            return;
        }

        derniereImpulsionMs = millis();
        derniereValeurCompteur = 0;
        remplissageEnCours = true;
        electrovanne::ouvrir();
        Serial.print("START recu. Ouverture commandee. Consigne (L) : ");
        Serial.println(volumeConsigneLitres, 2);
    } else if (commande[0] != '\0') {
        Serial.println("Commandes disponibles : START ou STOP.");
    }
}

void lireCommandeSerie() {
    static char commande[6];
    static size_t longueur = 0;
    static bool tropLongue = false;

    const int caractere = Serial.read();
    if (caractere == -1) {
        return;
    }

    if (caractere == '\n' || caractere == '\r') {
        if (!tropLongue && longueur > 0) {
            commande[longueur] = '\0';
            traiterCommande(commande);
        }
        longueur = 0;
        tropLongue = false;
        return;
    }

    if (longueur < sizeof(commande) - 1) {
        commande[longueur++] = static_cast<char>(caractere);
    } else {
        tropLongue = true;
    }
}

}  // namespace

void setup() {
    electrovanne::initialiser();
    Serial.begin(115200);
    Debitmetre::initialiser(27, 26);
    Serial.println("En attente. Tape START puis Entree pour ouvrir, ou STOP pour fermer.");
}

void loop() {
    lireCommandeSerie();
    const unsigned long maintenant = millis();

    if (Debitmetre::actualiser()) {
        arreterRemplissage("Volume atteint : fermeture commandee.");
    }

    const Debitmetre::Mesure mesure = Debitmetre::lireMesure();

    if (remplissageEnCours) {
        if (mesure.impulsions != derniereValeurCompteur) {
            derniereValeurCompteur = mesure.impulsions;
            derniereImpulsionMs = maintenant;
        } else if (maintenant - derniereImpulsionMs >= delaiSansImpulsionMs) {
            arreterRemplissage("Aucune impulsion depuis 10 s : fermeture commandee.");
        }
    }

    if (suiviFermeture.actif) {
        afficherSuiviFermeture(millis(), mesure.volumeLitres);
        return;
    }

    static unsigned long dernierAffichageMs = 0;
    static uint32_t dernierCompteurAffiche = 0;
    if ((remplissageEnCours || mesure.impulsions != dernierCompteurAffiche) &&
        maintenant - dernierAffichageMs >= intervalleAffichageMs) {
        dernierAffichageMs = maintenant;
        dernierCompteurAffiche = mesure.impulsions;
        Serial.print("Impulsions : ");
        Serial.print(mesure.impulsions);
        Serial.print(" | Volume (L) : ");
        Serial.println(mesure.volumeLitres, 2);
    }
}
