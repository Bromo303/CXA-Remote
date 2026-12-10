// « Apple TV → Ampli » : l'ESP32 suit la mise en veille et le réveil de l'Apple TV.
//
// Protocole « Companion » d'Apple (celui de l'app Télécommande de l'iPhone), d'après
// pyatv (github.com/postlund/pyatv, licence MIT) :
//   - appairage fait une fois depuis la page web de l'ESP32 : l'Apple TV affiche un code
//     à 4 chiffres, on le tape sur la page (SRP-3072, comme l'app Télécommande) ; les
//     identifiants obtenus restent dans la mémoire flash de l'ESP32 (NVS), jamais affichés ;
//   - à chaque connexion : vérification d'appairage (X25519, Ed25519, HKDF-SHA512),
//     puis trames chiffrées ChaCha20-Poly1305 ;
//   - abonnement aux événements SystemStatus / TVSystemStatus : l'Apple TV prévient
//     elle-même à chaque passage veille <-> réveil (rien n'est interrogé en boucle).
// Tout tourne dans une tâche FreeRTOS à part, créée seulement quand la fonction est
// activée et supprimée quand on la coupe (sa mémoire est alors rendue).
#pragma once

#include <atomic>
#include <cerrno>
#include <mutex>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>

#include "sodium.h"
#include "mbedtls/bignum.h"

#ifdef ESP_PLATFORM
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_random.h"
#include "esp_netif.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mdns.h"
#include "nvs.h"
#include "esphome/core/log.h"
#if __has_include("esphome/components/esp32/crash_handler.h")
#include "esphome/components/esp32/crash_handler.h"
#endif
#define ATV_LOGI(...) ESP_LOGI("atv", __VA_ARGS__)
#define ATV_LOGW(...) ESP_LOGW("atv", __VA_ARGS__)
#define ATV_LOGD(...) ESP_LOGD("atv", __VA_ARGS__)
#else
#include <thread>
#define ATV_LOGI(...) (printf("[atv] " __VA_ARGS__), printf("\n"))
#define ATV_LOGW(...) (printf("[atv] ATTENTION " __VA_ARGS__), printf("\n"))
#define ATV_LOGD(...) (printf("[atv] " __VA_ARGS__), printf("\n"))
#endif

namespace atv {

// ---------------------------------------------------------------------------------
//  État partagé avec la boucle ESPHome
// ---------------------------------------------------------------------------------
enum Etat : int {
  INACTIF = 0,       // fonction coupée
  NON_APPAIRE,       // pas d'identifiants compilés
  RECHERCHE,         // recherche de l'Apple TV sur le réseau
  CONNEXION,         // connexion et vérification en cours
  ALLUMEE,           // Apple TV réveillée (ou économiseur d'écran)
  EN_VEILLE,         // Apple TV en veille
  CONNECTEE,         // connectée, état pas encore connu
  INTROUVABLE,       // pas de réponse sur le réseau
  REFUS,             // appairage refusé (à refaire)
  MEMOIRE,           // mémoire insuffisante : on attend
};

inline std::atomic<bool> actif{false};       // interrupteur « Apple TV -> Ampli »
inline std::atomic<int> etat{INACTIF};

// ---------------------------------------------------------------------------------
//  Miettes : dernière étape franchie par la tâche Apple TV, gardée en mémoire RTC (elle survit
//  à un plantage). Au démarrage suivant, on sait où l'ESP32 s'est arrêté.
// ---------------------------------------------------------------------------------
#ifdef ESP_PLATFORM
static RTC_NOINIT_ATTR uint32_t miette_rtc;
#else
static uint32_t miette_rtc;
#endif
constexpr uint32_t MIETTE_MAGIE = 0xA7F00000u;
inline void miette(uint32_t etape) { miette_rtc = MIETTE_MAGIE | etape; }
inline const char *nom_etape(uint32_t e) {
  switch (e) {
    case 1: return "initialisation libsodium";
    case 2: return "début de la tâche";
    case 3: return "création de la tâche";
    case 5: return "appui sur Synchroniser reçu";
    case 10: return "début de la synchro";
    case 11: return "recherche mDNS";
    case 12: return "réponse mDNS";
    case 13: return "connexion à l'Apple TV";
    case 14: return "demande de code envoyée";
    case 15: return "réponse de l'Apple TV (sel et clé)";
    case 16: return "attente du code";
    case 17: return "calcul SRP";
    case 18: return "preuve envoyée";
    case 19: return "preuve de l'Apple TV";
    case 20: return "identité envoyée";
    case 21: return "identité de l'Apple TV";
    case 22: return "connexion d'essai";
    case 23: return "enregistrement";
    case 30: return "recherche de l'Apple TV";
    case 31: return "connexion";
    case 32: return "vérification";
    case 33: return "ouverture de session";
    case 34: return "connectée";
    case 35: return "trame reçue";
    default: return "?";
  }
}
inline std::string diag_texte;  // rempli au démarrage, lu par la page
// Relevé de plantage d'ESPHome (pile d'appels) : recopié dans le journal web toutes les 20 s, 15 fois au
// plus, pour pouvoir le lire sans câble série (il n'est sinon écrit qu'au démarrage, avant toute connexion).
inline void journal_plantage() {
#ifdef USE_ESP32_CRASH_HANDLER
  static int fois = 0;
  if (fois < 15 && esphome::esp32::crash_handler_has_data()) {
    fois++;
    esphome::esp32::crash_handler_log();
  }
#endif
}
inline void diagnostic_demarrage() {
  uint32_t m = miette_rtc;
  miette_rtc = 0;
#ifdef ESP_PLATFORM
  int r = (int) esp_reset_reason();
  const char *raison = r == ESP_RST_POWERON ? "mise sous tension" : r == ESP_RST_SW ? "redémarrage demandé"
                     : r == ESP_RST_PANIC ? "plantage" : r == ESP_RST_INT_WDT ? "chien de garde (interruptions)"
                     : r == ESP_RST_TASK_WDT ? "chien de garde (tâche bloquée)" : r == ESP_RST_WDT ? "chien de garde"
                     : r == ESP_RST_BROWNOUT ? "baisse de tension" : "autre";
#else
  const char *raison = "essai";
#endif
  char t[160];
  if ((m & 0xFFFF0000u) == MIETTE_MAGIE && (m & 0xFFFFu) != 0)
    snprintf(t, sizeof(t), "Dernier redémarrage : %s, tâche Apple TV à l'étape %u (%s)", raison, (unsigned) (m & 0xFFFFu),
             nom_etape(m & 0xFFFFu));
  else
    snprintf(t, sizeof(t), "Dernier redémarrage : %s (tâche Apple TV au repos)", raison);
  diag_texte = t;
  ATV_LOGI("%s", t);
}
inline std::atomic<int> a_faire{0};          // 1 = allumer l'ampli, 2 = le mettre en veille
inline std::atomic<bool> tache_lancee{false};
inline std::atomic<uint32_t> libre_min{0};   // mémoire libre la plus basse vue par la tâche
inline std::atomic<bool> reseau{true};       // Wi-Fi connecté (tenu à jour par la boucle ESPHome)

// Réglages (remplis par configurer())
inline std::string nom_atv;       // nom de l'Apple TV cherchée (vide = la première Apple TV trouvée)
inline std::string nom_trouve;    // nom de l'Apple TV trouvée par la dernière recherche
inline std::string adresse_fixe;  // facultatif : adresse IP imposée (sinon recherche mDNS)
inline int port_fixe = 0;         // port Companion de l'adresse imposée ou de l'indice (souvent 49153)
inline std::string adresse_indice; // facultatif : dernière adresse connue, essayée si mDNS ne répond pas
// Mémoire 8 bits (MALLOC_CAP_8BIT, celle de malloc), mesurée par la tâche une fois sa pile prise.
// Le capteur « Mémoire libre » d'ESPHome compte aussi l'IRAM (32 bits seulement) : il en montre ~28 Ko de trop.
// Une allocation ratée ferait planter (pas d'exceptions) : ces seuils gardent de la marge pour le SRP.
inline uint32_t memoire_min = 12000;      // en dessous : pas de connexion (octets libres)
inline uint32_t bloc_min = 6000;          // plus grand bloc libre exigé pour se connecter
inline uint32_t memoire_critique = 9000;  // connecté : on lâche l'Apple TV en dessous et la tâche rend sa pile
inline uint32_t bloc_critique = 4096;     // idem pour le plus grand bloc (lwIP a besoin de blocs de ~1,6 Ko)
inline uint32_t pile_tache = 9216;        // pile de la tâche « apple_tv » (octets)
inline uint32_t secondes_critiques = 3;   // manque continu (s) avant de lâcher l'Apple TV
// Vrai tant que le firmware peut encore libérer de la mémoire ailleurs (le Bluetooth, par exemple) :
// sous les seuils critiques, la tâche garde alors l'Apple TV et attend que l'autre fonction s'efface.
inline std::atomic<bool> autre_a_liberer{false};

inline const char *etat_texte() {
  switch (etat.load()) {
    case INACTIF: return "Désactivé";
    case NON_APPAIRE: return "Apple TV pas encore appairée";
    case RECHERCHE: return "Recherche de l'Apple TV…";
    case CONNEXION: return "Connexion à l'Apple TV…";
    case ALLUMEE: return "Apple TV allumée";
    case EN_VEILLE: return "Apple TV en veille";
    case CONNECTEE: return "Apple TV connectée";
    case INTROUVABLE: return "Apple TV introuvable";
    case REFUS: return "Appairage refusé (à refaire)";
    case MEMOIRE: return "En pause (mémoire)";
  }
  return "?";
}

// ---------------------------------------------------------------------------------
//  Outils : hexadécimal, TLV8, HKDF-SHA512, ChaCha20-Poly1305
// ---------------------------------------------------------------------------------
using Octets = std::vector<uint8_t>;

inline bool depuis_hex(const std::string &h, Octets &out) {
  out.clear();
  if (h.size() % 2) return false;
  for (size_t i = 0; i < h.size(); i += 2) {
    auto v = [](char c) -> int {
      if (c >= '0' && c <= '9') return c - '0';
      if (c >= 'a' && c <= 'f') return c - 'a' + 10;
      if (c >= 'A' && c <= 'F') return c - 'A' + 10;
      return -1;
    };
    int a = v(h[i]), b = v(h[i + 1]);
    if (a < 0 || b < 0) return false;
    out.push_back((uint8_t) (a * 16 + b));
  }
  return true;
}

enum Tlv : uint8_t { T_METHODE = 0, T_IDENT = 1, T_SEL = 2, T_CLE = 3, T_PREUVE = 4, T_CHIFFRE = 5,
                     T_SEQ = 6, T_ERREUR = 7, T_SIGNATURE = 10 };

inline void tlv_ajouter(Octets &o, uint8_t type, const uint8_t *d, size_t n) {
  do {  // morceaux de 255 octets au plus
    size_t m = n > 255 ? 255 : n;
    o.push_back(type);
    o.push_back((uint8_t) m);
    o.insert(o.end(), d, d + m);
    d += m;
    n -= m;
  } while (n > 0);
}
inline void tlv_ajouter(Octets &o, uint8_t type, const Octets &d) { tlv_ajouter(o, type, d.data(), d.size()); }

// Valeur d'un type dans un TLV8 (morceaux consécutifs recollés). Faux si absent.
inline bool tlv_lire(const uint8_t *d, size_t n, uint8_t type, Octets &out) {
  out.clear();
  bool trouve = false;
  int dernier = -1;
  for (size_t i = 0; i + 2 <= n;) {
    uint8_t t = d[i], l = d[i + 1];
    if (i + 2 + l > n) return false;
    if (t == type) {
      if (trouve && dernier != t) out.clear();
      out.insert(out.end(), d + i + 2, d + i + 2 + l);
      trouve = true;
    }
    dernier = t;
    i += 2 + l;
  }
  return trouve;
}

// HKDF-SHA512 (RFC 5869), 32 octets de sortie
inline void hkdf32(const char *sel, const char *info, const uint8_t *ikm, size_t ikm_n, uint8_t out[32]) {
  uint8_t prk[64], t[64];
  crypto_auth_hmacsha512_state st;
  crypto_auth_hmacsha512_init(&st, (const uint8_t *) sel, strlen(sel));
  crypto_auth_hmacsha512_update(&st, ikm, ikm_n);
  crypto_auth_hmacsha512_final(&st, prk);
  crypto_auth_hmacsha512_init(&st, prk, sizeof(prk));
  crypto_auth_hmacsha512_update(&st, (const uint8_t *) info, strlen(info));
  const uint8_t un = 1;
  crypto_auth_hmacsha512_update(&st, &un, 1);
  crypto_auth_hmacsha512_final(&st, t);
  memcpy(out, t, 32);
  sodium_memzero(prk, sizeof(prk));
  sodium_memzero(t, sizeof(t));
}

// Nonce de l'appairage : 4 zéros + 8 caractères (« PV-Msg02 »…)
inline void nonce_texte(const char *s, uint8_t n[12]) {
  memset(n, 0, 4);
  memcpy(n + 4, s, 8);
}
// Nonce des trames : compteur sur 12 octets, petit-boutiste
inline void nonce_compteur(uint64_t c, uint8_t n[12]) {
  memset(n, 0, 12);
  for (int i = 0; i < 8; i++) n[i] = (uint8_t) (c >> (8 * i));
}

// ---------------------------------------------------------------------------------
//  OPACK (format de sérialisation d'Apple) : juste ce qu'il faut ici
// ---------------------------------------------------------------------------------
struct Opack {
  Octets o;
  void dict(int n) { o.push_back((uint8_t) (0xE0 + n)); }    // n < 15
  void liste(int n) { o.push_back((uint8_t) (0xD0 + n)); }   // n < 15
  void vrai_faux(bool v) { o.push_back(v ? 1 : 2); }
  void entier(uint64_t v) {
    if (v < 0x28) { o.push_back((uint8_t) (v + 8)); return; }
    int n = v <= 0xFF ? 1 : v <= 0xFFFF ? 2 : v <= 0xFFFFFFFFull ? 4 : 8;
    o.push_back((uint8_t) (n == 1 ? 0x30 : n == 2 ? 0x31 : n == 4 ? 0x32 : 0x33));
    for (int i = 0; i < n; i++) o.push_back((uint8_t) (v >> (8 * i)));
  }
  void texte(const std::string &s) {
    if (s.size() <= 0x20) o.push_back((uint8_t) (0x40 + s.size()));
    else { o.push_back(0x61); o.push_back((uint8_t) s.size()); }   // < 256 ici
    o.insert(o.end(), s.begin(), s.end());
  }
  void donnees(const Octets &d) {
    if (d.size() <= 0x20) o.push_back((uint8_t) (0x70 + d.size()));
    else if (d.size() <= 0xFF) { o.push_back(0x91); o.push_back((uint8_t) d.size()); }
    else { o.push_back(0x92); o.push_back((uint8_t) d.size()); o.push_back((uint8_t) (d.size() >> 8)); }
    o.insert(o.end(), d.begin(), d.end());
  }
};

// Lecture OPACK en petit arbre (les trames reçues font quelques centaines d'octets).
struct Valeur {
  enum Type : uint8_t { RIEN, BOOLEEN, ENTIER, REEL, TEXTE, DONNEES, UUID, LISTE, DICT } type = RIEN;
  int64_t entier = 0;
  std::string octets;              // texte ou données
  std::vector<Valeur> enfants;     // liste, ou dict à plat : clé, valeur, clé, valeur…

