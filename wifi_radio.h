// Norme radio Wi-Fi de l'ESP32 : 802.11n (normal), 802.11g ou 802.11b.
//
// Avec certaines box, le lien Wi-Fi de l'ESP32 perd des paquets par vagues en 802.11n, alors que
// les autres appareils ne perdent rien. Chez l'auteur, passer l'ESP32 en 802.11g a divisé les
// pertes par 3 à 4 (de 15-21 % à 4-5 % des pings). L'ESP32 n'a besoin que de très peu de débit :
// le 802.11g (54 Mbit/s au plus) lui suffit largement.
//
// La norme se négocie à la connexion : la changer coûte une reconnexion de quelques secondes.
// Elle se choisit avec le réglage « Wi-Fi : norme radio » (gardé après un redémarrage). Si la box
// refuse la norme choisie (plus de Wi-Fi pendant 90 s), l'ESP32 revient seul en 802.11n.
#pragma once
#include <esp_wifi.h>
#include "esphome/core/log.h"

namespace wifi_radio {

static const char *const TAG = "wifi";

// 0 = 802.11b/g/n (normal), 1 = 802.11b/g, 2 = 802.11b seul.
// Rend vrai si une reconnexion vient d'être lancée.
inline bool appliquer_norme(int choix) {
  const uint8_t voulu = choix == 2   ? (uint8_t) WIFI_PROTOCOL_11B
                        : choix == 1 ? (uint8_t) (WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G)
                                     : (uint8_t) (WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N);
  uint8_t actuel = 0;
  if (esp_wifi_get_protocol(WIFI_IF_STA, &actuel) != ESP_OK || actuel == voulu) return false;
  if (esp_wifi_set_protocol(WIFI_IF_STA, voulu) != ESP_OK) {
    ESP_LOGW(TAG, "Norme radio : changement refusé par le pilote");
    return false;
  }
  ESP_LOGW(TAG, "Norme radio de l'ESP32 : %s, reconnexion",
           choix == 2 ? "802.11b" : choix == 1 ? "802.11g" : "802.11n (normal)");
  esp_wifi_disconnect();
  return true;
}

// Toutes les secondes. « choix » : le réglage ; « occupe » : ne rien changer maintenant
// (synchro Apple TV en cours). Rend le choix à remettre à 0 (retour en 802.11n) si la box
// refuse la norme choisie, sinon -1.
inline int seconde(bool connecte, int choix, bool occupe) {
  static uint32_t depuis = 0, hors_ligne = 0, t = 0;
  t++;
  if (!connecte) {
    depuis = 0;
    if (++hors_ligne == 90 && choix != 0) {
      ESP_LOGW(TAG, "Pas de Wi-Fi depuis 90 s avec la norme choisie : retour en 802.11n");
      esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N);
      return 0;
    }
    return -1;
  }
  hors_ligne = 0;
  if (depuis == 0) depuis = t;
  if (t - depuis >= 10 && !occupe && appliquer_norme(choix)) depuis = 0;  // 10 s après la connexion
  return -1;
}

}  // namespace wifi_radio
