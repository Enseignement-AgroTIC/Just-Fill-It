#include <Arduino.h>
#include <LiquidCrystal_I2C.h>
#include <Wire.h>

#include "boutons.h"

namespace {

// Adresse I2C de l'écran (0x27 ou 0x3F selon le module)
LiquidCrystal_I2C lcd(0x27, 16, 2);

// --- BROCHES DES BOUTONS ---
constexpr uint8_t BTN_VALID_PIN = 23; // D25 est utilisé par le relais.
constexpr uint8_t BTN_PLUS_PIN = 33;  // Bouton Go Tronic 07556 (+ Volume)
constexpr uint8_t BTN_MINUS_PIN = 32; // Bouton Go Tronic 07555 (- Volume)

// Consigne exprimée en litres, par pas de 5 L.
constexpr float PAS_VOLUME_L = 5.0f;
constexpr float VOLUME_INITIAL_L = 50.0f;

// --- TEMPORISATIONS BOUTONS (ms) ---
constexpr unsigned long DEBOUNCE_MS = 45;
constexpr unsigned long COMBO_WINDOW_MS = 80;
constexpr unsigned long HOLD_DELAY_MS = 500;
constexpr unsigned long REPEAT_RATE_MS = 150;
constexpr unsigned long LONG_PRESS_MS = 1500;

// --- ÉTAT DU SYSTÈME ---
bool isStainlessSensor = false;
float consigneLitres = VOLUME_INITIAL_L;
float volumeMesureLitres = 0.0f;
Boutons::Etat etat = Boutons::Etat::Reglage;
Boutons::Action actionEnAttente = Boutons::Action::Aucune;
const char *lastAction = "Pret";
bool needLcdRefresh = true;

// --- GESTION ANTI-REBOND ET COMBO ---
struct ButtonState {
  uint8_t pin;
  bool lastReading;
  bool pressed;
  bool justPressed;
  bool justReleased;
  unsigned long lastDebounceTime;
  unsigned long pressStartTime;
  unsigned long lastRepeatTime;
  bool longPressHandled;
};

ButtonState btnMinus = {BTN_MINUS_PIN, false, false, false, false, 0, 0, 0, false};
ButtonState btnPlus = {BTN_PLUS_PIN, false, false, false, false, 0, 0, 0, false};
ButtonState btnValid = {BTN_VALID_PIN, false, false, false, false, 0, 0, 0, false};

int8_t pendingStepDir = 0; // -1 pour (-), +1 pour (+), 0 si aucun pas en attente
unsigned long pendingStepStartMs = 0;
bool comboLock = false;

void afficherLigne(uint8_t ligne, const char* texte) {
  char tampon[17];
  snprintf(tampon, sizeof(tampon), "%-16.16s", texte);
  lcd.setCursor(0, ligne);
  lcd.print(tampon);
}

void updateLcd() {
  const char* libelleEtat = "REGLAGE";
  if (etat == Boutons::Etat::Remplissage) {
    libelleEtat = "REMPLIT";
  } else if (etat == Boutons::Etat::Fermeture) {
    libelleEtat = "FERMETURE";
  }

  char ligne[40];
  snprintf(ligne, sizeof(ligne), "%-5s %s",
           isStainlessSensor ? "SUS50" : "ZJ50", libelleEtat);
  afficherLigne(0, ligne);

  if (etat == Boutons::Etat::Reglage) {
    snprintf(ligne, sizeof(ligne), "C:%.0fL %.8s", consigneLitres, lastAction);
  } else {
    snprintf(ligne, sizeof(ligne), "%.1f/%.0f L", volumeMesureLitres, consigneLitres);
  }
  afficherLigne(1, ligne);
  needLcdRefresh = false;
}

void updateDebounce(ButtonState &btn, unsigned long now) {
  bool reading = (digitalRead(btn.pin) == LOW); // Actif à l'état bas (INPUT_PULLUP)
  btn.justPressed = false;
  btn.justReleased = false;

  if (reading != btn.lastReading) {
    btn.lastDebounceTime = now;
  }

  if ((now - btn.lastDebounceTime) > DEBOUNCE_MS && reading != btn.pressed) {
    btn.pressed = reading;
    if (btn.pressed) {
      btn.justPressed = true;
      btn.pressStartTime = now;
      btn.lastRepeatTime = now;
      btn.longPressHandled = false;
    } else {
      btn.justReleased = true;
    }
  }

  btn.lastReading = reading;
}

void switchSensorModel() {
  if (etat != Boutons::Etat::Reglage) {
    return;
  }
  isStainlessSensor = !isStainlessSensor;
  lastAction = "Capteur";
  needLcdRefresh = true;
}

void ajusterConsigne(float delta) {
  if (etat != Boutons::Etat::Reglage) {
    return;
  }
  const float nouveauVolume = consigneLitres + delta;
  if (nouveauVolume < PAS_VOLUME_L) {
    return;
  }
  consigneLitres = nouveauVolume;
  lastAction = delta > 0 ? "+" : "-";
  needLcdRefresh = true;
}

void handleStepButtons(unsigned long now) {
  updateDebounce(btnMinus, now);
  updateDebounce(btnPlus, now);

  // Déverrouille le combo uniquement une fois les deux boutons relâchés
  if (comboLock) {
    if (!btnMinus.pressed && !btnPlus.pressed) {
      comboLock = false;
    }
    return;
  }

  // Détection d'appui simultané (- et +) : annule tout pas en attente
  if (btnMinus.pressed && btnPlus.pressed) {
    pendingStepDir = 0;
    comboLock = true;
    switchSensorModel();
    return;
  }

  // Nouvel appui simple : on attend brièvement pour laisser une chance au combo
  if (btnMinus.justPressed) {
    pendingStepDir = -1;
    pendingStepStartMs = now;
  } else if (btnPlus.justPressed) {
    pendingStepDir = +1;
    pendingStepStartMs = now;
  }

  // Exécution du pas simple (si relâché tôt ou fenêtre de combo écoulée)
  if (pendingStepDir != 0) {
    bool releasedEarly =
        (pendingStepDir < 0 && btnMinus.justReleased) ||
        (pendingStepDir > 0 && btnPlus.justReleased);
    if (releasedEarly || (now - pendingStepStartMs) >= COMBO_WINDOW_MS) {
      ajusterConsigne(pendingStepDir * PAS_VOLUME_L);
      pendingStepDir = 0;
    }
  }

  // Répétition continue en cas d'appui prolongé
  ButtonState *heldBtn = nullptr;
  float heldDelta = 0.0f;
  if (btnMinus.pressed) {
    heldBtn = &btnMinus;
    heldDelta = -PAS_VOLUME_L;
  } else if (btnPlus.pressed) {
    heldBtn = &btnPlus;
    heldDelta = +PAS_VOLUME_L;
  }

  if (heldBtn != nullptr &&
      (now - heldBtn->pressStartTime) >= HOLD_DELAY_MS &&
      (now - heldBtn->lastRepeatTime) >= REPEAT_RATE_MS) {
    heldBtn->lastRepeatTime = now;
    ajusterConsigne(heldDelta);
  }
}

void handleValidButton(unsigned long now) {
  updateDebounce(btnValid, now);

  if (btnValid.justPressed && etat != Boutons::Etat::Reglage) {
    btnValid.longPressHandled = true;
    if (etat == Boutons::Etat::Remplissage) {
      actionEnAttente = Boutons::Action::Arreter;
    }
  } else if (etat == Boutons::Etat::Reglage) {
    if (btnValid.justReleased && !btnValid.longPressHandled) {
      actionEnAttente = Boutons::Action::Demarrer;
    } else if (btnValid.pressed && !btnValid.longPressHandled &&
               now - btnValid.pressStartTime >= LONG_PRESS_MS) {
      btnValid.longPressHandled = true;
      consigneLitres = VOLUME_INITIAL_L;
      lastAction = "RAZ OK";
      needLcdRefresh = true;
    }
  }
}

}  // namespace

