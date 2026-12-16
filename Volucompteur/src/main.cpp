#include <Arduino.h>
#include <LiquidCrystal_I2C.h>
#include <Wire.h>

// Adresse I2C de l'écran (0x27 ou 0x3F selon le module)
LiquidCrystal_I2C lcd(0x27, 16, 2);

// --- BROCHES DES BOUTONS ---
constexpr uint8_t BTN_VALID_PIN = 25; // Bouton rouge TRU 701258 (Valider / RAZ)
constexpr uint8_t BTN_PLUS_PIN = 33;  // Bouton Go Tronic 07556 (+ Débit)
constexpr uint8_t BTN_MINUS_PIN = 32; // Bouton Go Tronic 07555 (- Débit)

// --- PARAMÈTRES DE TEST ET PLAGES CAPTEURS ---
constexpr float FLOW_STEP_LMIN = 5.0f;
constexpr float DEFAULT_FLOW_LMIN = 50.0f;
constexpr float ZJ50_MIN_FLOW = 10.0f;
constexpr float ZJ50_MAX_FLOW = 200.0f;
constexpr float SUS50_MIN_FLOW = 60.0f;
constexpr float SUS50_MAX_FLOW = 1100.0f;

// --- TEMPORISATIONS BOUTONS (ms) ---
constexpr unsigned long DEBOUNCE_MS = 45;
constexpr unsigned long COMBO_WINDOW_MS = 80;
constexpr unsigned long HOLD_DELAY_MS = 500;
constexpr unsigned long REPEAT_RATE_MS = 150;
constexpr unsigned long LONG_PRESS_MS = 1500;

// --- ÉTAT DU SYSTÈME ---
bool isStainlessSensor = false;
float targetFlowLmin = DEFAULT_FLOW_LMIN;
bool isFlowValidated = false;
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

float getMinFlow() { return isStainlessSensor ? SUS50_MIN_FLOW : ZJ50_MIN_FLOW; }
float getMaxFlow() { return isStainlessSensor ? SUS50_MAX_FLOW : ZJ50_MAX_FLOW; }

void updateLcd() {
  char line1[17];
  char line2[17];

  // Ligne 1 : Capteur sélectionné + État (REGLAGE ou VALIDE)
  snprintf(line1, sizeof(line1), "%-6s [%s]",
           isStainlessSensor ? "SUS50" : "ZJ50",
           isFlowValidated ? "VALIDE " : "REGLAGE");

  // Ligne 2 : Consigne réglée + Dernière action (tronquée à 8 car. max)
  snprintf(line2, sizeof(line2), "C:%4.0fL %-8.8s", targetFlowLmin, lastAction);

  lcd.setCursor(0, 0);
  lcd.print(line1);
  lcd.setCursor(0, 1);
  lcd.print(line2);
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

void notifyLocked() {
  lastAction = "Bloque!";
  needLcdRefresh = true;
  Serial.println("[INFO] Reglage verrouille (appuie sur le bouton ROUGE pour "
                 "deverrouiller)");
}

void switchSensorModel() {
  if (isFlowValidated) {
    notifyLocked();
    return;
  }
  isStainlessSensor = !isStainlessSensor;
  targetFlowLmin = constrain(targetFlowLmin, getMinFlow(), getMaxFlow());
  lastAction = "Capteur";
  needLcdRefresh = true;
  Serial.printf("[COMBO -/+] Capteur actif : %s (plage %.0f-%.0f L/min | "
                "consigne %.0f L/min)\n",
                isStainlessSensor ? "ZJSUS-DN50 (Inox)" : "ZJ-DN50 (Noir)",
                getMinFlow(), getMaxFlow(), targetFlowLmin);
}

void adjustTargetFlow(float delta) {
  if (isFlowValidated) {
    notifyLocked();
    return;
  }
  targetFlowLmin = constrain(targetFlowLmin + delta, getMinFlow(), getMaxFlow());
  lastAction = (delta > 0) ? "Btn (+)" : "Btn (-)";
  needLcdRefresh = true;
  Serial.printf("[%s] Nouvelle consigne : %.0f L/min\n", lastAction,
                targetFlowLmin);
}

void toggleValidation() {
  isFlowValidated = !isFlowValidated;
  lastAction = isFlowValidated ? "Valide" : "Deverr.";
  needLcdRefresh = true;
  Serial.printf("[BOUTON ROUGE] Etat : %s | Consigne : %.0f L/min\n",
                isFlowValidated ? "VALIDE" : "REGLAGE", targetFlowLmin);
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
      adjustTargetFlow(pendingStepDir * FLOW_STEP_LMIN);
      pendingStepDir = 0;
    }
  }

  // Répétition continue en cas d'appui prolongé
  ButtonState *heldBtn = nullptr;
  float heldDelta = 0.0f;
  if (btnMinus.pressed) {
    heldBtn = &btnMinus;
    heldDelta = -FLOW_STEP_LMIN;
  } else if (btnPlus.pressed) {
    heldBtn = &btnPlus;
    heldDelta = +FLOW_STEP_LMIN;
  }

  if (heldBtn != nullptr &&
      (now - heldBtn->pressStartTime) >= HOLD_DELAY_MS &&
      (now - heldBtn->lastRepeatTime) >= REPEAT_RATE_MS) {
    heldBtn->lastRepeatTime = now;
    adjustTargetFlow(heldDelta);
  }
}

void handleValidButton(unsigned long now) {
  updateDebounce(btnValid, now);

  if (btnValid.justReleased && !btnValid.longPressHandled) {
    toggleValidation();
  } else if (btnValid.pressed && !btnValid.longPressHandled &&
             (now - btnValid.pressStartTime) >= LONG_PRESS_MS) {
    btnValid.longPressHandled = true;
    isFlowValidated = false;
    targetFlowLmin = constrain(DEFAULT_FLOW_LMIN, getMinFlow(), getMaxFlow());
    lastAction = "RAZ OK";
    needLcdRefresh = true;
    Serial.printf("[BOUTON ROUGE - APPUI LONG] Remise a zero (%.0f L/min, "
                  "REGLAGE)\n",
                  targetFlowLmin);
  }
}

void setup() {
  Serial.begin(115200);

  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Test Boutons/LCD");
  lcd.setCursor(0, 1);
  lcd.print("Demarrage...");

  pinMode(BTN_MINUS_PIN, INPUT_PULLUP);
  pinMode(BTN_PLUS_PIN, INPUT_PULLUP);
  pinMode(BTN_VALID_PIN, INPUT_PULLUP);

  delay(1000);
  Serial.println("\n=== TEST BOUTONS & ECRAN LCD PRET ===");
  updateLcd();
}

void loop() {
  unsigned long now = millis();

  handleStepButtons(now);
  handleValidButton(now);

  if (needLcdRefresh) {
    updateLcd();
  }
}