  const Valeur *cle(const char *k) const {
    if (type != DICT) return nullptr;
    for (size_t i = 0; i + 1 < enfants.size(); i += 2)
      if (enfants[i].type == TEXTE && enfants[i].octets == k) return &enfants[i + 1];
    return nullptr;
  }
};

struct LecteurOpack {
  const uint8_t *d;
  size_t n, i = 0;
  std::vector<Valeur> table;  // objets déjà vus (références 0xA0…0xC4)
  int profondeur = 0;
  bool erreur = false;

  LecteurOpack(const uint8_t *d_, size_t n_) : d(d_), n(n_) {}

  bool dispo(size_t k) {
    if (i + k > n) { erreur = true; return false; }
    return true;
  }
  uint64_t le(size_t k) {
    uint64_t v = 0;
    for (size_t j = 0; j < k; j++) v |= (uint64_t) d[i + j] << (8 * j);
    i += k;
    return v;
  }
  void retenir(const Valeur &v) {
    for (auto &t : table)
      if (t.type == v.type && t.entier == v.entier && t.octets == v.octets) return;
    table.push_back(v);
  }
  Valeur lire() {
    Valeur v;
    if (erreur || !dispo(1) || ++profondeur > 12) { erreur = true; return v; }
    uint8_t c = d[i++];
    bool retenue = true;
    if (c == 0x01 || c == 0x02) { v.type = Valeur::BOOLEEN; v.entier = c == 0x01; retenue = false; }
    else if (c == 0x04) { retenue = false; }
    else if (c == 0x05) { if (dispo(16)) { v.type = Valeur::UUID; v.octets.assign((const char *) d + i, 16); i += 16; } }
    else if (c == 0x06) { if (dispo(8)) { v.type = Valeur::ENTIER; v.entier = (int64_t) le(8); } }
    else if (c >= 0x08 && c <= 0x2F) { v.type = Valeur::ENTIER; v.entier = c - 8; retenue = false; }
    else if (c == 0x35) { if (dispo(4)) { v.type = Valeur::REEL; v.octets.assign((const char *) d + i, 4); i += 4; } }
    else if (c == 0x36) { if (dispo(8)) { v.type = Valeur::REEL; v.octets.assign((const char *) d + i, 8); i += 8; } }
    else if ((c & 0xF0) == 0x30) {
      size_t k = (size_t) 1 << (c & 0x0F);
      if (k <= 8 && dispo(k)) { v.type = Valeur::ENTIER; v.entier = (int64_t) le(k); } else erreur = true;
    }
    else if (c >= 0x40 && c <= 0x60) {
      size_t l = c - 0x40;
      if (dispo(l)) { v.type = Valeur::TEXTE; v.octets.assign((const char *) d + i, l); i += l; }
    }
    else if (c > 0x60 && c <= 0x64) {
      size_t k = c & 0x0F;
      if (dispo(k)) { size_t l = (size_t) le(k); if (dispo(l)) { v.type = Valeur::TEXTE; v.octets.assign((const char *) d + i, l); i += l; } }
    }
    else if (c >= 0x70 && c <= 0x90) {
      size_t l = c - 0x70;
      if (dispo(l)) { v.type = Valeur::DONNEES; v.octets.assign((const char *) d + i, l); i += l; }
    }
    else if (c >= 0x91 && c <= 0x94) {
      size_t k = (size_t) 1 << ((c & 0x0F) - 1);
      if (dispo(k)) { size_t l = (size_t) le(k); if (dispo(l)) { v.type = Valeur::DONNEES; v.octets.assign((const char *) d + i, l); i += l; } }
    }
    else if ((c & 0xF0) == 0xD0 || (c & 0xE0) == 0xE0) {
      bool dict = (c & 0xF0) != 0xD0;
      v.type = dict ? Valeur::DICT : Valeur::LISTE;
      int compte = c & 0x0F;
      retenue = false;
      if (compte == 0x0F) {  // longueur libre, terminée par 0x03
        while (!erreur && dispo(1) && d[i] != 0x03) {
          v.enfants.push_back(lire());
          if (dict) v.enfants.push_back(lire());
        }
        if (!erreur) i++;
      } else {
        for (int k = 0; k < compte && !erreur; k++) {
          v.enfants.push_back(lire());
          if (dict) v.enfants.push_back(lire());
        }
      }
    }
    else if (c >= 0xA0 && c <= 0xC0) {
      size_t k = c - 0xA0;
      if (k < table.size()) v = table[k]; else erreur = true;
      retenue = false;
    }
    else if (c >= 0xC1 && c <= 0xC4) {
      size_t k = c - 0xC0;
      if (dispo(k)) { size_t u = (size_t) le(k); if (u < table.size()) v = table[u]; else erreur = true; }
      retenue = false;
    }
    else erreur = true;
    if (retenue && !erreur && v.type != Valeur::RIEN) retenir(v);
    profondeur--;
    return v;
  }
};

// ---------------------------------------------------------------------------------
//  Connexion Companion
// ---------------------------------------------------------------------------------
enum Trame : uint8_t { PS_START = 3, PS_NEXT = 4, PV_START = 5, PV_NEXT = 6, E_OPACK = 8 };
constexpr size_t TRAME_MAX = 4096;  // au-delà, la trame est ignorée (sans être déchiffrée)

struct Identifiants {
  uint8_t ltpk[32];        // clé publique de l'Apple TV
  uint8_t ltsk[64];        // clé de signature de l'ESP32 (graine + publique)
  std::string atv_id;      // identifiant de l'Apple TV
  std::string client_id;   // identifiant de l'ESP32 auprès de l'Apple TV
};

class Session {
 public:
  int fd = -1;
  bool chiffre = false;
  uint8_t cle_out[32], cle_in[32];
  uint64_t compteur_out = 0, compteur_in = 0;
  uint32_t xid = 0;
  Octets tampon;