namespace Boutons {

void initialiser() {
  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();

  pinMode(BTN_MINUS_PIN, INPUT_PULLUP);
  pinMode(BTN_PLUS_PIN, INPUT_PULLUP);
  pinMode(BTN_VALID_PIN, INPUT_PULLUP);
  // Un bouton rouge déjà tenu au démarrage ne déclenche pas un départ au relâchement.
  btnValid.lastReading = btnValid.pressed = digitalRead(BTN_VALID_PIN) == LOW;
  btnValid.longPressHandled = btnValid.pressed;
  updateLcd();
}

Action actualiser() {
  const unsigned long now = millis();
  handleStepButtons(now);
  handleValidButton(now);
  if (needLcdRefresh) {
    updateLcd();
  }

  const Action action = actionEnAttente;
  actionEnAttente = Action::Aucune;
  return action;
}

uint8_t capteurChoisi() {
  return isStainlessSensor ? 2 : 1;
}

float volumeConsigneLitres() {
  return consigneLitres;
}

void afficherEtat(Etat nouveauEtat) {
  etat = nouveauEtat;
  if (etat == Etat::Reglage) {
    lastAction = "Pret";
  }
  needLcdRefresh = true;
}

void afficherVolume(float litres) {
  volumeMesureLitres = litres;
  if (etat != Etat::Reglage) {
    needLcdRefresh = true;
  }
}

}  // namespace Boutons
