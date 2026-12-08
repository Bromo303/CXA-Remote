// « CXA Remote » : un seul accessoire HomeKit de type Téléviseur pour le Cambridge CXA61.
//
// Dans l'app Maison, l'ampli apparaît comme UN appareil :
//   - la tuile allume / met en veille l'ampli (utilisable dans les scènes et avec Siri) ;
//   - à l'intérieur, la liste des entrées (A1… MP3), renommables et masquables ;
//   - deux boutons « Volume plus » et « Volume moins » dans le même appareil
//     (interrupteurs qui se remettent à off tout seuls) : utilisables dans les
//     scènes, les Raccourcis et avec Siri ;
//   - la Télécommande du Centre de contrôle : boutons de volume de l'iPhone = volume,
//     haut / bas = volume, bouton central ou lecture/pause = muet.
//
// Les services sont ajoutés à l'accessoire principal créé par homekit_base (HAP-ESPHome),
// comme un accessoire autonome : HomeKit gère mieux les téléviseurs hors pont.
// Les ordres reçus de HomeKit sont mis en file ici, puis envoyés en IR depuis la boucle
// ESPHome (voir l'interval dans le YAML), jamais depuis la tâche HomeKit.
#pragma once
#include <hap.h>
#include <hap_apple_chars.h>
#include <hap_apple_servs.h>
#include <nvs.h>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <mutex>
#include "esphome/core/hal.h"
#include "esphome/core/log.h"