  ~Session() { fermer(); }
  void fermer() {
    if (fd >= 0) { ::close(fd); fd = -1; }
    chiffre = false;
    compteur_out = compteur_in = 0;
    sodium_memzero(cle_out, 32);
    sodium_memzero(cle_in, 32);
    tampon.clear();
    tampon.shrink_to_fit();
    a_sauter_ = 0;
  }

  bool connecter(const char *ip, int port) {
    fermer();
    struct sockaddr_in sa = {};
    sa.sin_family = AF_INET;
    sa.sin_port = htons(port);
    if (inet_pton(AF_INET, ip, &sa.sin_addr) != 1) return false;
    fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return false;
    // Connexion avec délai : socket non bloquante le temps du connect
    int fl = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, fl | O_NONBLOCK);
    int r = ::connect(fd, (struct sockaddr *) &sa, sizeof(sa));
    if (r < 0 && errno != EINPROGRESS) { fermer(); return false; }
    if (r < 0) {
      fd_set w;
      FD_ZERO(&w);
      FD_SET(fd, &w);
      struct timeval tv = {5, 0};
      if (::select(fd + 1, nullptr, &w, nullptr, &tv) <= 0) { fermer(); return false; }
      int err = 0;
      socklen_t l = sizeof(err);
      getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &l);
      if (err) { fermer(); return false; }
    }
    fcntl(fd, F_SETFL, fl & ~O_NONBLOCK);
    int un = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &un, sizeof(un));
    setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &un, sizeof(un));
#if defined(TCP_KEEPIDLE) && defined(TCP_KEEPINTVL) && defined(TCP_KEEPCNT)
    int idle = 60, intvl = 10, cnt = 3;  // liaison morte détectée en ~90 s
    setsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE, &idle, sizeof(idle));
    setsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &intvl, sizeof(intvl));
    setsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT, &cnt, sizeof(cnt));
#endif
    return true;
  }

  bool ecrire_tout(const uint8_t *d, size_t n) {
    while (n > 0) {
      ssize_t k = ::send(fd, d, n, 0);
      if (k <= 0) return false;
      d += k;
      n -= (size_t) k;
    }
    return true;
  }

  bool envoyer(uint8_t type, const Octets &donnees) {
    if (fd < 0) return false;
    size_t l = donnees.size() + (chiffre && !donnees.empty() ? 16 : 0);
    Octets t;
    t.reserve(4 + l);
    t.push_back(type);
    t.push_back((uint8_t) (l >> 16));
    t.push_back((uint8_t) (l >> 8));
    t.push_back((uint8_t) l);
    if (chiffre && !donnees.empty()) {
      t.resize(4 + l);
      uint8_t n[12];
      nonce_compteur(compteur_out++, n);
      unsigned long long cl = 0;
      crypto_aead_chacha20poly1305_ietf_encrypt(t.data() + 4, &cl, donnees.data(), donnees.size(), t.data(), 4,
                                                nullptr, n, cle_out);
    } else {
      t.insert(t.end(), donnees.begin(), donnees.end());
    }
    return ecrire_tout(t.data(), t.size());
  }

  // Envoie un dictionnaire OPACK déjà ouvert par l'appelant (il reste à ajouter « _x »)
  bool envoyer_opack(uint8_t type, Opack &m) {
    m.texte("_x");
    m.entier(xid++);
    return envoyer(type, m.o);
  }

  // Lit une trame complète (délai en ms). 1 = trame, 0 = rien dans le délai, -1 = erreur.
  int lire(uint8_t &type, Octets &donnees, int delai_ms) {
    for (;;) {
      if (a_sauter_ == 0 && tampon.size() >= 4) {
        size_t l = ((size_t) tampon[1] << 16) | ((size_t) tampon[2] << 8) | tampon[3];
        if (l > TRAME_MAX) {
          // Trop grande pour la mémoire de l'ESP32 : on la jette octet par octet, sans la
          // garder (le compteur de chiffrement avance quand même d'une trame)
          ATV_LOGD("Trame de %u octets ignorée", (unsigned) l);
          tampon.erase(tampon.begin(), tampon.begin() + 4);
          if (chiffre) compteur_in++;
          a_sauter_ = l;
        } else if (tampon.size() >= 4 + l) {
          type = tampon[0];
          if (chiffre && l > 0) {
            if (l < 16) return -1;
            donnees.resize(l - 16);
            uint8_t n[12];
            nonce_compteur(compteur_in++, n);
            unsigned long long ml = 0;
            if (crypto_aead_chacha20poly1305_ietf_decrypt(donnees.data(), &ml, nullptr, tampon.data() + 4, l,
                                                          tampon.data(), 4, n, cle_in) != 0) {
              ATV_LOGW("Trame illisible (déchiffrement)");
              return -1;
            }
          } else {
            donnees.assign(tampon.begin() + 4, tampon.begin() + 4 + l);
          }
          tampon.erase(tampon.begin(), tampon.begin() + 4 + l);
          return 1;
        }
      }
      if (a_sauter_ > 0 && !tampon.empty()) {
        size_t k = tampon.size() < a_sauter_ ? tampon.size() : a_sauter_;
        tampon.erase(tampon.begin(), tampon.begin() + k);
        a_sauter_ -= k;
        continue;
      }
      int r = recevoir(delai_ms);
      if (r <= 0) return r;
    }
  }

 private:
  size_t a_sauter_ = 0;  // octets d'une trame trop grande qu'il reste à jeter

  // 1 = octets reçus, 0 = délai écoulé, -1 = connexion fermée
  int recevoir(int delai_ms) {
    fd_set rd;
    FD_ZERO(&rd);
    FD_SET(fd, &rd);
    struct timeval tv = {delai_ms / 1000, (delai_ms % 1000) * 1000};
    int s = ::select(fd + 1, &rd, nullptr, nullptr, &tv);
    if (s < 0) return errno == EINTR ? 0 : -1;
    if (s == 0) return 0;
    uint8_t b[512];
    ssize_t k = ::recv(fd, b, sizeof(b), 0);
    if (k <= 0) return -1;
    tampon.insert(tampon.end(), b, b + k);
    return 1;
  }
};

// Attend une trame d'un type donné (les autres sont ignorées), avec délai en ms
inline bool attendre(Session &s, uint8_t voulu, Octets &donnees, int delai_ms) {
  for (int essais = 0; essais < 20; essais++) {
    uint8_t type = 0;
    int r = s.lire(type, donnees, delai_ms);
    if (r <= 0) return false;
    if (type == voulu) return true;
  }
  return false;
}

// Vérification d'appairage (« pair-verify ») puis passage en trames chiffrées.
// verif_refusee : vrai seulement si l'Apple TV a vraiment refusé nos identifiants. Une coupure
// réseau (pas de réponse, envoi raté) n'est pas un refus : on réessaie comme d'habitude.
inline bool verif_refusee = false;
inline bool verifier(Session &s, const Identifiants &id) {
  verif_refusee = false;
  uint8_t sk[32], pk[32];
  randombytes_buf(sk, 32);
  crypto_scalarmult_base(pk, sk);

  {
    Octets tlv;
    const uint8_t un = 1;
    tlv_ajouter(tlv, T_SEQ, &un, 1);
    tlv_ajouter(tlv, T_CLE, pk, 32);
    Opack m;
    m.dict(3);
    m.texte("_pd"); m.donnees(tlv);
    m.texte("_auTy"); m.entier(4);
    if (!s.envoyer_opack(PV_START, m)) return false;
  }
  Octets r;
  if (!attendre(s, PV_NEXT, r, 5000)) { ATV_LOGW("Pas de réponse à la vérification"); return false; }
  LecteurOpack lo(r.data(), r.size());
  Valeur v = lo.lire();
  const Valeur *pd = v.cle("_pd");
  if (lo.erreur || !pd || pd->type != Valeur::DONNEES) return false;
  const uint8_t *pdd = (const uint8_t *) pd->octets.data();
  Octets cle_atv, chiffre, err;
  if (tlv_lire(pdd, pd->octets.size(), T_ERREUR, err)) {
    ATV_LOGW("Vérification refusée par l'Apple TV");
    verif_refusee = true;
    return false;
  }
  if (!tlv_lire(pdd, pd->octets.size(), T_CLE, cle_atv) || cle_atv.size() != 32 ||
      !tlv_lire(pdd, pd->octets.size(), T_CHIFFRE, chiffre) || chiffre.size() < 16)
    return false;

  uint8_t partage[32], cle_session[32], n[12];
  if (crypto_scalarmult(partage, sk, cle_atv.data()) != 0) return false;
  sodium_memzero(sk, 32);
  hkdf32("Pair-Verify-Encrypt-Salt", "Pair-Verify-Encrypt-Info", partage, 32, cle_session);

  Octets clair(chiffre.size() - 16);
  unsigned long long cl = 0;
  nonce_texte("PV-Msg02", n);
  if (crypto_aead_chacha20poly1305_ietf_decrypt(clair.data(), &cl, nullptr, chiffre.data(), chiffre.size(), nullptr,
                                                0, n, cle_session) != 0) {
    ATV_LOGW("Vérification : message de l'Apple TV illisible");
    verif_refusee = true;
    return false;
  }
  Octets ident, sig;
  if (!tlv_lire(clair.data(), clair.size(), T_IDENT, ident) || !tlv_lire(clair.data(), clair.size(), T_SIGNATURE, sig) ||
      sig.size() != 64)
    return false;
  if (std::string(ident.begin(), ident.end()) != id.atv_id) { ATV_LOGW("Ce n'est pas l'Apple TV appairée"); return false; }
  Octets info;
  info.insert(info.end(), cle_atv.begin(), cle_atv.end());
  info.insert(info.end(), ident.begin(), ident.end());
  info.insert(info.end(), pk, pk + 32);
  if (crypto_sign_verify_detached(sig.data(), info.data(), info.size(), id.ltpk) != 0) {
    ATV_LOGW("Signature de l'Apple TV invalide");
    verif_refusee = true;
    return false;
  }

  // Notre réponse : identifiant + signature, chiffrés
  Octets mien;
  mien.insert(mien.end(), pk, pk + 32);
  mien.insert(mien.end(), id.client_id.begin(), id.client_id.end());
  mien.insert(mien.end(), cle_atv.begin(), cle_atv.end());
  uint8_t ma_sig[64];
  crypto_sign_detached(ma_sig, nullptr, mien.data(), mien.size(), id.ltsk);
  Octets tlv3;
  tlv_ajouter(tlv3, T_IDENT, (const uint8_t *) id.client_id.data(), id.client_id.size());
  tlv_ajouter(tlv3, T_SIGNATURE, ma_sig, 64);
  Octets enc(tlv3.size() + 16);
  nonce_texte("PV-Msg03", n);
  crypto_aead_chacha20poly1305_ietf_encrypt(enc.data(), &cl, tlv3.data(), tlv3.size(), nullptr, 0, nullptr, n,
                                            cle_session);
  {
    Octets tlv;
    const uint8_t trois = 3;
    tlv_ajouter(tlv, T_SEQ, &trois, 1);
    tlv_ajouter(tlv, T_CHIFFRE, enc);
    Opack m;
    m.dict(2);
    m.texte("_pd"); m.donnees(tlv);
    if (!s.envoyer_opack(PV_NEXT, m)) return false;
  }
  if (!attendre(s, PV_NEXT, r, 5000)) return false;
  {
    LecteurOpack l2(r.data(), r.size());
    Valeur v2 = l2.lire();
    const Valeur *pd2 = v2.cle("_pd");
    if (pd2 && pd2->type == Valeur::DONNEES &&
        tlv_lire((const uint8_t *) pd2->octets.data(), pd2->octets.size(), T_ERREUR, err)) {
      ATV_LOGW("Appairage refusé par l'Apple TV");
      verif_refusee = true;
      return false;
    }
  }
  hkdf32("", "ClientEncrypt-main", partage, 32, s.cle_out);
  hkdf32("", "ServerEncrypt-main", partage, 32, s.cle_in);
  sodium_memzero(partage, 32);
  sodium_memzero(cle_session, 32);
  s.chiffre = true;
  s.compteur_out = s.compteur_in = 0;
  return true;
}

