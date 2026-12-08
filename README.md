# CXA Remote

Commander un amplificateur **Cambridge Audio CXA61** (et, en principe, toute la série CXA) depuis **HomeKit** (app Maison, Siri, Centre de contrôle) avec un simple **ESP32**, sans Home Assistant ni pont supplémentaire.

L'ESP32 se branche sur la prise **IR In** à l'arrière de l'ampli et envoie les mêmes codes RC5 que la télécommande d'origine. La télécommande et l'Apple TV continuent de fonctionner normalement.

## Ce que ça fait

- **HomeKit** : l'ampli apparaît comme **un seul appareil « Ampli »** de type Téléviseur :
  - la tuile allume l'ampli ou le met en veille (utilisable dans les scènes et avec Siri) ;
  - deux boutons **Volume plus** et **Volume moins** dans le même appareil (ils se remettent à off tout seuls), utilisables dans les scènes, les Raccourcis et avec Siri ;
  - à l'intérieur, la liste des entrées (A1, A2, A3, A4, D1, D2, D3, USB, Bluetooth, MP3), qu'on peut renommer ou masquer ;
  - dans la **Télécommande** du Centre de contrôle : les boutons de volume de l'iPhone (ou haut / bas) règlent le volume, le bouton central ou lecture/pause coupe le son.
- **Page web** intégrée (`http://ampli-cxa61.local`), pensée pour l'iPhone, avec les mêmes commandes et le code d'appairage HomeKit.
- **Mises à jour par Wi-Fi** (OTA) après le premier flash par USB.

## Compatibilité

| Ampli | État |
|---|---|
| **CXA61** | testé : tout fonctionne |
| **CXA81**, **CXA81 Mk II** | devrait fonctionner tel quel : même manuel, même télécommande et même prise **IR In** que le CXA61. Pas d'entrée MP3 en façade (le bouton MP3 ne fera rien). |
| **CXA60**, **CXA80** (génération précédente) | probablement compatibles, s'ils ont la prise IR In ; non testé |
| Autres amplis Cambridge Audio | Cambridge reprend en général les mêmes codes RC5 d'un ampli à l'autre : marche, veille, volume et muet ont de bonnes chances de fonctionner si l'ampli a une entrée IR. Les codes des entrées peuvent différer. |

Vous l'avez essayé sur un autre modèle ? Ouvrez une *issue* pour dire ce qui marche et ce qui ne marche pas : ce tableau sera complété.

## Matériel

- Une carte ESP32 (testé avec ESP-WROOM-32D, puce USB CH340)
- Un câble avec jack 3,5 mm **mono** (pointe + manchon)
- Une alimentation USB 5 V

## Câblage

![Schéma de câblage](docs/schema-montage.svg)

| ESP32 | Jack 3,5 mm (prise IR In) |
|---|---|
| D4 (GPIO4) | pointe |
| GND | manchon |

Branchement direct, **sans résistance** : avec 1 kΩ en série, l'entrée de l'ampli ne reçoit pas assez de courant et ne réagit pas. La sortie de l'ESP32 est bridée par logiciel à environ 10 mA (`GPIO_DRIVE_CAP_1`).

## Installation

1. Installer [ESPHome](https://esphome.io) (2026.1.5 ou plus récent).
2. Copier `secrets.example.yaml` en `secrets.yaml` et y mettre **vos** valeurs : Wi-Fi, mots de passe et **votre propre code HomeKit** au format `XXX-XX-XXX`.
3. Brancher l'ESP32 en USB et flasher :
   ```bash
   esphome run ampli-cxa61.yaml
   ```
4. Dans l'app Maison : **Ajouter un accessoire → Plus d'options → Ampli CXA61**, puis saisir votre code HomeKit (il s'affiche aussi sur la page web de l'ESP32).

## Détails techniques

- Protocole : **RC5** (demi-bit de 889 µs), porteuse **36 kHz**, logique normale (repos à 0 V), émis bit à bit sur GPIO4 (`ir_cxa.h`).
- Codes Cambridge utilisés :

  | Commande | Système | Commande |
  |---|---|---|
  | Marche | 25 | 14 |
  | Veille | 25 | 15 |
  | Volume + | 16 | 16 |
  | Volume − | 16 | 17 |
  | Muet (bascule) | 16 | 13 |
  | Entrées A1 · A2 · A3 · A4 | 16 | 100 · 101 · 102 · 103 |
  | Entrées D1 · D2 · D3 | 16 | 105 · 106 · 107 |
  | MP3 · USB · Bluetooth | 16 | 108 · 114 · 115 |

  Les commandes ≥ 64 utilisent le RC5 étendu (bit S2 = bit 6 de la commande inversé).

- Le bit de bascule RC5 change à chaque appui ; les trames d'un même appui sont identiques.
- Rien n'est envoyé à l'ampli au démarrage de l'ESP32.
- Si vous modifiez la structure HomeKit (services, entrées…), augmentez `fw_rev` dans `homekit_base > meta` : c'est ce qui indique à l'iPhone de relire l'appareil.

### À savoir sur les autres prises du CXA61

- **Control Bus IN** (RCA) : RC5 sans porteuse, logique positive. Le CXA61 n'y accepte que le volume.
- **Control Bus OUT** : l'ampli n'y renvoie que la marche (25/14) et la veille (25/15).
- **RS232** : protocole complet (état, entrées…), mais il faut un adaptateur de niveaux type MAX3232.

## Fichiers

| Fichier | Rôle |
|---|---|
| `ampli-cxa61.yaml` | configuration ESPHome et HomeKit |
| `ir_cxa.h` | émission RC5 à 36 kHz sur GPIO4 |
| `tv_homekit.h` | appareil HomeKit unique de type Téléviseur (marche, entrées, volume, muet) |
| `ui.js` | page web « CXA Remote » embarquée dans le firmware |
| `secrets.example.yaml` | modèle de `secrets.yaml` (valeurs factices) |
| `docs/schema-montage.svg` | schéma de câblage |
| `LICENSE` | licence MIT |

HomeKit repose sur [HAP-ESPHome](https://github.com/rednblkx/HAP-ESPHome).

## Licence

Le code de ce dépôt est sous **licence MIT** (voir [`LICENSE`](LICENSE)) : vous pouvez le réutiliser, le modifier et le partager librement, en gardant la mention de copyright.

Il ne contient aucun code repris d'autres projets. Le firmware compilé, lui, intègre [ESPHome](https://github.com/esphome/esphome) et [HAP-ESPHome](https://github.com/rednblkx/HAP-ESPHome), dont la partie C++ est sous GPLv3 : si vous distribuez un firmware déjà compilé (fichier `.bin`), c'est la GPLv3 qui s'applique à cet ensemble.
