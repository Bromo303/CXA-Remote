# CXA Remote

**Cambridge Audio CXA61 / CXA81 dans HomeKit, Siri et avec l'Apple TV, grâce à un seul ESP32 sous ESPHome.**<br>
*Cambridge Audio CXA61 / CXA81 amplifier in Apple HomeKit, Siri and with your Apple TV, using a single ESP32 running ESPHome. [Read in English](#in-english).*

[![ESPHome](https://img.shields.io/badge/ESPHome-2026.1.5%2B-000000?logo=esphome&logoColor=white)](https://esphome.io)
[![ESP32](https://img.shields.io/badge/ESP32-ESP--IDF-E7352C?logo=espressif&logoColor=white)](https://www.espressif.com/en/products/socs/esp32)
[![Apple HomeKit](https://img.shields.io/badge/Apple%20HomeKit-native-000000?logo=apple&logoColor=white)](#ce-que-ça-fait)
[![Apple TV](https://img.shields.io/badge/Apple%20TV-sync-000000?logo=apple&logoColor=white)](#lampli-suit-lapple-tv)
[![Cambridge Audio](https://img.shields.io/badge/Cambridge%20Audio-CXA61%20%C2%B7%20CXA81-3a3a3a)](#compatibilité)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue)](LICENSE)

<img src="docs/icone.png" alt="Icône CXA Remote" width="96" align="right">

Commander un amplificateur **Cambridge Audio CXA61** (et, en principe, toute la série CXA) depuis **HomeKit** (app Maison, Siri, Centre de contrôle) avec un simple **ESP32**, sans Home Assistant, Homebridge ni pont supplémentaire : l'iPhone s'appaire directement avec l'ESP32.

L'ESP32 se branche sur la prise **IR In** à l'arrière de l'ampli et envoie les mêmes codes RC5 que la télécommande d'origine. Un second jack, facultatif, lit la prise **Trigger Out** pour savoir si l'ampli est vraiment allumé. La télécommande et l'Apple TV continuent de fonctionner normalement.

<p align="center"><img src="docs/apercu-page.png" alt="Page web CXA Remote sur iPhone" width="320"></p>

## Ce que ça fait

- **HomeKit** : l'ampli apparaît comme **un seul appareil « Ampli »** de type Téléviseur :
  - la tuile allume l'ampli ou le met en veille (utilisable dans les scènes et avec Siri) ;
  - deux boutons **Volume plus** et **Volume moins** dans le même appareil (ils se remettent à off tout seuls), utilisables dans les scènes, les Raccourcis et avec Siri ;
  - à l'intérieur, la liste des entrées (A1, A2, A3, A4, D1, D2, D3, USB, Bluetooth, MP3), qu'on peut renommer ou masquer ;
  - dans la **Télécommande** du Centre de contrôle : les boutons de volume de l'iPhone (ou haut / bas) règlent le volume, le bouton central ou lecture/pause coupe le son.
- **L'ampli suit l'Apple TV** : il s'allume quand l'Apple TV se réveille et se met en veille quand elle s'endort, en une seconde environ. Une synchro à faire une fois depuis la page web (voir [plus bas](#lampli-suit-lapple-tv)).
- **État réel** (avec le second jack dans Trigger Out) : si l'ampli est allumé ou mis en veille par sa télécommande, son bouton ou l'Apple TV, la tuile HomeKit et la page web suivent.
- **Page web** intégrée (`http://ampli-cxa61.local`), pensée pour l'iPhone : fond noir, halo « aurore » autour de l'ampli quand il est allumé, touches façon Centre de contrôle, code d'appairage HomeKit. Elle s'ajoute à l'écran d'accueil comme une app, avec sa propre icône (Safari → Partager → **Sur l'écran d'accueil**).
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

## L'ampli suit l'Apple TV

### À quoi ça sert

Une Apple TV branchée sur la télé envoie le son à l'ampli (sortie optique ou HDMI ARC de la télé). Mais le CXA61 n'a pas de HDMI : l'Apple TV ne peut pas l'allumer ni le mettre en veille, et il faut prendre sa télécommande à chaque fois.

Avec la synchro, l'ESP32 écoute l'Apple TV sur le réseau :

- vous réveillez l'Apple TV (télécommande, iPhone, Siri…) : l'ampli s'allume ;
- l'Apple TV se met en veille (à la main ou toute seule) : l'ampli passe en veille.

Ça réagit en une seconde environ. Rien n'est installé sur l'Apple TV et aucun compte n'est nécessaire.

### Synchroniser (une seule fois)

1. Allumez l'Apple TV. Elle doit être sur le même réseau que l'ESP32.
2. Ouvrez la page web de l'ESP32. Dans la carte **Ampli**, appuyez sur **Synchroniser** sur la ligne **Apple TV**.
3. La télé affiche un code à 4 chiffres : tapez-le sur la page. Il part tout seul au 4e chiffre.
4. La page affiche « Apple TV synchronisée ✓ », et l'interrupteur **Suivre l'Apple TV** s'allume tout seul.

Si l'Apple TV ne répond pas en 30 secondes (éteinte, autre réseau), la recherche s'arrête et le bouton **Synchroniser** revient.

### Bon à savoir

- **Suivre l'Apple TV** coupé : l'ESP32 ne se connecte plus du tout à l'Apple TV, et la mémoire est rendue.
- Avec le jack Trigger Out, rien n'est envoyé si l'ampli est déjà dans le bon état, par exemple déjà allumé quand l'Apple TV se réveille.
- **Journal et système → Apple TV** regroupe le reste : l'interrupteur **Afficher dans la carte Ampli** (coupez-le si vous n'avez pas d'Apple TV, la ligne disparaît de la page), l'état de la liaison, la cause du dernier redémarrage et **Oublier l'Apple TV**.
- Les identifiants de la synchro restent dans la mémoire flash de l'ESP32 et ne sont jamais affichés. **Oublier l'Apple TV** les efface (il faudra refaire la synchro).
- Une synchro ratée n'enregistre rien : il suffit de réessayer.
- Testé avec une Apple TV 4K (2e génération).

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
- Wi-Fi toujours éveillé (`power_save_mode: none`) : avec la veille modem par défaut de l'ESP32, chaque paquet attend son réveil (130 à 470 ms de latence mesurée, avec des pertes) ; éveillé, il répond en 10 à 35 ms. La page et l'Apple TV réagissent plus vite. **Journal et système** affiche le **Signal Wi-Fi de l'ESP32** : vers -60 dBm, c'est bon ; à -75 dBm ou moins, rapprochez l'ESP32 de la box.
- Norme radio réglable (`wifi_radio.h`, réglage **Wi-Fi : norme radio**) : 802.11n (par défaut), 802.11g ou 802.11b. Avec certaines box, l'ESP32 perd des paquets par vagues en 802.11n alors que les autres appareils ne perdent rien ; chez l'auteur, le 802.11g a divisé les pertes par 3 à 4 (de 15-21 % à 4-5 %). Le changement se fait sans reflasher, au prix d'une reconnexion de quelques secondes : `curl -X POST "http://ampli-cxa61.local/select/Wi-Fi%20%3A%20norme%20radio/set?option=802.11g"`. Si la box refuse la norme choisie, l'ESP32 revient seul en 802.11n au bout de 90 s.
- État réel : `Tension Trigger Out` (ADC sur GPIO33, ×5) donne `Ampli allumé` au-dessus de 3 V, qui met à jour la tuile HomeKit. 8 s après un ordre marche ou veille, la tuile reprend l'état lu (si l'ampli n'a pas réagi, elle ne reste pas sur un état faux). Tant que Trigger Out n'a jamais été vu à 12 V, la tuile suit les ordres envoyés.
- Si vous modifiez la structure HomeKit (services, entrées…), augmentez `fw_rev` dans `homekit_base > meta` : c'est ce qui indique à l'iPhone de relire l'appareil.

### Apple TV

- Protocole **Companion** d'Apple, celui de l'app Télécommande de l'iPhone, écrit en C++ d'après [pyatv](https://github.com/postlund/pyatv) (`atv_companion.h`).
- Synchro : appairage SRP-3072 / SHA-512 (le code affiché sur la télé), puis à chaque connexion une vérification X25519 / Ed25519 / HKDF-SHA512 et des trames chiffrées ChaCha20-Poly1305.
- L'ESP32 s'abonne aux événements `SystemStatus` / `TVSystemStatus` : l'Apple TV prévient elle-même à chaque veille et à chaque réveil, rien n'est interrogé en boucle.
- Tout tourne dans une tâche FreeRTOS à part (pile de 9 Ko), qui n'existe que pendant la synchro ou quand **Suivre l'Apple TV** est allumé. Elle vérifie la mémoire libre avant chaque étape gourmande. Si la mémoire manque plus de 3 secondes, elle lâche l'Apple TV, rend sa pile et réessaie une minute plus tard, plutôt que de laisser l'ESP32 se bloquer.
- **Mémoire** : la synchro demande nettement plus de mémoire que l'écoute (calcul SRP sur des nombres de 3072 bits). Sur cette configuration, il y en a assez. Si vous ajoutez des fonctions gourmandes, le Bluetooth en particulier, mettez-les en pause tant que `atv::synchro_en_cours()` est vrai. Et si elles peuvent s'effacer quand la mémoire manque, mettez `atv::autre_a_liberer` à vrai tant qu'elles tournent : l'Apple TV gardera alors sa liaison et ce sont elles qui céderont. Attention, le capteur de mémoire libre du composant `debug` d'ESPHome compte aussi l'IRAM : il affiche environ 28 Ko de plus que ce que `malloc` peut vraiment utiliser.
- **Bug de HAP-ESPHome contourné** : son constructeur donne à libsodium l'adresse d'une structure locale comme générateur aléatoire (`randombytes_set_implementation`). Le premier tirage fait alors planter l'ESP32 (`InstrFetchProhibited`, PC `0x0000000C`). `atv::reparer_alea()` redonne à libsodium le générateur matériel de l'ESP32 avant toute synchro.
- Le capteur texte « Apple TV diagnostic » indique la cause du dernier redémarrage et, après un plantage, l'étape où était la tâche Apple TV. Le relevé de plantage d'ESPHome est recopié dans le journal de la page.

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
| `atv_companion.h` | liaison avec l'Apple TV (synchro, veille et réveil) |
| `wifi_radio.h` | norme radio Wi-Fi de l'ESP32 (802.11n, g ou b) |
| `ui.js` | page web « CXA Remote » embarquée dans le firmware, avec son icône d'écran d'accueil |
| `secrets.example.yaml` | modèle de `secrets.yaml` (valeurs factices) |
| `docs/schema-montage.svg` | schéma de câblage (IR In et Trigger Out) |
| `docs/apercu-page.png` | capture de la page web |
| `docs/icone.png` | icône de la web app |
| `LICENSE` | licence MIT |

HomeKit repose sur [HAP-ESPHome](https://github.com/rednblkx/HAP-ESPHome).

## In English

**CXA Remote** is ESPHome firmware for an ESP32 that turns a **Cambridge Audio CXA61** integrated amplifier (and very likely the **CXA81**, **CXA81 Mk II**, **CXA60** and **CXA80**) into a native **Apple HomeKit** accessory. No Home Assistant, no Homebridge, no hub: the iPhone pairs with the ESP32 directly.

What you get:

- **HomeKit and Siri**: a single "Television" accessory. Power on / standby from the tile, scenes and Siri; the 10 inputs (A1 to A4, D1 to D3, USB, Bluetooth, MP3), which you can rename or hide; volume up / down and mute from the iPhone's **Control Center remote**; plus momentary **Volume Up / Volume Down** buttons for scenes and Shortcuts.
- **The amp follows your Apple TV**: it turns on when the Apple TV wakes up and goes to standby when it sleeps, in about one second. It uses Apple's Companion protocol (the iPhone Remote app's protocol, ported to C++ from [pyatv](https://github.com/postlund/pyatv)), paired once from the web page with the 4-digit code shown on the TV. Tested with an Apple TV 4K (2nd generation).
- **Real power state** (optional): a second jack reads the amp's 12 V **Trigger Out**, so HomeKit stays right when you use the original remote, the front button or the Apple TV.
- **iPhone web app** at `http://ampli-cxa61.local`: dark "aurora" design, Control Center style keys, HomeKit setup code; add it to your Home Screen with its own icon. Over-the-air (OTA) updates after the first USB flash.

How it works: the ESP32 drives the amp's rear **IR In** jack directly (GPIO4 to the tip, GND to the sleeve of a 3.5 mm mono plug, no resistor) and sends Cambridge Audio's **RC5** infrared codes on a 36 kHz carrier, the same codes as the original remote (see the codes table above). The original remote and the front panel keep working. Wiring diagram: [`docs/schema-montage.svg`](docs/schema-montage.svg).

Quick start:

1. Install [ESPHome](https://esphome.io) 2026.1.5 or newer.
2. Copy `secrets.example.yaml` to `secrets.yaml` and fill in your Wi-Fi, passwords and **your own** HomeKit setup code (`XXX-XX-XXX`).
3. Flash over USB: `esphome run ampli-cxa61.yaml`. Without the Trigger Out jack, set `trigger_out: "false"` in `ampli-cxa61.yaml` first.
4. In the Home app: **Add Accessory → More options → Ampli CXA61**, then enter your code (it is also shown on the ESP32's web page).

Hardware: any ESP32 dev board (tested with an ESP-WROOM-32D DevKit), a 3.5 mm mono jack cable, a 5 V USB power supply; for the real power state, a second 3.5 mm jack and five 1 kΩ resistors.

The web page and the rest of this README are in French. Issues in English are welcome, especially reports from other Cambridge Audio models: what works and what does not.

## Licence

Le code de ce dépôt est sous **licence MIT** (voir [`LICENSE`](LICENSE)) : vous pouvez le réutiliser, le modifier et le partager librement, en gardant la mention de copyright.

`atv_companion.h` est écrit d'après le client Companion de [pyatv](https://github.com/postlund/pyatv) (Pierre Ståhl, licence MIT). Le firmware compilé, lui, intègre [ESPHome](https://github.com/esphome/esphome) et [HAP-ESPHome](https://github.com/rednblkx/HAP-ESPHome), dont la partie C++ est sous GPLv3 : si vous distribuez un firmware déjà compilé (fichier `.bin`), c'est la GPLv3 qui s'applique à cet ensemble.