inline void traiter_trame(const Octets &d);

// Requête « _t = 2 » : {"_i": nom, "_t": 2, "_c": contenu, "_x": n}
inline bool requete(Session &s, const char *nom, const Octets &contenu) {
  Opack m;
  m.dict(4);
  m.texte("_i"); m.texte(nom);
  m.texte("_t"); m.entier(2);
  m.texte("_c"); m.o.insert(m.o.end(), contenu.begin(), contenu.end());
  return s.envoyer_opack(E_OPACK, m);
}
// Événement « _t = 1 »
inline bool evenement(Session &s, const char *nom, const Octets &contenu) {
  Opack m;
  m.dict(4);
  m.texte("_i"); m.texte(nom);
  m.texte("_t"); m.entier(1);
  m.texte("_c"); m.o.insert(m.o.end(), contenu.begin(), contenu.end());
  return s.envoyer_opack(E_OPACK, m);
}

// Identifiant stable de l'ESP32 pour l'Apple TV (« _i » : sans lui, pas de TVSystemStatus)
inline std::string rp_id(const Identifiants &id) {
  uint8_t h[32];
  crypto_hash_sha256(h, (const uint8_t *) id.client_id.data(), id.client_id.size());
  char t[13];
  for (int k = 0; k < 6; k++) snprintf(t + 2 * k, 3, "%02x", h[k]);
  return std::string(t);
}

// Requête puis attente de sa réponse (« _t = 3 », même « _x ») ; les autres trames
// reçues entre-temps sont traitées normalement. Faux si la liaison tombe.
inline bool echanger(Session &s, const char *nom, const Octets &contenu, int delai_ms = 3000) {
  const uint32_t x = s.xid;
  if (!requete(s, nom, contenu)) return false;
  for (int essais = 0; essais < 20; essais++) {
    uint8_t type = 0;
    Octets d;
    int r = s.lire(type, d, delai_ms);
    if (r < 0) return false;
    if (r == 0) { ATV_LOGD("%s : pas de réponse", nom); return true; }  // on continue quand même
    if (type != E_OPACK) continue;
    traiter_trame(d);
    LecteurOpack lo(d.data(), d.size());
    Valeur v = lo.lire();
    const Valeur *t = v.cle("_t"), *vx = v.cle("_x");
    if (t && t->type == Valeur::ENTIER && t->entier == 3 && vx && vx->type == Valeur::ENTIER && (uint32_t) vx->entier == x) {
      const Valeur *em = v.cle("_em");
      if (em && em->type == Valeur::TEXTE) ATV_LOGD("%s : %s", nom, em->octets.c_str());
      return true;
    }
  }
  return true;
}

inline bool ouvrir_session(Session &s, const Identifiants &id) {
  // Présentation (mêmes valeurs que pyatv)
  Opack c;
  c.dict(10);
  c.texte("_bf"); c.entier(0);
  c.texte("_cf"); c.entier(512);
  c.texte("_clFl"); c.entier(128);
  c.texte("_i"); c.texte(rp_id(id));
  c.texte("_idsID"); c.donnees(Octets(id.client_id.begin(), id.client_id.end()));
  c.texte("_pubID"); c.texte("FF:70:79:61:74:76");
  c.texte("_sf"); c.entier(256);
  c.texte("_sv"); c.texte("170.18");
  c.texte("model"); c.texte("iPhone10,6");
  c.texte("name"); c.texte("CXA Remote");
  if (!echanger(s, "_systemInfo", c.o)) return false;

  Opack ss;
  ss.dict(2);
  ss.texte("_srvT"); ss.texte("com.apple.tvremoteservices");
  ss.texte("_sid"); ss.entier(randombytes_random());
  if (!echanger(s, "_sessionStart", ss.o)) return false;

  Opack tv;
  tv.dict(1);
  tv.texte("ProtocolVersionKey"); tv.texte("1.2");
  if (!echanger(s, "TVRCSessionStart", tv.o)) return false;

  for (const char *e : {"SystemStatus", "TVSystemStatus"}) {
    Opack in;
    in.dict(1);
    in.texte("_regEvents"); in.liste(1); in.texte(e);
    if (!evenement(s, "_interest", in.o)) return false;
  }
  // État de départ (les tvOS récents peuvent ne plus répondre : les événements suffisent)
  Opack vide;
  vide.dict(0);
  return echanger(s, "FetchAttentionState", vide.o);
}

// ---------------------------------------------------------------------------------
//  Suivi de l'état (appelé par la tâche à chaque état reçu)
// ---------------------------------------------------------------------------------
// -1 = inconnu (au démarrage : le premier état connu ne déclenche rien)
inline std::atomic<int> dernier{-1};   // 1 = allumée, 0 = en veille

inline void nouvel_etat(int systeme) {   // 1 endormie, 2 économiseur, 3 réveillée, 4 inactive
  int on;
  if (systeme == 1) on = 0;
  else if (systeme >= 2 && systeme <= 4) on = 1;
  else return;
  etat = on ? ALLUMEE : EN_VEILLE;
  int avant = dernier.exchange(on);
  if (avant == on) return;
  if (avant < 0) {
    ATV_LOGI("Apple TV %s (état de départ, rien n'est envoyé)", on ? "allumée" : "en veille");
    return;
  }
  ATV_LOGI("Apple TV %s : ampli %s", on ? "réveillée" : "en veille", on ? "allumé" : "mis en veille");
  if (actif.load()) a_faire = on ? 1 : 2;
}

// Traite une trame OPACK reçue : seuls les états de veille / réveil comptent ici
inline void traiter_trame(const Octets &d) {
  LecteurOpack lo(d.data(), d.size());
  Valeur v = lo.lire();
  if (lo.erreur || v.type != Valeur::DICT) return;
  const Valeur *t = v.cle("_t");
  const Valeur *i = v.cle("_i");
  const Valeur *c = v.cle("_c");
  if (!t || t->type != Valeur::ENTIER) return;
  // Événement SystemStatus / TVSystemStatus, ou réponse à FetchAttentionState
  if (c && c->type == Valeur::DICT) {
    const Valeur *st = c->cle("state");
    bool est_etat = (t->entier == 1 && i && i->type == Valeur::TEXTE &&
                     (i->octets == "SystemStatus" || i->octets == "TVSystemStatus")) ||
                    t->entier == 3;
    if (est_etat && st && st->type == Valeur::ENTIER) nouvel_etat((int) st->entier);
  }
}

// ---------------------------------------------------------------------------------
//  Recherche de l'Apple TV sur le réseau (mDNS, service _companion-link._tcp)
// ---------------------------------------------------------------------------------
#ifdef ESP_PLATFORM
// Une Apple TV annonce « rpMd=AppleTV… » ; les Mac et iPhone ont aussi ce service
inline bool est_apple_tv(const mdns_result_t *r) {
  for (size_t k = 0; k < r->txt_count; k++)
    if (r->txt[k].key && strcmp(r->txt[k].key, "rpMd") == 0 && r->txt[k].value &&
        strncmp(r->txt[k].value, "AppleTV", 7) == 0)
      return true;
  return false;
}
#endif

inline bool trouver(std::string &ip, int &port) {
  nom_trouve = nom_atv.empty() ? "Apple TV" : nom_atv;
  if (!adresse_fixe.empty()) {
    ip = adresse_fixe;
    port = port_fixe > 0 ? port_fixe : 49153;
    return true;
  }
#ifdef ESP_PLATFORM
  mdns_result_t *res = nullptr;
  bool ok = false;
  esp_err_t er = mdns_query_ptr("_companion-link", "_tcp", 3000, 10, &res);
  miette(12);
  if (er == ESP_OK && res) {
    for (mdns_result_t *r = res; r && !ok; r = r->next) {
      // Par son nom si on le connaît, sinon la première Apple TV qui répond
      if (!nom_atv.empty() ? (!r->instance_name || strcasecmp(r->instance_name, nom_atv.c_str()) != 0)
                           : !est_apple_tv(r))
        continue;
      for (mdns_ip_addr_t *a = r->addr; a; a = a->next) {
        if (a->addr.type != ESP_IPADDR_TYPE_V4) continue;
        char t[16];
        snprintf(t, sizeof(t), IPSTR, IP2STR(&a->addr.u_addr.ip4));
        ip = t;
        ok = true;
        break;
      }
      if (!ok && r->hostname) {  // adresse absente de la réponse : on la demande
        esp_ip4_addr_t a4 = {};
        if (mdns_query_a(r->hostname, 2000, &a4) == ESP_OK) {
          char t[16];
          snprintf(t, sizeof(t), IPSTR, IP2STR(&a4));
          ip = t;
          ok = true;
        }
      }
      if (ok) {
        port = r->port;
        nom_trouve = r->instance_name ? r->instance_name : "Apple TV";
      }
    }
    mdns_query_results_free(res);
  }
  if (ok) {
    adresse_indice = ip;  // retenue pour la prochaine fois si mDNS ne répond pas
    port_fixe = port;
    return true;
  }
#endif
  if (!adresse_indice.empty()) {
    ATV_LOGD("Pas de réponse mDNS, essai à la dernière adresse connue");
    ip = adresse_indice;
    port = port_fixe > 0 ? port_fixe : 49153;
    return true;
  }
  return false;
}

