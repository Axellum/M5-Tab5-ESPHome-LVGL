// Mélodie de l'essai du réveil (tools/reveil/) : les appels que le firmware fait à rtttl,
// avec une durée et un arrêt, écrits dans le journal que lit tools/reveil/essai_reveil.py.
#pragma once

#include <string>

#include "esphome/components/son_essai/son_essai.h"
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
    // « nom:réglages:notes » sans une seule note ne donne aucun son.
    void play(const std::string& partition) {
        if (this->joue_) {
            ESP_LOGI("essai", "MELODIE ignoree");
            return;
        }
        const size_t notes = partition.find(':', partition.find(':') + 1);
        if (notes == std::string::npos || partition.find_first_of("abcdefg", notes) == std::string::npos) {
            ESP_LOGI("essai", "MELODIE illisible");
            return;
        }
        this->joue_ = true;
        this->bus_.essayer_des(millis());
    }
    void stop() {
        this->joue_ = false;
        this->bus_.rendre();
        son_essai::HautParleur::en_marche = false;
    }
    bool is_playing() const { return this->joue_; }
    // La ligne du journal s'écrit quand elle s'entend : le haut-parleur attend que le micro
    // rende le bus, et rtttl « joue » pendant ce temps, sans un son.
    void loop() override {
        if (!this->joue_)
            return;
        const uint32_t t = millis();
        if (this->bus_.tenu()) {
            if (t - this->debut_ >= DUREE_MS)
                this->stop();
        } else if (this->bus_.prendre(t)) {
            this->debut_ = t;
            son_essai::HautParleur::en_marche = true;
            son_essai::HautParleur::volume = this->gain_;  // rtttl.cpp, état INIT
            ESP_LOGI("essai", "MELODIE gain=%.3f", this->gain_);
        }
    }

protected:
    // Plus long que ce que se_tait() laisse à « Arrêter » pour la couper.
    static constexpr uint32_t DUREE_MS = 3000;
    float gain_{0};
    bool joue_{false};
    uint32_t debut_{0};
    son_essai::Bus bus_;
};

template <typename... Ts>
class ArretAction : public Action<Ts...>, public Parented<Melodie> {
public:
    void play(const Ts&... x) override { this->parent_->stop(); }
};

template <typename... Ts>
class JoueCondition : public Condition<Ts...>, public Parented<Melodie> {
public:
    bool check(const Ts&... x) override { return this->parent_->is_playing(); }
};

}  // namespace esphome::rtttl_essai
