// Le son de l'essai du réveil (tools/reveil/) : aucun son, mais la sourdine d'ESPHome
// 2026.12 (speaker/speaker.h, speaker/media_player/speaker_media_player.cpp). Le haut-parleur
// a la sienne, que le volume ne lève jamais ; le lecteur garde celle que Home Assistant a
// demandée, en flash, la pose sur le haut-parleur, et la repose au démarrage.
#pragma once

#include "esphome/components/media_player/media_player.h"
#include "esphome/core/automation.h"
#include "esphome/core/component.h"
#include "esphome/core/helpers.h"
#include "esphome/core/preferences.h"

namespace esphome::son_essai {

class HautParleur : public Component {
public:
    // En marche tant que la mélodie joue (composants/rtttl), comme le vrai : la sonnerie attend
    // qu'il démarre, et un haut-parleur toujours à l'arrêt lui ferait perdre 5 s par passage.
    static inline bool en_marche = false;
    bool is_running() const { return en_marche; }
    bool is_stopped() const { return !en_marche; }
    void set_mute_state(bool sourdine) { this->sourdine_ = sourdine; }
    bool get_mute_state() const { return this->sourdine_; }

protected:
    bool sourdine_{false};
};

class Lecteur : public media_player::MediaPlayer, public Component {
public:
    void set_haut_parleur(HautParleur* haut_parleur) { this->haut_parleur_ = haut_parleur; }
    void setup() override {
        this->pref_ = this->make_entity_preference<bool>();
        bool sourdine = false;
        this->pref_.load(&sourdine);
        this->couper_(sourdine);
    }
    bool is_muted() const override { return this->sourdine_; }
    media_player::MediaPlayerTraits get_traits() override { return {}; }
    void control(const media_player::MediaPlayerCall& call) override {
        if (call.get_volume().has_value())
            this->volume = *call.get_volume();
        if (call.get_command().has_value()) {
            if (*call.get_command() == media_player::MEDIA_PLAYER_COMMAND_MUTE)
                this->couper_(true);
            else if (*call.get_command() == media_player::MEDIA_PLAYER_COMMAND_UNMUTE)
                this->couper_(false);
        }
        this->publish_state();
    }

protected:
    void couper_(bool sourdine) {
        this->haut_parleur_->set_mute_state(sourdine);
        this->sourdine_ = sourdine;
        this->pref_.save(&sourdine);
    }
    HautParleur* haut_parleur_{nullptr};
    ESPPreferenceObject pref_;
    bool sourdine_{false};
};

template <typename... Ts>
class SourdineAction : public Action<Ts...>, public Parented<HautParleur> {
public:
    explicit SourdineAction(bool sourdine) : sourdine_(sourdine) {}
    void play(const Ts&... x) override { this->parent_->set_mute_state(this->sourdine_); }

protected:
    bool sourdine_;
};

template <typename... Ts>
class EnMarcheCondition : public Condition<Ts...>, public Parented<HautParleur> {
public:
    explicit EnMarcheCondition(bool en_marche) : en_marche_(en_marche) {}
    bool check(const Ts&... x) override { return this->parent_->is_running() == this->en_marche_; }

protected:
    bool en_marche_;
};

}  // namespace esphome::son_essai