// ---------------------------------------------------------------------------------
//  Mémoire
// ---------------------------------------------------------------------------------
inline uint32_t libre() {
#ifdef ESP_PLATFORM
  return heap_caps_get_free_size(MALLOC_CAP_8BIT);
#else
  return UINT32_MAX;
#endif
}

inline uint32_t plus_grand_bloc() {
#ifdef ESP_PLATFORM
  return heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
#else
  return UINT32_MAX;
#endif
}

// Mémoire 8 bits libre et plus grand bloc, et pile libre de la tâche (pile = appelé depuis la tâche)
inline void journal_memoire(const char *etape, bool pile = true) {
#ifdef ESP_PLATFORM
  ATV_LOGI("Mémoire 8 bits (%s) : %u libres, plus grand bloc %u, pile libre %d", etape,
           (unsigned) heap_caps_get_free_size(MALLOC_CAP_8BIT), (unsigned) heap_caps_get_largest_free_block(MALLOC_CAP_8BIT),
           pile ? (int) (uxTaskGetStackHighWaterMark(nullptr) * sizeof(StackType_t)) : -1);
#else
  (void) etape; (void) pile;
#endif
}

inline bool memoire_ok() {
#ifdef ESP_PLATFORM
  uint32_t libre = heap_caps_get_free_size(MALLOC_CAP_8BIT);
  uint32_t bloc = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  uint32_t m = libre_min.load();
  if (m == 0 || libre < m) libre_min = libre;
  return libre >= memoire_min && bloc >= bloc_min;
#else
  return true;
#endif
}

inline void pause_ms(int ms) {
#ifdef ESP_PLATFORM
  vTaskDelay(pdMS_TO_TICKS(ms));
#else
  std::this_thread::sleep_for(std::chrono::milliseconds(ms));
#endif
}

// ---------------------------------------------------------------------------------
//  Identifiants d'appairage, gardés dans la flash de l'ESP32 (NVS « atv_cxa »)
// ---------------------------------------------------------------------------------
struct Cles {
  uint32_t version = 0;      // CLES_VERSION quand le contenu est valable
  uint8_t ltpk[32];          // clé publique de l'Apple TV
  uint8_t graine[32];        // graine de la clé de signature de l'ESP32
  char atv_id[48];           // identifiant de l'Apple TV
  char client_id[48];        // identifiant de l'ESP32 auprès de l'Apple TV
  char nom[64];              // nom de l'Apple TV sur le réseau
  char ip[16];               // dernière adresse connue
  uint16_t port;
};
constexpr uint32_t CLES_VERSION = 0x41545631;  // « ATV1 »

inline std::mutex verrou_cles;
inline Cles cles_memo;                       // copie en mémoire (protégée par verrou_cles)
inline std::atomic<bool> appairee{false};
inline std::atomic<uint32_t> generation{0};  // change à chaque appairage ou oubli

inline bool cles_lire_flash(Cles &c) {
#ifdef ESP_PLATFORM
  nvs_handle_t h;
  if (nvs_open("atv_cxa", NVS_READONLY, &h) != ESP_OK) return false;
  size_t n = sizeof(c);
  esp_err_t e = nvs_get_blob(h, "cles", &c, &n);
  nvs_close(h);
  return e == ESP_OK && n == sizeof(c) && c.version == CLES_VERSION;
#else
  (void) c;
  return false;
#endif
}
inline bool cles_ecrire_flash(const Cles *c) {  // nullptr = effacer
#ifdef ESP_PLATFORM
  nvs_handle_t h;
  if (nvs_open("atv_cxa", NVS_READWRITE, &h) != ESP_OK) return false;
  esp_err_t e = c ? nvs_set_blob(h, "cles", c, sizeof(*c)) : nvs_erase_key(h, "cles");
  if (e == ESP_ERR_NVS_NOT_FOUND) e = ESP_OK;
  if (e == ESP_OK) e = nvs_commit(h);
  nvs_close(h);
  return e == ESP_OK;
#else
  (void) c;
  return true;
#endif
}
// Charge les identifiants au démarrage (appelé une fois depuis la boucle ESPHome)
inline void cles_charger() {
  Cles c;
  bool ok = cles_lire_flash(c);
  std::lock_guard<std::mutex> l(verrou_cles);
  if (ok) cles_memo = c; else cles_memo.version = 0;
  appairee = ok;
  generation++;
}
inline bool cles_enregistrer(const Cles &c) {
  bool ok = cles_ecrire_flash(&c);
  {
    std::lock_guard<std::mutex> l(verrou_cles);
    cles_memo = c;
  }
  appairee = true;
  generation++;
  return ok;
}
inline void cles_oublier() {
  cles_ecrire_flash(nullptr);
  {
    std::lock_guard<std::mutex> l(verrou_cles);
    sodium_memzero(&cles_memo, sizeof(cles_memo));
  }
  appairee = false;
  generation++;
}
inline bool cles_copie(Cles &c) {
  std::lock_guard<std::mutex> l(verrou_cles);
  c = cles_memo;
  return c.version == CLES_VERSION;
}
inline bool vers_identifiants(const Cles &c, Identifiants &id) {
  if (c.version != CLES_VERSION) return false;
  memcpy(id.ltpk, c.ltpk, 32);
  uint8_t pk[32];
  crypto_sign_seed_keypair(pk, id.ltsk, c.graine);
  id.atv_id = c.atv_id;
  id.client_id = c.client_id;
  return true;
}
// Pour les essais : identifiants au format pyatv « ltpk:ltsk:atv_id:client_id »
inline bool cles_depuis_texte(const std::string &t, const char *ip, int port) {
  std::vector<std::string> p;
  size_t debut = 0;
  for (size_t k = 0; k <= t.size(); k++)
    if (k == t.size() || t[k] == ':') { p.push_back(t.substr(debut, k - debut)); debut = k + 1; }
  Octets a, b, c, d;
  if (p.size() != 4 || !depuis_hex(p[0], a) || !depuis_hex(p[1], b) || !depuis_hex(p[2], c) || !depuis_hex(p[3], d) ||
      a.size() != 32 || b.size() != 32 || c.size() >= 48 || d.size() >= 48)
    return false;
  Cles k{};
  k.version = CLES_VERSION;
  memcpy(k.ltpk, a.data(), 32);
  memcpy(k.graine, b.data(), 32);
  memcpy(k.atv_id, c.data(), c.size());
  memcpy(k.client_id, d.data(), d.size());
  snprintf(k.ip, sizeof(k.ip), "%s", ip);
  k.port = (uint16_t) port;
  std::lock_guard<std::mutex> l(verrou_cles);
  cles_memo = k;
  appairee = true;
  generation++;
  return true;
}

// ---------------------------------------------------------------------------------
//  Appairage (« pair-setup ») : SRP-3072 / SHA-512, comme l'app Télécommande d'iOS
// ---------------------------------------------------------------------------------
enum Appairage : int {
  AP_REPOS = 0,   // rien en cours
  AP_RECHERCHE,   // recherche de l'Apple TV et demande de code
  AP_CODE,        // l'Apple TV affiche un code : on attend qu'il soit tapé sur la page
  AP_VERIF,       // vérification du code
  AP_ECHEC,       // échec (raison dans raison_echec)
};
inline std::atomic<int> appairage{AP_REPOS};
inline std::atomic<bool> demande_appairage{false};
inline std::atomic<bool> annuler_appairage{false};
inline std::atomic<bool> vient_d_etre_appairee{false};  // lu par la boucle ESPHome (allume l'interrupteur)
// Vrai de l'appui sur « Synchroniser » à la fin de la synchro (et tant que la tâche est encore dans
// faire_appairage, même après un abandon). Une config qui a d'autres gros consommateurs de mémoire
// (Bluetooth, par exemple) peut s'en servir pour les mettre en pause le temps de la synchro.
inline std::atomic<bool> appairage_actif{false};
inline bool synchro_en_cours() {
  const int a = appairage.load();
  return demande_appairage.load() || appairage_actif.load() || a == AP_RECHERCHE || a == AP_CODE || a == AP_VERIF;
}
// Mémoire trop basse en mode suivi : la tâche s'arrête (sa pile est rendue) et n'est pas relancée
// avant cet instant (0 = pas de pause)
inline std::atomic<uint32_t> pause_memoire_ms{0};
inline std::atomic<uint32_t> recherche_debut_ms{0};  // appui sur « Synchroniser » (0 = pas de recherche)
inline uint32_t recherche_delai_ms = 30000;           // au-delà, la recherche est abandonnée
inline uint32_t maintenant_ms() {
#ifdef ESP_PLATFORM
  return (uint32_t) (xTaskGetTickCount() * portTICK_PERIOD_MS);
#else
  return (uint32_t) std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now().time_since_epoch()).count();
#endif
}
inline void pause_memoire() { pause_memoire_ms = (maintenant_ms() + 60000) | 1u; }
inline bool en_pause_memoire() {
  const uint32_t f = pause_memoire_ms.load();
  if (!f) return false;
  if ((int32_t) (maintenant_ms() - f) >= 0) { pause_memoire_ms = 0; return false; }
  return true;
}
inline std::atomic<bool> code_pret{false};
inline char code_saisi[8];
inline char raison_echec[96];
inline int code_delai_s = 180;  // temps laissé pour taper le code

// Texte pour la page : « non », « oui », « refus » (l'Apple TV ne reconnaît plus l'ESP32 : à resynchroniser),
// « recherche », « code », « verif » ou « echec|raison »
inline std::string appairage_texte() {
  switch (appairage.load()) {
    case AP_RECHERCHE: return "recherche";
    case AP_CODE: return "code";
    case AP_VERIF: return "verif";
    case AP_ECHEC: return std::string("echec|") + raison_echec;
    default: return !appairee.load() ? "non" : etat.load() == REFUS ? "refus" : "oui";
  }
}

static const char SRP_N[] =
    "FFFFFFFFFFFFFFFFC90FDAA22168C234C4C6628B80DC1CD129024E088A67CC74020BBEA63B139B22514A08798E3404DD"
    "EF9519B3CD3A431B302B0A6DF25F14374FE1356D6D51C245E485B576625E7EC6F44C42E9A637ED6B0BFF5CB6F406B7ED"
    "EE386BFB5A899FA5AE9F24117C4B1FE649286651ECE45B3DC2007CB8A163BF0598DA48361C55D39A69163FA8FD24CF5F"
    "83655D23DCA3AD961C62F356208552BB9ED529077096966D670C354E4ABC9804F1746C08CA18217C32905E462E36CE3B"
    "E39E772C180E86039B2783A2EC07A28FB5C55DF06F4C52C9DE2BCBF6955817183995497CEA956AE515D2261898FA0510"
    "15728E5A8AAAC42DAD33170D04507A33A85521ABDF1CBA64ECFB850458DBEF0A8AEA71575D060C7DB3970F85A6E1E4C7"
    "ABF5AE8CDB0933D71E8C94E04A25619DCEE3D2261AD2EE6BF12FFA06D98A0864D87602733EC86A64521F2B18177B200C"
    "BBE117577A615D6C770988C0BAD946E208E24FA074E5AB3143DB5BFCE0FD108E4B82D120A93AD2CAFFFFFFFFFFFFFFFF";
