# CXA Remote

<img src="docs/icone.png" alt="Icône CXA Remote" width="96" align="right">

Commander un amplificateur **Cambridge Audio CXA61** (et, en principe, toute la série CXA) depuis **HomeKit** (app Maison, Siri, Centre de contrôle) avec un simple **ESP32**, sans Home Assistant ni pont supplémentaire.

L'ESP32 se branche sur la prise **IR In** à l'arrière de l'ampli et envoie les mêmes codes RC5 que la télécommande d'origine. Un second jack, facultatif, lit la prise **Trigger Out** pour savoir si l'ampli est vraiment allumé. La télécommande et l'Apple TV continuent de fonctionner normalement.

## Ce que ça fait

- **HomeKit** : l'ampli apparaît comme **un seul appareil « Ampli »** de type Téléviseur :
  - la tuile allume l'ampli ou le met en veille (utilisable dans les scènes et avec Siri) ;
  - deux boutons **Volume plus** et **Volume moins** dans le même appareil (ils se remettent à off tout seuls), utilisables dans les scènes, les Raccourcis et avec Siri ;
  - à l'intérieur, la liste des entrées (A1, A2, A3, A4, D1, D2, D3, USB, Bluetooth, MP3), qu'on peut renommer ou masquer ;
  - dans la **Télécommande** du Centre de contrôle : les boutons de volume de l'iPhone (ou haut / bas) règlent le volume, le bouton central ou lecture/pause coupe le son.
- **État réel** (avec le second jack dans Trigger Out) : si l'ampli est allumé ou mis en veille par sa télécommande, son bouton ou l'Apple TV, la tuile HomeKit et la page web suivent.
- **Page web** intégrée (`http://ampli-cxa61.local`), pensée pour l'iPhone : fond noir, halo « aurore » autour de l'ampli quand il est allumé, touches façon Centre de contrôle, code d'appairage HomeKit. Elle s'ajoute à l'écran d'accueil comme une app, avec sa propre icône (Safari → Partager → **Sur l'écran d'accueil**).
- **Mises à jour par Wi-Fi** (OTA) après le premier flash par USB.

<p align="center"><img src="docs/apercu-page.png" alt="Page web CXA Remote sur iPhone" width="320"></p>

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
- Un câble avec jack 3,5 mm **mono** (pointe + manchon), pour IR In
- Une alimentation USB 5 V
- Facultatif, pour l'état réel : un second jack 3,5 mm (un adaptateur jack → bornier à vis est le plus simple) et **5 résistances de 1 kΩ**

## Câblage

![Schéma de câblage](docs/schema-montage.svg)

### Jack 1 · IR In : les commandes

| ESP32 | Jack 3,5 mm (prise IR In) |
|---|---|
| D4 (GPIO4) | pointe |
| GND | manchon |

Branchement direct, **sans résistance** : avec 1 kΩ en série, l'entrée de l'ampli ne reçoit pas assez de courant et ne réagit pas. La sortie de l'ESP32 est bridée par logiciel à environ 10 mA (`GPIO_DRIVE_CAP_1`).

### Jack 2 · Trigger Out : l'état réel (facultatif)

Le CXA61 donne **12 V** sur Trigger Out tant qu'il est allumé, 0 V en veille. Un pont de résistances ramène cette tension à ce que supporte l'ESP32 (3,3 V au plus) :

| Jack 3,5 mm (prise Trigger Out) | Montage | ESP32 |
|---|---|---|
| pointe (+ 12 V) | 4 × 1 kΩ en série, puis le point de jonction… | **D33** (GPIO33) |
| | …et 1 kΩ entre ce point et GND | GND |
| manchon (−) | direct | GND |

- D33 ne voit qu'un cinquième de la tension : 12 V donne 2,4 V, et le montage reste sûr jusqu'à 15 V. Le courant est d'environ 2,4 mA, les résistances ne chauffent pas.
- **Le fil du manchon vers GND est indispensable** : la prise IR In est isolée, l'ESP32 et l'ampli n'ont donc pas de masse commune sans lui, et D33 lit toujours 0 V.
- Sur un DevKit 30 broches, D33 et un GND sont sur la rangée opposée à D4 (voir le schéma).
- Sans ce second jack, mettez `trigger_out: "false"` dans `ampli-cxa61.yaml` : l'état affiché suit alors simplement les ordres envoyés.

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
- État réel : `Tension Trigger Out` (ADC sur GPIO33, ×5) donne `Ampli allumé` au-dessus de 3 V, qui met à jour la tuile HomeKit. 8 s après un ordre marche ou veille, la tuile reprend l'état lu (si l'ampli n'a pas réagi, elle ne reste pas sur un état faux). Tant que Trigger Out n'a jamais été vu à 12 V, la tuile suit les ordres envoyés.
- Si vous modifiez la structure HomeKit (services, entrées…), augmentez `fw_rev` dans `homekit_base > meta` : c'est ce qui indique à l'iPhone de relire l'appareil.

### À savoir sur les autres prises du CXA61

- **Control Bus IN** (RCA) : RC5 sans porteuse, logique positive. Le CXA61 n'y accepte que le volume.
- **Control Bus OUT** : l'ampli n'y renvoie que la marche (25/14) et la veille (25/15).
- **Trigger Out** : 12 V continus tant que l'ampli est allumé (utilisé ici pour l'état réel, voir plus haut).
- **RS232** : protocole complet (état, entrées…), mais il faut un adaptateur de niveaux type MAX3232.

## Fichiers

| Fichier | Rôle |
|---|---|
| `ampli-cxa61.yaml` | configuration ESPHome et HomeKit |
| `ir_cxa.h` | émission RC5 à 36 kHz sur GPIO4 |
| `tv_homekit.h` | appareil HomeKit unique de type Téléviseur (marche, entrées, volume, muet) |
| `ui.js` | page web « CXA Remote » embarquée dans le firmware, avec son icône d'écran d'accueil |
| `secrets.example.yaml` | modèle de `secrets.yaml` (valeurs factices) |
| `docs/schema-montage.svg` | schéma de câblage (IR In et Trigger Out) |
| `docs/apercu-page.png` | capture de la page web |
| `docs/icone.png` | icône de la web app |
| `LICENSE` | licence MIT |

HomeKit repose sur [HAP-ESPHome](https://github.com/rednblkx/HAP-ESPHome).

## Licence

Le code de ce dépôt est sous **licence MIT** (voir [`LICENSE`](LICENSE)) : vous pouvez le réutiliser, le modifier et le partager librement, en gardant la mention de copyright.

Il ne contient aucun code repris d'autres projets. Le firmware compilé, lui, intègre [ESPHome](https://github.com/esphome/esphome) et [HAP-ESPHome](https://github.com/rednblkx/HAP-ESPHome), dont la partie C++ est sous GPLv3 : si vous distribuez un firmware déjà compilé (fichier `.bin`), c'est la GPLv3 qui s'applique à cet ensemble.
