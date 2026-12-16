# Just-Fill-It

# 💧 Remplisseur à volume programmable (ESP32)

Contrôleur de remplissage basé sur un **ESP32** : l'utilisateur règle un volume cible en litres, lance le cycle, et le système ouvre une **électrovanne** jusqu'à ce que le volume mesuré par un **débitmètre à impulsions** atteigne la consigne. L'ensemble se pilote avec trois boutons et un écran LCD, ou via le moniteur série.

## Sommaire

- [Fonctionnalités](#fonctionnalités)
- [Matériel](#matériel)
- [Câblage](#câblage)
- [Structure du projet](#structure-du-projet)
- [Compilation et téléversement](#compilation-et-téléversement)
- [Utilisation](#utilisation)
- [Fonctionnement interne](#fonctionnement-interne)
- [Sécurités](#sécurités)
- [Journal série](#journal-série)
- [Paramètres modifiables](#paramètres-modifiables)

## Fonctionnalités

- Consigne de volume réglable **par pas de 5 L** (50 L par défaut, minimum 5 L).
- **Deux modèles de débitmètres** sélectionnables à chaud (ZJ50 / SUS50), chacun avec son propre coefficient d'étalonnage.
- Affichage LCD 16×2 : état, capteur choisi, consigne, volume mesuré en temps réel.
- Fermeture automatique à l'atteinte du volume, ou manuelle (bouton / commande série).
- **Suivi post-fermeture de 5 s** pour mesurer le volume qui continue de passer après l'ordre de fermeture (inertie de la vanne).
- Arrêt de sécurité en cas d'**absence d'impulsion pendant 10 s**.
- Pilotage alternatif par le moniteur série (`START` / `STOP`).
- Anti-rebond logiciel, répétition sur appui maintenu, détection d'appui simultané.

## Matériel

| Composant | Détail |
|---|---|
| Microcontrôleur | ESP32 |
| Écran | LCD 16×2 avec module I2C (adresse `0x27`, ou `0x3F` selon le module) |
| Boutons | 3 boutons poussoirs : `+` (Go Tronic 07556), `-` (Go Tronic 07555), `Valider` (bouton rouge) |
| Électrovanne | Pilotée via un module relais (actif à l'état bas) |
| Débitmètre n°1 | ZJ50 : `f = 0,2 × Q` → **12 impulsions / litre** |
| Débitmètre n°2 | SUS50 (inox) : `f = 0,25 × Q` → **15 impulsions / litre** |

> `f` = fréquence des impulsions (Hz), `Q` = débit (L/min).

## Câblage

| Fonction | GPIO | Remarque |
|---|---|---|
| LCD I2C – SDA | 21 | |
| LCD I2C – SCL | 22 | |
| Bouton `+` | 33 | `INPUT_PULLUP`, actif à l'état bas |
| Bouton `-` | 32 | `INPUT_PULLUP`, actif à l'état bas |
| Bouton `Valider` | 25 | `INPUT_PULLUP`, actif à l'état bas |
| Relais électrovanne | 26 | Actif à l'état bas |
| Débitmètre n°1 (ZJ50) | 27 | Interruption sur front montant |
| Débitmètre n°2 (SUS50) | 24 | Interruption sur front montant |

Les boutons se câblent entre la broche GPIO et la masse (GND). Les sorties des débitmètres sont lues en `INPUT` simple : prévoir une résistance de rappel externe si le capteur est à collecteur ouvert.

## Structure du projet

```
.
├── main.cpp            # Machine à états globale, boucle principale, commandes série
├── boutons.cpp / .h    # Boutons, anti-rebond, écran LCD, réglage de la consigne
├── debitmetre.cpp / .h # Comptage d'impulsions (ISR), conversion en litres
├── electrovanne.cpp / .h # Commande du relais de l'électrovanne
└── README.md
```

| Module | Rôle |
|---|---|
| `main` | Orchestre les modules, gère les sécurités et le suivi de fermeture. |
| `Boutons` | Lit les entrées, gère l'affichage et renvoie une `Action` (`Demarrer`, `Arreter`, `Aucune`) à la boucle principale. |
| `Debitmetre` | Compte les impulsions par interruption (section critique `portMUX`) et calcule le volume. |
| `electrovanne` | Ouvre / ferme le relais (la vanne est fermée dès l'initialisation). |

## Compilation et téléversement

Le code utilise le framework **Arduino pour ESP32** (`ARDUINO_ISR_ATTR`, `attachInterruptArg`).

**Dépendance :** bibliothèque [`LiquidCrystal_I2C`](https://github.com/johnrickman/LiquidCrystal_I2C) (compatible ESP32).

Avec **PlatformIO** (exemple de `platformio.ini`, à adapter à ta carte) :

```ini
[env:esp32dev]
platform = espressif32
board = esp32dev
framework = arduino
monitor_speed = 115200
lib_deps =
    marcoschwartz/LiquidCrystal_I2C
```

Avec l'**Arduino IDE** : installer le support ESP32 et la bibliothèque `LiquidCrystal_I2C`, placer les fichiers dans un même dossier de croquis (renommer `main.cpp` en `.ino` si nécessaire), puis téléverser.

## Utilisation

### Boutons

| Action | Effet |
|---|---|
| Appui sur `+` / `-` | Augmente / diminue la consigne de 5 L |
| Appui maintenu sur `+` / `-` | Répétition après 500 ms, toutes les 150 ms |
| Appui simultané `+` et `-` | Bascule entre les capteurs **ZJ50** et **SUS50** |
| Appui court sur `Valider` (réglage) | Démarre le remplissage |
| Appui long sur `Valider` (≥ 1,5 s, réglage) | Remet la consigne à 50 L |
| Appui sur `Valider` (pendant le remplissage) | Arrête et ferme la vanne |

Le réglage de la consigne et le changement de capteur ne sont possibles qu'en état **REGLAGE**.

### Commandes série (115200 bauds)

| Commande | Effet |
|---|---|
| `START` | Lance un remplissage avec la consigne et le capteur courants |
| `STOP` | Ferme la vanne et arrête la mesure |

### Écran LCD

```
En réglage :            En remplissage :
ZJ50  REGLAGE           ZJ50  REMPLIT
C:50L Pret              12.3/50 L
```

Le premier champ indique le capteur (`ZJ50` ou `SUS50`) et l'état (`REGLAGE`, `REMPLIT`, `FERMETURE`).

## Fonctionnement interne

### Machine à états

```mermaid
stateDiagram-v2
    [*] --> Reglage
    Reglage --> Remplissage: Valider / START
    Remplissage --> Fermeture: Volume atteint / Valider / STOP / timeout 10 s
    Fermeture --> Reglage: Fin du suivi (5 s)
```

### Mesure du volume

Chaque débitmètre incrémente un compteur dans une interruption (front montant). Le volume est :

```
volume (L) = impulsions / impulsions_par_litre
```

Le débit moyen affiché dans le journal série est :

```
débit (L/min) = impulsions × 60000 / (impulsions_par_litre × durée_ms)
```

### Choix des capteurs

| Capteur | Libellé LCD | GPIO | Impulsions / L |
|---|---|---|---|
| 1 | ZJ50 | 27 | 12 |
| 2 | SUS50 | 26 | 15 |

Le capteur reste figé pendant toute la durée d'un cycle.

### Suivi après fermeture

Dès l'ordre de fermeture, le système passe en état `FERMETURE` pendant 5 s et relève chaque seconde le nombre d'impulsions supplémentaires, ce qui permet de quantifier le volume « en trop » écoulé pendant la fermeture de la vanne. Un nouveau départ est refusé tant que ce suivi n'est pas terminé.

## Sécurités

- La vanne est **fermée dès le démarrage** de l'ESP32, avant toute autre initialisation.
- **Timeout** : si aucune impulsion n'est reçue pendant 10 s en cours de remplissage (panne de capteur, cuve vide, vanne bloquée…), la vanne est fermée.
- Un bouton `Valider` déjà maintenu au démarrage ne déclenche pas de départ au relâchement.
- Les commandes série trop longues sont ignorées, les valeurs de consigne invalides (nulles, négatives, non finies) sont refusées.

## Journal série

Pendant le remplissage (toutes les 500 ms) :

```
Impulsions totales : 600 | Impulsions (+) : 60 | Volume (L) : 50.00 | Debit moyen (L/min) : 600.00
```

Pendant le suivi de fermeture :

```
Depuis ordre de fermeture (s) : 1.00 | Impulsions (+) : 12 | Debit moyen (L/min) : 60.00 | Volume ajoute (L) : 1.000
Bilan apres ordre de fermeture | Impulsions (+) : 30 | Volume ajoute (L) : 2.500 | Debit moyen (L/min) : 30.00
```

> Les valeurs ci-dessus sont des exemples de format.

## Paramètres modifiables

| Paramètre | Fichier | Constante |
|---|---|---|
| Pas et volume initial de la consigne | `boutons.cpp` | `PAS_VOLUME_L`, `VOLUME_INITIAL_L` |
| Temporisations des boutons | `boutons.cpp` | `DEBOUNCE_MS`, `COMBO_WINDOW_MS`, `HOLD_DELAY_MS`, `REPEAT_RATE_MS`, `LONG_PRESS_MS` |
| Adresse I2C de l'écran | `boutons.cpp` | `LiquidCrystal_I2C lcd(0x27, 16, 2)` |
| Broches des boutons | `boutons.cpp` | `BTN_VALID_PIN`, `BTN_PLUS_PIN`, `BTN_MINUS_PIN` |
| Coefficients des débitmètres | `debitmetre.cpp` | tableau `capteurs[]` |
| Broches des débitmètres | `main.cpp` | `Debitmetre::initialiser(27, 26)` |
| Broche et polarité du relais | `electrovanne.cpp` | `brocheRelais`, `relaisActifBas` |
| Délai sans impulsion, durée du suivi | `main.cpp` | `delaiSansImpulsionMs`, `dureeSuiviFermetureMs` |

## Licence

À définir (par exemple MIT).