constexpr size_t SRP_LN = 384;

// Petit habillage RAII des grands nombres mbedTLS
struct Mpi {
  mbedtls_mpi v;
  Mpi() { mbedtls_mpi_init(&v); }
  ~Mpi() { mbedtls_mpi_free(&v); }
  Mpi(const Mpi &) = delete;
  Mpi &operator=(const Mpi &) = delete;
};
// Écrit sur n octets (n = 0 : taille minimale)
inline Octets mpi_octets(const mbedtls_mpi &m, size_t n = 0) {
  if (!n) n = mbedtls_mpi_size(&m);
  Octets o(n ? n : 1);
  mbedtls_mpi_write_binary(&m, o.data(), o.size());
  return o;
}
inline void sha512_de(std::initializer_list<std::pair<const uint8_t *, size_t>> morceaux, uint8_t out[64]) {
  crypto_hash_sha512_state st;
  crypto_hash_sha512_init(&st);
  for (auto &m : morceaux) crypto_hash_sha512_update(&st, m.first, m.second);
  crypto_hash_sha512_final(&st, out);
}

// Côté client du SRP. Entrées : sel et B de l'Apple TV, code. Sorties : A, preuve M1,
// clé de session K (64 octets) et preuve attendue de l'Apple TV (M2).
inline bool srp_client(const Octets &sel, const Octets &B, const char *code, Octets &A_out, uint8_t M1[64],
                       uint8_t K[64], uint8_t M2[64]) {
  Mpi N, g, a, A, Bm, k, u, x, v, t, base, e, S;
  int r = 0;
  r |= mbedtls_mpi_read_string(&N.v, 16, SRP_N);
  r |= mbedtls_mpi_lset(&g.v, 5);
  r |= mbedtls_mpi_read_binary(&Bm.v, B.data(), B.size());
  if (r) return false;
  { Mpi z; mbedtls_mpi_mod_mpi(&z.v, &Bm.v, &N.v); if (mbedtls_mpi_cmp_int(&z.v, 0) == 0) return false; }
  Octets Nb = mpi_octets(N.v, SRP_LN);
  // a au hasard (A sur 384 octets pile, pour éviter toute ambiguïté de remplissage)
  for (int essai = 0;; essai++) {
    uint8_t alea[32];
    randombytes_buf(alea, sizeof(alea));
    r = mbedtls_mpi_read_binary(&a.v, alea, sizeof(alea));
    sodium_memzero(alea, sizeof(alea));
    if (r || mbedtls_mpi_exp_mod(&A.v, &g.v, &a.v, &N.v, nullptr)) return false;
    if (mbedtls_mpi_size(&A.v) == SRP_LN) break;
    if (essai > 16) return false;
  }
  A_out = mpi_octets(A.v, SRP_LN);
  uint8_t h[64];
  // k = H(N | PAD(g))
  Octets gp(SRP_LN, 0);
  gp[SRP_LN - 1] = 5;
  sha512_de({{Nb.data(), Nb.size()}, {gp.data(), gp.size()}}, h);
  mbedtls_mpi_read_binary(&k.v, h, 64);
  // u = H(PAD(A) | PAD(B))
  Octets Bp(SRP_LN, 0);
  if (B.size() > SRP_LN) return false;
  memcpy(Bp.data() + SRP_LN - B.size(), B.data(), B.size());
  sha512_de({{A_out.data(), A_out.size()}, {Bp.data(), Bp.size()}}, h);
  mbedtls_mpi_read_binary(&u.v, h, 64);
  // x = H(sel | H("Pair-Setup:" code))
  std::string ip = std::string("Pair-Setup:") + code;
  uint8_t hip[64];
  sha512_de({{(const uint8_t *) ip.data(), ip.size()}}, hip);
  sha512_de({{sel.data(), sel.size()}, {hip, 64}}, h);
  mbedtls_mpi_read_binary(&x.v, h, 64);
  // S = (B - k * g^x) ^ (a + u * x) mod N
  r |= mbedtls_mpi_exp_mod(&v.v, &g.v, &x.v, &N.v, nullptr);
  r |= mbedtls_mpi_mul_mpi(&t.v, &k.v, &v.v);
  r |= mbedtls_mpi_mod_mpi(&t.v, &t.v, &N.v);
  r |= mbedtls_mpi_sub_mpi(&base.v, &Bm.v, &t.v);
  r |= mbedtls_mpi_mod_mpi(&base.v, &base.v, &N.v);
  r |= mbedtls_mpi_mul_mpi(&e.v, &u.v, &x.v);
  r |= mbedtls_mpi_add_mpi(&e.v, &e.v, &a.v);
  r |= mbedtls_mpi_exp_mod(&S.v, &base.v, &e.v, &N.v, nullptr);
  journal_memoire("SRP");
  if (r) return false;
  Octets Sb = mpi_octets(S.v);
  sha512_de({{Sb.data(), Sb.size()}}, K);
  sodium_memzero(Sb.data(), Sb.size());
  // M1 = H(H(N) xor H(g) | H(I) | sel | A | B | K)
  uint8_t hn[64], hg[64], hi[64];
  sha512_de({{Nb.data(), Nb.size()}}, hn);
  const uint8_t g1 = 5;
  sha512_de({{&g1, 1}}, hg);
  for (int i = 0; i < 64; i++) hn[i] ^= hg[i];
  sha512_de({{(const uint8_t *) "Pair-Setup", 10}}, hi);
  sha512_de({{hn, 64}, {hi, 64}, {sel.data(), sel.size()}, {A_out.data(), A_out.size()}, {B.data(), B.size()}, {K, 64}},
            M1);
  // M2 = H(A | M1 | K)
  sha512_de({{A_out.data(), A_out.size()}, {M1, 64}, {K, 64}}, M2);
  return true;
}

inline void echec_appairage(const char *raison) {
  if (appairage.load() == AP_ECHEC) return;  // le premier motif reste (ex. délai de 30 s dépassé)
  snprintf(raison_echec, sizeof(raison_echec), "%s", raison);
  ATV_LOGW("Appairage : %s", raison);
  appairage = AP_ECHEC;
}

// Erreur dans un message d'appairage de l'Apple TV (TLV « Error ») : texte pour la page
inline bool erreur_appairage(const Octets &tlv) {
  Octets err, attente;
  if (!tlv_lire(tlv.data(), tlv.size(), T_ERREUR, err) || err.empty()) return false;
  switch (err[0]) {
    case 2: echec_appairage("Code refusé par l'Apple TV"); break;
    case 3: {
      int s = 0;
      if (tlv_lire(tlv.data(), tlv.size(), 8, attente))
        for (size_t i = 0; i < attente.size() && i < 4; i++) s |= attente[i] << (8 * i);
      char t[96];
      snprintf(t, sizeof(t), "Trop d'essais : réessayer dans %d s", s);
      echec_appairage(t);
      break;
    }
    case 4: echec_appairage("L'Apple TV a déjà trop d'appareils appairés"); break;
    case 5: echec_appairage("Trop d'essais : redémarrer l'Apple TV puis réessayer"); break;
    case 6: echec_appairage("L'Apple TV refuse l'appairage pour l'instant"); break;
    case 7: echec_appairage("L'Apple TV est occupée : réessayer"); break;
    default: echec_appairage("Appairage refusé par l'Apple TV"); break;
  }
  return true;
}

// Lit le « _pd » (TLV) d'une réponse d'appairage
inline bool lire_pd(Session &s, uint8_t voulu, Octets &pd, int delai_ms) {
  Octets r;
  if (!attendre(s, voulu, r, delai_ms)) return false;
  LecteurOpack lo(r.data(), r.size());
  Valeur v = lo.lire();
  const Valeur *p = v.cle("_pd");
  if (lo.erreur || !p || p->type != Valeur::DONNEES) return false;
  pd.assign(p->octets.begin(), p->octets.end());
  return true;
}

inline bool envoyer_pd(Session &s, uint8_t type, const Octets &tlv) {
  Opack m;
  m.dict(3);
  m.texte("_pd"); m.donnees(tlv);
  m.texte("_pwTy"); m.entier(1);
  return s.envoyer_opack(type, m);
}

