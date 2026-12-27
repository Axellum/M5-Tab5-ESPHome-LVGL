// Mélodie de l'essai du réveil (tools/reveil/) : les appels que le firmware fait à rtttl,
// avec une durée et un arrêt, écrits dans le journal que lit tools/reveil/essai_reveil.py.
#pragma once

#include <string>

#include "esphome/core/automation.h"
#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

namespace esphome::rtttl_essai {

class Melodie : public Component {
 public:
  void set_gain(float gain) { this->gain_ = gain; }
  // Comme rtttl.cpp : un play() pendant qu'une mélodie joue est ignoré, une partition
  // sans « : » ne donne aucune note.
  void play(const std::string &partition) {
    if (this->joue_) {
      ESP_LOGI("essai", "MELODIE ignoree");
      return;
    }
    if (partition.find(':') == std::string::npos) {
      ESP_LOGI("essai", "MELODIE illisible");
      return;
    }
    this->joue_ = true;
    this->debut_ = millis();
    this->passages_++;
    ESP_LOGI("essai", "MELODIE gain=%.3f", this->gain_);
  }
  void stop() { this->joue_ = false; }
  bool is_playing() const { return this->joue_; }
  int passages() const { return this->passages_; }
  void loop() override {
    if (this->joue_ && millis() - this->debut_ >= DUREE_MS)
      this->joue_ = false;
  }

 protected:
  static constexpr uint32_t DUREE_MS = 2000;
  float gain_{0};
  bool joue_{false};
  uint32_t debut_{0};
  int passages_{0};
};

template<typename... Ts> class ArretAction : public Action<Ts...>, public Parented<Melodie> {
 public:
  void play(const Ts &...x) override { this->parent_->stop(); }
};

template<typename... Ts> class JoueCondition : public Condition<Ts...>, public Parented<Melodie> {
 public:
  bool check(const Ts &...x) override { return this->parent_->is_playing(); }
};

}  // namespace esphome::rtttl_essai
