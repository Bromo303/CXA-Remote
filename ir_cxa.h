// Émetteur IR filaire pour la prise « IR In » du Cambridge CXA61.
// Câblage : GPIO4 (D4) en direct sur la pointe du jack 3,5 mm, GND sur le manchon.
// Signal : RC5, porteuse 36 kHz (50 %), logique normale (repos 0 V), sortie bridée
// à GPIO_DRIVE_CAP_1 (~10 mA). Le bit de bascule change à chaque appui ; les trames
// d'un même appui sont identiques (comme une touche de télécommande tenue brièvement).
#pragma once
#include "driver/gpio.h"
#include "esp_cpu.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esphome/core/log.h"

namespace ir_cxa {

static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static const gpio_num_t PIN = GPIO_NUM_4;
static const uint32_t PORTEUSE_HZ = 36000;
static bool toggle_bit = false;

inline void init() {
  gpio_reset_pin(PIN);
  gpio_set_direction(PIN, GPIO_MODE_OUTPUT);
  gpio_pullup_dis(PIN);
  gpio_pulldown_dis(PIN);
  gpio_set_drive_capability(PIN, GPIO_DRIVE_CAP_1);
  gpio_set_level(PIN, 0);
}

inline void wait_until(uint32_t t) {
  while ((int32_t) (esp_cpu_get_cycle_count() - t) < 0) {
  }
}

// Demi-bit RC5 de 889 µs : salve de porteuse (mark) ou silence.
inline void demi_bit(bool mark, uint32_t &t, uint32_t mhz) {
  const uint32_t fin = t + 889u * mhz;
  if (mark) {
    const uint32_t periode = mhz * 1000000u / PORTEUSE_HZ;
    while ((int32_t) (fin - (t + periode)) >= 0) {
      gpio_set_level(PIN, 1);
      t += periode / 2;
      wait_until(t);
      gpio_set_level(PIN, 0);
      t += periode - periode / 2;
      wait_until(t);
    }
  }
  gpio_set_level(PIN, 0);
  t = fin;
  wait_until(t);
}

// Trame RC5 : S1 = 1, S2 = bit 6 de la commande inversé, bascule, 5 bits système, 6 bits commande.
inline void trame(int systeme, int commande, bool bascule) {
  const uint16_t bits = (1u << 13) | ((((commande >> 6) & 1) ^ 1) << 12) | ((bascule ? 1 : 0) << 11) |
                        ((systeme & 0x1F) << 6) | (commande & 0x3F);
  const uint32_t mhz = esp_rom_get_cpu_ticks_per_us();
  portENTER_CRITICAL(&mux);
  uint32_t t = esp_cpu_get_cycle_count();
  for (int i = 13; i >= 0; i--) {
    const bool b = (bits >> i) & 1;
    demi_bit(!b, t, mhz);  // 1 = silence puis salve ; 0 = salve puis silence
    demi_bit(b, t, mhz);
  }
  gpio_set_level(PIN, 0);
  portEXIT_CRITICAL(&mux);
}

// Un appui : « trames » trames identiques, une toutes les ~114 ms.
inline void appui(int systeme, int commande, int trames, const char *nom) {
  toggle_bit = !toggle_bit;
  for (int f = 0; f < trames; f++) {
    trame(systeme, commande, toggle_bit);
    vTaskDelay(pdMS_TO_TICKS(89));
  }
  ESP_LOGI("ir_cxa", "IR → %s (RC5 %d/%d, bascule %d, x%d)", nom, systeme, commande, toggle_bit ? 1 : 0, trames);
}

}  // namespace ir_cxa