inline void uuid_aleatoire(char out[37]) {
  uint8_t b[16];
  randombytes_buf(b, 16);
  b[6] = (b[6] & 0x0F) | 0x40;
  b[8] = (b[8] & 0x3F) | 0x80;
  snprintf(out, 37, "%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X", b[0], b[1], b[2], b[3],
           b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
}

// Appairage complet, la session étant connectée. Vrai si l'Apple TV a accepté : les identifiants sont
// alors dans « c », PAS encore enregistrés (ils ne le sont qu'après une connexion d'essai réussie).
inline bool appairer_session(Session &s, const char *nom, const char *ip, int port, Cles &c) {
  // M1 : demande d'appairage (l'Apple TV affiche alors un code)
  {
    Octets tlv;
    const uint8_t zero = 0, un = 1;
    tlv_ajouter(tlv, T_METHODE, &zero, 1);
    tlv_ajouter(tlv, T_SEQ, &un, 1);
    if (!envoyer_pd(s, PS_START, tlv)) { echec_appairage("Connexion perdue"); return false; }
  }
  Octets pd, sel, B;
  miette(14);
  if (!lire_pd(s, PS_NEXT, pd, 10000)) { echec_appairage("Pas de réponse de l'Apple TV"); return false; }
  miette(15);
  if (erreur_appairage(pd)) return false;
  if (!tlv_lire(pd.data(), pd.size(), T_SEL, sel) || !tlv_lire(pd.data(), pd.size(), T_CLE, B) || sel.empty() ||
      B.empty()) {
    echec_appairage("Réponse inattendue de l'Apple TV");
    return false;
  }
  pd.clear(); pd.shrink_to_fit();

  // Attente du code tapé sur la page (la liaison est surveillée pendant ce temps)
  code_pret = false;
  miette(16);
  if (annuler_appairage.load() || demande_appairage.load()) { echec_appairage("Annulé"); return false; }
  appairage = AP_CODE;
  journal_memoire("code demandé");
  ATV_LOGI("L'Apple TV affiche un code : en attente de sa saisie sur la page");
  for (int k = 0; !code_pret.load(); k++) {
    if (annuler_appairage.load() || demande_appairage.load()) { echec_appairage("Annulé"); return false; }
    if (k >= code_delai_s * 2) { echec_appairage("Délai dépassé : relancer et taper le code plus vite"); return false; }
    uint8_t type;
    Octets d;
    if (s.lire(type, d, 500) < 0) { echec_appairage("L'Apple TV a fermé l'appairage"); return false; }
  }
  appairage = AP_VERIF;
  char code[8];
  memcpy(code, code_saisi, sizeof(code));
  sodium_memzero(code_saisi, sizeof(code_saisi));

  // M3 : preuve SRP
  Octets A;
  uint8_t M1[64], K[64], M2[64];
  miette(17);
  // Le SRP alloue ses grands nombres sur le tas : une allocation ratée ferait planter, on vérifie avant
  journal_memoire("avant le SRP");
  if (!memoire_ok()) { sodium_memzero(code, sizeof(code)); echec_appairage("Mémoire insuffisante : réessayer dans une minute"); return false; }
  bool ok = srp_client(sel, B, code, A, M1, K, M2);
  miette(18);
  sodium_memzero(code, sizeof(code));
  if (!ok) { echec_appairage("Calcul impossible (mémoire ?)"); return false; }
  {
    Octets tlv;
    const uint8_t trois = 3;
    tlv_ajouter(tlv, T_SEQ, &trois, 1);
    tlv_ajouter(tlv, T_CLE, A);
    tlv_ajouter(tlv, T_PREUVE, M1, 64);
    if (!envoyer_pd(s, PS_NEXT, tlv)) { echec_appairage("Connexion perdue"); return false; }
  }
  if (!lire_pd(s, PS_NEXT, pd, 15000)) { echec_appairage("Pas de réponse de l'Apple TV"); return false; }
  if (erreur_appairage(pd)) return false;
  Octets preuve;
  if (!tlv_lire(pd.data(), pd.size(), T_PREUVE, preuve) || preuve.size() != 64 ||
      sodium_memcmp(preuve.data(), M2, 64) != 0) {
    echec_appairage("Preuve de l'Apple TV invalide");
    return false;
  }

  miette(19);
  // M5 : notre identité (clé Ed25519 neuve), signée et chiffrée
  c = Cles{};
  c.version = CLES_VERSION;
  randombytes_buf(c.graine, 32);
  uuid_aleatoire(c.client_id);
  uint8_t pk[32], sk[64];
  crypto_sign_seed_keypair(pk, sk, c.graine);
  uint8_t cle_chiffre[32], x_ctrl[32], n[12];
  hkdf32("Pair-Setup-Encrypt-Salt", "Pair-Setup-Encrypt-Info", K, 64, cle_chiffre);
  hkdf32("Pair-Setup-Controller-Sign-Salt", "Pair-Setup-Controller-Sign-Info", K, 64, x_ctrl);
  Octets info(x_ctrl, x_ctrl + 32);
  info.insert(info.end(), c.client_id, c.client_id + strlen(c.client_id));
  info.insert(info.end(), pk, pk + 32);
  uint8_t sig[64];
  crypto_sign_detached(sig, nullptr, info.data(), info.size(), sk);
  sodium_memzero(sk, sizeof(sk));
  Octets t5;
  tlv_ajouter(t5, T_IDENT, (const uint8_t *) c.client_id, strlen(c.client_id));
  tlv_ajouter(t5, T_CLE, pk, 32);
  tlv_ajouter(t5, T_SIGNATURE, sig, 64);
  {
    Opack nm;  // nom affiché par l'Apple TV dans ses appareils
    nm.dict(1);
    nm.texte("name"); nm.texte("CXA Remote");
    tlv_ajouter(t5, 0x11, nm.o);
  }
  Octets enc(t5.size() + 16);
  unsigned long long cl = 0;
  nonce_texte("PS-Msg05", n);
  crypto_aead_chacha20poly1305_ietf_encrypt(enc.data(), &cl, t5.data(), t5.size(), nullptr, 0, nullptr, n, cle_chiffre);
  {
    Octets tlv;
    const uint8_t cinq = 5;
    tlv_ajouter(tlv, T_SEQ, &cinq, 1);
    tlv_ajouter(tlv, T_CHIFFRE, enc);
    if (!envoyer_pd(s, PS_NEXT, tlv)) { echec_appairage("Connexion perdue"); return false; }
  }

  miette(20);
  // M6 : identité de l'Apple TV, vérifiée
  if (!lire_pd(s, PS_NEXT, pd, 15000)) { echec_appairage("Pas de réponse de l'Apple TV"); return false; }
  if (erreur_appairage(pd)) return false;
  Octets chiffre;
  if (!tlv_lire(pd.data(), pd.size(), T_CHIFFRE, chiffre) || chiffre.size() < 16) {
    echec_appairage("Réponse inattendue de l'Apple TV");
    return false;
  }
  Octets clair(chiffre.size() - 16);
  nonce_texte("PS-Msg06", n);
  if (crypto_aead_chacha20poly1305_ietf_decrypt(clair.data(), &cl, nullptr, chiffre.data(), chiffre.size(), nullptr, 0,
                                                n, cle_chiffre) != 0) {
    echec_appairage("Réponse de l'Apple TV illisible");
    return false;
  }
  Octets ident, cle_atv, sig_atv;
  if (!tlv_lire(clair.data(), clair.size(), T_IDENT, ident) || !tlv_lire(clair.data(), clair.size(), T_CLE, cle_atv) ||
      !tlv_lire(clair.data(), clair.size(), T_SIGNATURE, sig_atv) || cle_atv.size() != 32 || sig_atv.size() != 64 ||
      ident.empty() || ident.size() >= sizeof(c.atv_id)) {
    echec_appairage("Réponse inattendue de l'Apple TV");
    return false;
  }
  uint8_t x_acc[32];
  hkdf32("Pair-Setup-Accessory-Sign-Salt", "Pair-Setup-Accessory-Sign-Info", K, 64, x_acc);
  Octets info2(x_acc, x_acc + 32);
  info2.insert(info2.end(), ident.begin(), ident.end());
  info2.insert(info2.end(), cle_atv.begin(), cle_atv.end());
  miette(21);
  if (crypto_sign_verify_detached(sig_atv.data(), info2.data(), info2.size(), cle_atv.data()) != 0) {
    echec_appairage("Signature de l'Apple TV invalide");
    return false;
  }
  sodium_memzero(K, 64);
  sodium_memzero(cle_chiffre, 32);
  memcpy(c.ltpk, cle_atv.data(), 32);
  memcpy(c.atv_id, ident.data(), ident.size());
  snprintf(c.nom, sizeof(c.nom), "%s", nom ? nom : "");
  snprintf(c.ip, sizeof(c.ip), "%s", ip ? ip : "");
  c.port = (uint16_t) port;
  ATV_LOGI("Code accepté par l'Apple TV « %s » : connexion d'essai", nom && *nom ? nom : "?");
  return true;
}

// ---------------------------------------------------------------------------------
//  Tâche : appairage sur demande ; sinon connexion, attente des événements, reconnexion
// ---------------------------------------------------------------------------------
inline void faire_appairage(Session &s) {
  appairage_actif = true;
  struct Fin { ~Fin() { appairage_actif = false; } } fin_appairage;
  s.fermer();
  annuler_appairage = false;
  appairage = AP_RECHERCHE;
  raison_echec[0] = 0;
  for (int k = 0; k < 15 && !reseau.load(); k++) pause_ms(1000);
  miette(10);
  journal_memoire("début");
  // Si une autre fonction est mise en pause pendant la synchro (voir synchro_en_cours()), on attend
  // que sa mémoire revienne (10 s au plus) avant de renoncer.
  for (int k = 0; k < 40 && !memoire_ok() && !annuler_appairage.load(); k++) pause_ms(250);
  journal_memoire("après l'attente de mémoire");
  if (annuler_appairage.load()) { echec_appairage("Annulé"); return; }
  if (!memoire_ok()) { echec_appairage("Mémoire insuffisante : réessayer dans une minute"); return; }
  // On cherche l'Apple TV par son nom si on le connaît déjà, sinon la première trouvée
  Cles ancien;
  bool deja = cles_copie(ancien);
  nom_atv = deja ? ancien.nom : "";
  std::string ip;
  int port = 0;
  miette(11);
  if (!trouver(ip, port)) {
    if (!nom_atv.empty()) { nom_atv.clear(); if (!trouver(ip, port)) ip.clear(); } else ip.clear();
  }
  if (ip.empty()) { echec_appairage("Apple TV introuvable sur le réseau (allumée ?)"); return; }
  if (annuler_appairage.load()) { echec_appairage("Annulé"); return; }
  ATV_LOGI("Appairage avec l'Apple TV « %s » (%s:%d)", nom_trouve.c_str(), ip.c_str(), port);
  miette(13);
  if (!s.connecter(ip.c_str(), port)) { echec_appairage("Connexion à l'Apple TV impossible"); return; }
  if (annuler_appairage.load()) { s.fermer(); echec_appairage("Annulé"); return; }
  Cles c{};
  bool ok = appairer_session(s, nom_trouve.c_str(), ip.c_str(), port, c);
  s.fermer();
  if (!ok) { sodium_memzero(&c, sizeof(c)); return; }  // échec : rien n'est enregistré
  // Connexion d'essai avec les nouveaux identifiants : on n'enregistre l'Apple TV que si elle les accepte.
  Identifiants id;
  bool essai = false;
  if (vers_identifiants(c, id)) {
    for (int k = 0; k < 3 && !essai; k++) {
      if (annuler_appairage.load() || demande_appairage.load()) break;
      pause_ms(k == 0 ? 500 : 2000);
      miette(22);
      if (s.connecter(ip.c_str(), port)) essai = verifier(s, id);
      s.fermer();
    }
    sodium_memzero(id.ltsk, sizeof(id.ltsk));
  }
  if (!essai) {
    sodium_memzero(&c, sizeof(c));
    echec_appairage("L'Apple TV n'accepte pas la connexion : relancer la synchro");
    return;
  }
  miette(23);
  if (!cles_enregistrer(c)) ATV_LOGW("Appairage réussi mais écriture en flash impossible");
  sodium_memzero(&c, sizeof(c));
  miette(0);
  ATV_LOGI("Apple TV « %s » synchronisée", nom_trouve.c_str());
  appairage = AP_REPOS;
  dernier = -1;  // nouvel appairage : le premier état reçu ne déclenche rien
  vient_d_etre_appairee = true;
}

inline void boucle() {
  Session s;
  bool memoire_basse = false;  // liaison lâchée faute de mémoire : la tâche s'arrête
  int attente = 5000;  // délai avant nouvel essai, doublé à chaque échec (2 min au plus)
  auto continuer = [] { return actif.load() && !demande_appairage.load(); };
  while (actif.load() || demande_appairage.load()) {
    if (demande_appairage.exchange(false)) {
      faire_appairage(s);
      attente = 5000;
      continue;
    }
    if (!reseau.load()) {  // Wi-Fi absent : on attend sans compter d'échec
      etat = RECHERCHE;
      pause_ms(1000);
      continue;
    }
    Cles c;
    Identifiants id;
    if (!cles_copie(c) || !vers_identifiants(c, id)) {
      etat = NON_APPAIRE;
      pause_ms(1000);
      continue;
    }
    const uint32_t gen = generation.load();
    nom_atv = c.nom;
    if (c.ip[0]) { adresse_indice = c.ip; port_fixe = c.port; }
    sodium_memzero(&c, sizeof(c));
    if (!memoire_ok()) {
      etat = MEMOIRE;
      ATV_LOGW("Mémoire insuffisante (%u octets) : tâche arrêtée, nouvel essai dans 1 min", (unsigned) libre());
      pause_memoire();
      break;  // la tâche se termine et rend sa pile ; entretenir() la relancera
    }
    std::string ip;
    int port = 0;
    etat = RECHERCHE;
    miette(30);
    if (!trouver(ip, port)) {
      etat = INTROUVABLE;
    } else {
      etat = CONNEXION;
      ATV_LOGI("Connexion à l'Apple TV (%s:%d)", ip.c_str(), port);
      miette(31);
      if (!s.connecter(ip.c_str(), port)) {
        etat = INTROUVABLE;
      } else if (miette(32), !verifier(s, id)) {
        etat = verif_refusee ? REFUS : INTROUVABLE;  // une coupure réseau n'est pas un refus
      } else if (miette(33), !ouvrir_session(s, id)) {
        etat = INTROUVABLE;
      } else {
#ifdef ESP_PLATFORM
        ATV_LOGI("Connectée, en attente des changements d'état (mémoire libre %u, pile restante %u)",
                 (unsigned) libre(), (unsigned) uxTaskGetStackHighWaterMark(nullptr));
#else
        ATV_LOGI("Connectée, en attente des changements d'état");
#endif
        if (etat == CONNEXION) etat = CONNECTEE;
        miette(34);
        attente = 5000;
        int depuis_relance = 0;
        memoire_basse = false;
        bool reponse_attendue = false;
        int sans_reponse = 0;
        uint32_t critique = 0;  // secondes de manque continu
        while (continuer() && generation.load() == gen) {
          uint8_t type = 0;
          Octets d;
          int r = s.lire(type, d, 1000);
          if (r < 0) { ATV_LOGW("Liaison avec l'Apple TV perdue"); etat = INTROUVABLE; break; }
          if (r > 0) {
            reponse_attendue = false;
            sans_reponse = 0;
            if (type == E_OPACK) { miette(35); traiter_trame(d); miette(34); }
            continue;
          }
          // Toutes les 10 min : on redemande l'état (et on vérifie que la liaison vit)
          if (++depuis_relance >= 600) {
            depuis_relance = 0;
            Opack vide;
            vide.dict(0);
            if (!requete(s, "FetchAttentionState", vide.o)) break;
            reponse_attendue = true;
          }
          if (reponse_attendue && ++sans_reponse > 20) { ATV_LOGW("L'Apple TV ne répond plus"); etat = INTROUVABLE; break; }
          if (libre() < memoire_critique || plus_grand_bloc() < bloc_critique) {
            // L'Apple TV passe avant le reste : tant qu'autre chose peut être libéré, on attend.
            // Sinon, après quelques secondes de manque (un creux bref ne suffit pas), on lâche
            // l'Apple TV et la tâche rend sa pile (~10 Ko) avant que le réseau ne manque de mémoire.
            if (autre_a_liberer.load()) { critique = 0; continue; }
            if (++critique < secondes_critiques) continue;
            ATV_LOGW("Mémoire trop basse (%u octets, bloc %u) : déconnexion, nouvel essai dans 1 min",
                     (unsigned) libre(), (unsigned) plus_grand_bloc());
            etat = MEMOIRE;
            memoire_basse = true;
            break;
          }
          critique = 0;
        }
      }
      s.fermer();
      sodium_memzero(id.ltsk, sizeof(id.ltsk));
    }
    if (memoire_basse) { pause_memoire(); break; }  // la tâche se termine et rend sa pile
    if (!continuer()) continue;
    if (etat == REFUS) {  // identifiants refusés : inutile d'insister souvent
      for (int k = 0; k < 600 && continuer() && generation.load() == gen; k++) pause_ms(1000);
      continue;
    }
    for (int k = 0; k < attente / 1000 && continuer(); k++) pause_ms(1000);
    attente = attente * 2 > 120000 ? 120000 : attente * 2;
  }
  s.fermer();
}

inline void fin_tache() {
  etat = (actif.load() && pause_memoire_ms.load()) ? MEMOIRE : INACTIF;
  if (appairage.load() != AP_ECHEC) appairage = AP_REPOS;
  if (!actif.load()) dernier = -1;
  tache_lancee = false;
}

#ifdef ESP_PLATFORM
inline void tache(void *) {
  miette(2);
  ATV_LOGD("Tâche Apple TV lancée (pile libre %u octets, mémoire libre %u)",
           (unsigned) (uxTaskGetStackHighWaterMark(nullptr) * sizeof(StackType_t)), (unsigned) libre());
  boucle();
  ATV_LOGD("Tâche Apple TV terminée (pile jamais utilisée : %u octets)",
           (unsigned) (uxTaskGetStackHighWaterMark(nullptr) * sizeof(StackType_t)));
  miette(0);
  fin_tache();
  vTaskDelete(nullptr);
}
#endif

// ---------------------------------------------------------------------------------
//  Générateur aléatoire de libsodium
//  HAP-ESPHome (HAPRootComponent.cpp) donne à randombytes_set_implementation() l'adresse d'une
//  structure LOCALE de son constructeur : libsodium garde ce pointeur, qui pend dès le démarrage.
//  Au premier randombytes_stir() ou randombytes_buf(), l'ESP32 sautait dans de la pile écrasée
//  (plantage « InstrFetchProhibited, PC 0x0000000C » dans sodium_init). On redonne à libsodium une
//  implémentation qui vit tout le temps : le générateur matériel de l'ESP32.
// ---------------------------------------------------------------------------------
#ifdef ESP_PLATFORM
inline const char *alea_nom() { return "esp32"; }
inline void alea_tampon(void *const b, const size_t n) { esp_fill_random(b, n); }
inline uint32_t alea_32() { return esp_random(); }
inline const randombytes_implementation alea_esp32 = {
    alea_nom, alea_32, nullptr, nullptr, alea_tampon, nullptr,
};
inline void reparer_alea() { randombytes_set_implementation(&alea_esp32); }
#else
inline void reparer_alea() {}
#endif

// ---------------------------------------------------------------------------------
//  Appels depuis la boucle ESPHome
// ---------------------------------------------------------------------------------
inline void lancer_tache() {
  if (tache_lancee.load()) return;
#ifdef ESP_PLATFORM
  // Mode suivi : on ne crée la tâche que si sa pile laisse encore de quoi se connecter
  if (!demande_appairage.load() && libre() < pile_tache + memoire_min) {
    if (etat.load() != MEMOIRE) ATV_LOGW("Mémoire insuffisante (%u octets) : nouvel essai dans 1 min", (unsigned) libre());
    etat = MEMOIRE;
    pause_memoire();
    return;
  }
  miette(1);
  reparer_alea();
  if (sodium_init() < 0) return;
  miette(3);
  tache_lancee = true;
  // Priorité 1, comme la boucle ESPHome : la tâche ne peut jamais l'affamer (calcul SRP compris)
  if (xTaskCreate(tache, "apple_tv", pile_tache, nullptr, 1, nullptr) != pdPASS) {
    miette(0);
    tache_lancee = false;
    etat = MEMOIRE;
    if (demande_appairage.exchange(false)) echec_appairage("Mémoire insuffisante : réessayer dans une minute");
  }
#endif
}

// Chaque seconde : interrupteur « Suivre l'Apple TV » et état du Wi-Fi
inline void entretenir(bool interrupteur, bool wifi) {
  static bool charge = false;
  if (!charge) { reparer_alea(); diagnostic_demarrage(); cles_charger(); charge = true; }
  reseau = wifi;
  actif = interrupteur;
  // Recherche trop longue (Apple TV éteinte ou muette) : on abandonne, la page repropose « Synchroniser »
  const uint32_t debut = recherche_debut_ms.load();
  if (debut && appairage.load() == AP_RECHERCHE && maintenant_ms() - debut > recherche_delai_ms) {
    recherche_debut_ms = 0;
    annuler_appairage = true;
    demande_appairage = false;
    echec_appairage("L'Apple TV n'a pas répondu en 30 s (allumée ?)");
  } else if (debut && appairage.load() != AP_RECHERCHE) {
    recherche_debut_ms = 0;
  }
  const bool pause = en_pause_memoire();  // après un manque de mémoire : 1 min sans relancer la tâche
  if (demande_appairage.load() || (interrupteur && !pause)) lancer_tache();
  else if (!tache_lancee.load()) etat = (interrupteur && pause) ? MEMOIRE : INACTIF;
}

// Bouton « Synchroniser » de la page : lance l'appairage (l'Apple TV affiche un code)
inline void demarrer_appairage() {
  annuler_appairage = false;
  code_pret = false;
  raison_echec[0] = 0;
  appairage = AP_RECHERCHE;
  recherche_debut_ms = maintenant_ms() | 1u;  // jamais 0
  demande_appairage = true;  // la tâche est lancée par entretenir(), hors de la requête web
  miette(5);
  journal_memoire("appui", false);
}

// Code tapé sur la page (4 chiffres)
inline void saisir_code(const std::string &t) {
  char c[8];
  size_t n = 0;
  for (char ch : t)
    if (ch >= '0' && ch <= '9' && n < 4) c[n++] = ch;
  if (n != 4 || appairage.load() != AP_CODE) return;
  c[n] = 0;
  memcpy(code_saisi, c, sizeof(c));
  code_pret = true;
}

inline void annuler() {
  annuler_appairage = true;
  if (appairage.load() == AP_ECHEC) appairage = AP_REPOS;
}

// Bouton « Oublier l'Apple TV »
inline void oublier() {
  annuler_appairage = true;
  cles_oublier();
  appairage = AP_REPOS;
  dernier = -1;
}

// Boucle ESPHome : exécute l'ordre demandé par la tâche (1 = allumer, 2 = veille)
template<typename F> inline void traiter(F &&ordre) {
  int a = a_faire.exchange(0);
  if (a == 1) ordre(true);
  else if (a == 2) ordre(false);
}

}  // namespace atv
