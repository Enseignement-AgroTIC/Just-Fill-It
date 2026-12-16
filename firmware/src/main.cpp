#include <Arduino.h>
#include <cstring>

#include "debitmetre.h"
#include "electrovanne.h"

namespace {

constexpr uint8_t numeroCapteur = 2;
constexpr float volumeConsigneLitres = 20000.0f;
constexpr unsigned long delaiSansImpulsionMs = 10000;
constexpr unsigned long intervalleAffichageMs = 500;
constexpr unsigned long dureeSuiviFermetureMs = 5000;
constexpr unsigned long intervalleSuiviFermetureMs = 1000;

bool remplissageEnCours = false;
unsigned long derniereImpulsionMs = 0;
uint32_t derniereValeurCompteur = 0;

struct Releve {
    unsigned long instantMs;
    uint32_t impulsions;
};

struct SuiviFermeture {
    bool actif = false;
    Releve debut{};
    Releve dernierReleve{};
};

SuiviFermeture suiviFermeture;
Releve dernierAffichage{};

float calculerDebit(uint32_t impulsions, unsigned long dureeMs) {
    const float coefficient = Debitmetre::impulsionsParLitre();
    if (dureeMs == 0 || coefficient <= 0.0f) {
        return 0.0f;
    }

    return impulsions * 60000.0f / (coefficient * dureeMs);
}

void arreterRemplissage(const char* message) {
    if (remplissageEnCours) {
        const auto mesure = Debitmetre::lireMesure();
        suiviFermeture.actif = true;
        suiviFermeture.debut = {millis(), mesure.impulsions};
        suiviFermeture.dernierReleve = suiviFermeture.debut;
    }

    electrovanne::fermer();
    Debitmetre::annuler();
    remplissageEnCours = false;
    Serial.println(message);
}

void afficherSuiviFermeture(unsigned long maintenant, uint32_t impulsions) {
    const unsigned long ecouleMs = maintenant - suiviFermeture.debut.instantMs;
    const unsigned long intervalleMs = maintenant - suiviFermeture.dernierReleve.instantMs;
    if (intervalleMs < intervalleSuiviFermetureMs && ecouleMs < dureeSuiviFermetureMs) {
        return;
    }

    const uint32_t impulsionsApres = impulsions - suiviFermeture.debut.impulsions;
    const uint32_t impulsionsIntervalle = impulsions - suiviFermeture.dernierReleve.impulsions;
    const float volumeAjoute = impulsionsApres / Debitmetre::impulsionsParLitre();
    const float debitIntervalle = calculerDebit(impulsionsIntervalle, intervalleMs);

    Serial.print("Depuis ordre de fermeture (s) : ");
    Serial.print(ecouleMs / 1000.0f, 2);
    Serial.print(" | Impulsions (+) : ");
    Serial.print(impulsionsIntervalle);
    Serial.print(" | Debit moyen (L/min) : ");
    Serial.print(debitIntervalle, 2);
    Serial.print(" | Volume ajoute (L) : ");
    Serial.println(volumeAjoute, 3);

    suiviFermeture.dernierReleve = {maintenant, impulsions};
    dernierAffichage = suiviFermeture.dernierReleve;

    if (ecouleMs >= dureeSuiviFermetureMs) {
        Serial.print("Bilan apres ordre de fermeture | Impulsions (+) : ");
        Serial.print(impulsionsApres);
        Serial.print(" | Volume ajoute (L) : ");
        Serial.print(volumeAjoute, 3);
        Serial.print(" | Debit moyen (L/min) : ");
        Serial.println(calculerDebit(impulsionsApres, ecouleMs), 2);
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
        dernierAffichage = {derniereImpulsionMs, 0};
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
        afficherSuiviFermeture(millis(), mesure.impulsions);
        return;
    }

    const unsigned long intervalleMs = maintenant - dernierAffichage.instantMs;
    if ((remplissageEnCours || mesure.impulsions != dernierAffichage.impulsions) &&
        intervalleMs >= intervalleAffichageMs) {
        const uint32_t impulsionsIntervalle = mesure.impulsions - dernierAffichage.impulsions;
        const float debit = calculerDebit(impulsionsIntervalle, intervalleMs);
        dernierAffichage = {maintenant, mesure.impulsions};

        Serial.print("Impulsions totales : ");
        Serial.print(mesure.impulsions);
        Serial.print(" | Impulsions (+) : ");
        Serial.print(impulsionsIntervalle);
        Serial.print(" | Volume (L) : ");
        Serial.print(mesure.volumeLitres, 2);
        Serial.print(" | Debit moyen (L/min) : ");
        Serial.println(debit, 2);
    }
}