namespace cxa_tv {

static const char *const TAG = "cxa_tv";

// ---------------------------------------------------------------------------
//  Entrées : identifiant HomeKit, nom par défaut, commande RC5 (système 16)
// ---------------------------------------------------------------------------
struct Entree {
  uint32_t id;
  const char *nom;
  int code;
  uint8_t type;  // InputSourceType : 0 autre, 9 USB
};
static const Entree ENTREES[] = {
    {1, "A1", 100, 0},  {2, "A2", 101, 0},  {3, "A3", 102, 0},  {4, "A4", 103, 0},         {5, "D1", 105, 0},
    {6, "D2", 106, 0},  {7, "D3", 107, 0},  {8, "USB", 114, 9}, {9, "Bluetooth", 115, 0}, {10, "MP3", 108, 0},
};
static const size_t NB_ENTREES = sizeof(ENTREES) / sizeof(ENTREES[0]);

// Codes RC5 Cambridge CX
static const int SYS_POWER = 25, CMD_MARCHE = 14, CMD_VEILLE = 15;
static const int SYS_AMPLI = 16, CMD_VOL_PLUS = 16, CMD_VOL_MOINS = 17, CMD_MUET = 13;

// UUID HomeKit (forme courte)
#define CXA_SERV_TV "D8"
#define CXA_SERV_ENTREE "D9"
#define CXA_SERV_HP "113"
#define CXA_CHAR_ACTIVE "B0"
#define CXA_CHAR_ACTIVE_ID "E7"
#define CXA_CHAR_CONF_NAME "E3"
#define CXA_CHAR_SLEEP_DISC "E8"
#define CXA_CHAR_REMOTE_KEY "E1"
#define CXA_CHAR_SRC_TYPE "DB"
#define CXA_CHAR_IS_CONF "D6"
#define CXA_CHAR_CUR_VIS "135"
#define CXA_CHAR_TGT_VIS "134"
#define CXA_CHAR_IDENT "E6"
#define CXA_CHAR_NAME "23"
#define CXA_CHAR_MUTE "11A"
#define CXA_CHAR_VOL_TYPE "E9"
#define CXA_CHAR_VOL_SEL "EA"

static const uint16_t P_RW = HAP_CHAR_PERM_PR | HAP_CHAR_PERM_PW | HAP_CHAR_PERM_EV;
static const uint16_t P_R = HAP_CHAR_PERM_PR | HAP_CHAR_PERM_EV;
static const uint16_t P_W = HAP_CHAR_PERM_PW;

// ---------------------------------------------------------------------------
//  File d'ordres (tâche HomeKit -> boucle ESPHome)
// ---------------------------------------------------------------------------
struct Ordre {
  int systeme, commande, trames;
  char nom[24];
  bool marche;  // après une mise en marche, on laisse l'ampli démarrer avant la suite
};
static std::mutex verrou;
static std::deque<Ordre> file;
static int trames_marche = 3, trames_volume = 1, trames_muet = 3, trames_entree = 3;
static uint32_t pas_avant = 0;           // millis() avant lequel on n'envoie rien
static const uint32_t DEMARRAGE_MS = 3000;  // temps de démarrage de l'ampli

static void empiler(int systeme, int commande, int trames, const char *nom, bool marche = false) {
  Ordre o{systeme, commande, trames, {0}, marche};
  snprintf(o.nom, sizeof(o.nom), "%s", nom);
  std::lock_guard<std::mutex> l(verrou);
  if (file.size() < 16) file.push_back(o);
}

// ---------------------------------------------------------------------------
//  Objets HomeKit
// ---------------------------------------------------------------------------
static hap_serv_t *s_tv = nullptr, *s_hp = nullptr;
static hap_char_t *c_active = nullptr, *c_active_id = nullptr, *c_tv_nom = nullptr, *c_mute = nullptr;
static hap_serv_t *s_entrees[NB_ENTREES] = {nullptr};
static hap_char_t *c_vol_on[2] = {nullptr, nullptr};       // 0 = plus, 1 = moins
static volatile uint32_t remise_a[2] = {0, 0};              // millis() de remise à off (0 = rien)
static const uint32_t REMISE_MS = 500;

// ---------------------------------------------------------------------------
//  Noms et visibilité des entrées, gardés en mémoire flash (NVS)
// ---------------------------------------------------------------------------
static void nvs_ecrire_str(const char *cle, const char *val) {
  nvs_handle_t h;
  if (nvs_open("cxa_tv", NVS_READWRITE, &h) != ESP_OK) return;
  nvs_set_str(h, cle, val);
  nvs_commit(h);
  nvs_close(h);
}
static void nvs_ecrire_u8(const char *cle, uint8_t val) {
  nvs_handle_t h;
  if (nvs_open("cxa_tv", NVS_READWRITE, &h) != ESP_OK) return;
  nvs_set_u8(h, cle, val);
  nvs_commit(h);
  nvs_close(h);
}
static std::string nvs_lire_str(const char *cle, const char *defaut) {
  nvs_handle_t h;
  std::string r = defaut;
  if (nvs_open("cxa_tv", NVS_READONLY, &h) != ESP_OK) return r;
  char buf[65];
  size_t len = sizeof(buf);
  if (nvs_get_str(h, cle, buf, &len) == ESP_OK) r = buf;
  nvs_close(h);
  return r;
}
static uint8_t nvs_lire_u8(const char *cle, uint8_t defaut) {
  nvs_handle_t h;
  uint8_t v = defaut;
  if (nvs_open("cxa_tv", NVS_READONLY, &h) != ESP_OK) return v;
  nvs_get_u8(h, cle, &v);
  nvs_close(h);
  return v;
}

static bool est(hap_char_t *hc, const char *uuid) { return strcmp(hap_char_get_type_uuid(hc), uuid) == 0; }

static void maj_u8(hap_char_t *hc, uint32_t v) {
  if (!hc) return;
  hap_val_t val;
  val.u = v;
  hap_char_update_val(hc, &val);
}

// ---------------------------------------------------------------------------
//  Écritures venant de HomeKit
// ---------------------------------------------------------------------------
static int ecrire_tv(hap_write_data_t w[], int n, void *, void *) {
  for (int i = 0; i < n; i++) {
    hap_char_t *hc = w[i].hc;
    *(w[i].status) = HAP_STATUS_SUCCESS;
    if (est(hc, CXA_CHAR_ACTIVE)) {
      const bool on = w[i].val.u != 0;
      ESP_LOGI(TAG, "HomeKit : %s", on ? "marche" : "veille");
      if (on)
        empiler(SYS_POWER, CMD_MARCHE, trames_marche, "Marche", true);
      else
        empiler(SYS_POWER, CMD_VEILLE, trames_marche, "Veille");
      hap_char_update_val(hc, &w[i].val);
    } else if (est(hc, CXA_CHAR_ACTIVE_ID)) {
      const uint32_t id = w[i].val.u;
      bool trouve = false;
      for (size_t k = 0; k < NB_ENTREES; k++) {
        if (ENTREES[k].id == id) {
          char nom[24];
          snprintf(nom, sizeof(nom), "Entrée %s", ENTREES[k].nom);
          ESP_LOGI(TAG, "HomeKit : %s", nom);
          empiler(SYS_AMPLI, ENTREES[k].code, trames_entree, nom);
          trouve = true;
        }
      }
      if (trouve)
        hap_char_update_val(hc, &w[i].val);
      else
        *(w[i].status) = HAP_STATUS_VAL_INVALID;
    } else if (est(hc, CXA_CHAR_REMOTE_KEY)) {
      switch (w[i].val.u) {
        case 4:  // flèche haut
          empiler(SYS_AMPLI, CMD_VOL_PLUS, trames_volume, "Volume +");
          break;
        case 5:  // flèche bas
          empiler(SYS_AMPLI, CMD_VOL_MOINS, trames_volume, "Volume -");
          break;
        case 8:   // bouton central
        case 11:  // lecture / pause
          empiler(SYS_AMPLI, CMD_MUET, trames_muet, "Muet");
          break;
        default:
          ESP_LOGD(TAG, "Touche télécommande %u ignorée", (unsigned) w[i].val.u);
      }
    } else if (est(hc, CXA_CHAR_CONF_NAME)) {
      hap_char_update_val(hc, &w[i].val);
      if (w[i].val.s) nvs_ecrire_str("nom_tv", w[i].val.s);
    } else {
      hap_char_update_val(hc, &w[i].val);
    }
  }
  return HAP_SUCCESS;
}

static int ecrire_hp(hap_write_data_t w[], int n, void *, void *) {
  for (int i = 0; i < n; i++) {
    hap_char_t *hc = w[i].hc;
    *(w[i].status) = HAP_STATUS_SUCCESS;
    if (est(hc, CXA_CHAR_VOL_SEL)) {
      if (w[i].val.u == 0)
        empiler(SYS_AMPLI, CMD_VOL_PLUS, trames_volume, "Volume +");
      else
        empiler(SYS_AMPLI, CMD_VOL_MOINS, trames_volume, "Volume -");
    } else if (est(hc, CXA_CHAR_MUTE)) {
      empiler(SYS_AMPLI, CMD_MUET, trames_muet, "Muet");
      hap_char_update_val(hc, &w[i].val);
    } else {
      hap_char_update_val(hc, &w[i].val);
    }
  }
  return HAP_SUCCESS;
}

static int ecrire_entree(hap_write_data_t w[], int n, void *priv, void *) {
  const size_t k = (size_t) (uintptr_t) priv;
  char cle[8];
  for (int i = 0; i < n; i++) {
    hap_char_t *hc = w[i].hc;
    *(w[i].status) = HAP_STATUS_SUCCESS;
    hap_char_update_val(hc, &w[i].val);
    if (est(hc, CXA_CHAR_CONF_NAME) && w[i].val.s) {
      snprintf(cle, sizeof(cle), "n%u", (unsigned) ENTREES[k].id);
      nvs_ecrire_str(cle, w[i].val.s);
    } else if (est(hc, CXA_CHAR_TGT_VIS)) {
      // Masquer / afficher une entrée : l'état courant suit la consigne.
      maj_u8(hap_serv_get_char_by_uuid(s_entrees[k], CXA_CHAR_CUR_VIS), w[i].val.u);
      snprintf(cle, sizeof(cle), "v%u", (unsigned) ENTREES[k].id);
      nvs_ecrire_u8(cle, (uint8_t) w[i].val.u);
    }
  }
  return HAP_SUCCESS;
}

static int ecrire_volume(hap_write_data_t w[], int n, void *priv, void *) {
  const int k = (int) (uintptr_t) priv;  // 0 = plus, 1 = moins
  for (int i = 0; i < n; i++) {
    hap_char_t *hc = w[i].hc;
    *(w[i].status) = HAP_STATUS_SUCCESS;
    hap_char_update_val(hc, &w[i].val);
    if (est(hc, HAP_CHAR_UUID_ON)) {
      if (w[i].val.b) {
        if (k == 0)
          empiler(SYS_AMPLI, CMD_VOL_PLUS, trames_volume, "Volume +");
        else
          empiler(SYS_AMPLI, CMD_VOL_MOINS, trames_volume, "Volume -");
        remise_a[k] = (esphome::millis() + REMISE_MS) | 1u;
      }
    } else if (est(hc, CXA_CHAR_CONF_NAME) && w[i].val.s) {
      nvs_ecrire_str(k == 0 ? "nom_vp" : "nom_vm", w[i].val.s);
    }
  }
  return HAP_SUCCESS;
}

// ---------------------------------------------------------------------------
//  Création de l'accessoire (à appeler avant hap_start, donc dans on_boot)
// ---------------------------------------------------------------------------
inline void demarrer(int t_marche, int t_volume, int t_muet, int t_entree, const char *nom_defaut) {
  trames_marche = t_marche;
  trames_volume = t_volume;
  trames_muet = t_muet;
  trames_entree = t_entree;

  hap_acc_t *acc = hap_get_first_acc();  // accessoire principal créé par homekit_base
  if (!acc) {
    ESP_LOGE(TAG, "Accessoire HomeKit principal introuvable");
    return;
  }

  // Service Téléviseur
  const std::string nom_tv = nvs_lire_str("nom_tv", nom_defaut);
  s_tv = hap_serv_create((char *) CXA_SERV_TV);
  c_active = hap_char_uint8_create((char *) CXA_CHAR_ACTIVE, P_RW, 0);
  c_active_id = hap_char_uint32_create((char *) CXA_CHAR_ACTIVE_ID, P_RW, ENTREES[0].id);
  c_tv_nom = hap_char_string_create((char *) CXA_CHAR_CONF_NAME, P_RW, (char *) nom_tv.c_str());
  hap_serv_add_char(s_tv, c_active);
  hap_serv_add_char(s_tv, c_active_id);
  hap_serv_add_char(s_tv, c_tv_nom);
  hap_serv_add_char(s_tv, hap_char_string_create((char *) CXA_CHAR_NAME, HAP_CHAR_PERM_PR, (char *) nom_defaut));
  hap_serv_add_char(s_tv, hap_char_uint8_create((char *) CXA_CHAR_SLEEP_DISC, P_R, 1));
  hap_serv_add_char(s_tv, hap_char_uint8_create((char *) CXA_CHAR_REMOTE_KEY, P_W, 0));
  hap_serv_set_write_cb(s_tv, ecrire_tv);
  hap_serv_mark_primary(s_tv);
  hap_acc_add_serv(acc, s_tv);

  // Haut-parleur du téléviseur : volume relatif et muet
  s_hp = hap_serv_create((char *) CXA_SERV_HP);
  c_mute = hap_char_bool_create((char *) CXA_CHAR_MUTE, P_RW, false);
  hap_serv_add_char(s_hp, c_mute);
  hap_serv_add_char(s_hp, hap_char_uint8_create((char *) CXA_CHAR_ACTIVE, P_RW, 1));
  hap_serv_add_char(s_hp, hap_char_uint8_create((char *) CXA_CHAR_VOL_TYPE, P_R, 1));  // relatif
  hap_serv_add_char(s_hp, hap_char_uint8_create((char *) CXA_CHAR_VOL_SEL, P_W, 0));
  hap_serv_set_write_cb(s_hp, ecrire_hp);
  hap_acc_add_serv(acc, s_hp);
  hap_serv_link_serv(s_tv, s_hp);

  // Entrées
  char cle[8];
  for (size_t k = 0; k < NB_ENTREES; k++) {
    const Entree &e = ENTREES[k];
    snprintf(cle, sizeof(cle), "n%u", (unsigned) e.id);
    const std::string nom = nvs_lire_str(cle, e.nom);
    snprintf(cle, sizeof(cle), "v%u", (unsigned) e.id);
    const uint8_t vis = nvs_lire_u8(cle, 0);
    hap_serv_t *s = hap_serv_create((char *) CXA_SERV_ENTREE);
    hap_serv_add_char(s, hap_char_string_create((char *) CXA_CHAR_NAME, HAP_CHAR_PERM_PR, (char *) e.nom));
    hap_serv_add_char(s, hap_char_string_create((char *) CXA_CHAR_CONF_NAME, P_RW, (char *) nom.c_str()));
    hap_serv_add_char(s, hap_char_uint8_create((char *) CXA_CHAR_SRC_TYPE, P_R, e.type));
    hap_serv_add_char(s, hap_char_uint8_create((char *) CXA_CHAR_IS_CONF, P_RW, 1));
    hap_serv_add_char(s, hap_char_uint8_create((char *) CXA_CHAR_CUR_VIS, P_R, vis));
    hap_serv_add_char(s, hap_char_uint8_create((char *) CXA_CHAR_TGT_VIS, P_RW, vis));
    hap_serv_add_char(s, hap_char_uint32_create((char *) CXA_CHAR_IDENT, HAP_CHAR_PERM_PR, e.id));
    hap_serv_set_priv(s, (void *) (uintptr_t) k);
    hap_serv_set_write_cb(s, ecrire_entree);
    hap_acc_add_serv(acc, s);
    hap_serv_link_serv(s_tv, s);
    s_entrees[k] = s;
  }

  // Boutons Volume plus / Volume moins (ajoutés après les entrées pour ne pas
  // décaler les identifiants HomeKit existants)
  const char *noms_vol[2] = {"Volume plus", "Volume moins"};
  const char *cles_vol[2] = {"nom_vp", "nom_vm"};
  for (int k = 0; k < 2; k++) {
    const std::string nom = nvs_lire_str(cles_vol[k], noms_vol[k]);
    hap_serv_t *s = hap_serv_switch_create(false);
    hap_serv_add_char(s, hap_char_name_create((char *) noms_vol[k]));
    hap_serv_add_char(s, hap_char_string_create((char *) CXA_CHAR_CONF_NAME, P_RW, (char *) nom.c_str()));
    c_vol_on[k] = hap_serv_get_char_by_uuid(s, HAP_CHAR_UUID_ON);
    hap_serv_set_priv(s, (void *) (uintptr_t) k);
    hap_serv_set_write_cb(s, ecrire_volume);
    hap_acc_add_serv(acc, s);
  }
  ESP_LOGI(TAG, "Accessoire Téléviseur « %s » prêt (%u entrées, volume + et -)", nom_tv.c_str(), (unsigned) NB_ENTREES);
}

// ---------------------------------------------------------------------------
//  Boucle ESPHome : envoie les ordres en attente (appelée par un interval)
// ---------------------------------------------------------------------------
inline void traiter(const std::function<void(int, int, int, const std::string &)> &envoyer) {
  // Les boutons Volume plus / moins se remettent à off tout seuls.
  for (int k = 0; k < 2; k++) {
    const uint32_t t = remise_a[k];
    if (t && (int32_t) (esphome::millis() - t) >= 0) {
      remise_a[k] = 0;
      hap_val_t off;
      off.b = false;
      if (c_vol_on[k]) hap_char_update_val(c_vol_on[k], &off);
    }
  }
  if ((int32_t) (esphome::millis() - pas_avant) < 0) return;
  Ordre o;
  {
    std::lock_guard<std::mutex> l(verrou);
    if (file.empty()) return;
    o = file.front();
    file.pop_front();
  }
  envoyer(o.systeme, o.commande, o.trames, std::string(o.nom));
  if (o.marche) pas_avant = esphome::millis() + DEMARRAGE_MS;
}

// ---------------------------------------------------------------------------
//  Synchronisation depuis la page web (pour que HomeKit reflète l'état)
// ---------------------------------------------------------------------------
inline void etat_marche(bool on) { maj_u8(c_active, on ? 1 : 0); }
inline void etat_entree(uint32_t id) { maj_u8(c_active_id, id); }

}  // namespace cxa_tv
