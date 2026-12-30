// Le son de l'essai du réveil (tools/reveil/) : aucun son, mais la sourdine d'ESPHome
// 2026.12 (speaker/speaker.h, speaker/media_player/speaker_media_player.cpp). Le haut-parleur
// a la sienne, que le volume ne lève jamais ; le lecteur garde celle que Home Assistant a
// demandée, en flash, la pose sur le haut-parleur, et la repose au démarrage.
// Et le bus I2S que le micro et le haut-parleur se partagent (30/12/2026), avec l'assistant
// vocal et le mot de réveil réduits à ce qu'ils font du micro.
#pragma once

#include <string>

#include "esphome/components/media_player/media_player.h"
#include "esphome/components/rendu_muet/rendu_muet.h"
#include "esphome/core/automation.h"
#include "esphome/core/component.h"
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "esphome/core/preferences.h"

namespace esphome::son_essai {

// i2s_audio.h, `lock_` : le premier qui prend le bus le garde, l'autre réessaie chaque seconde.
class Bus {
public:
    bool prendre(uint32_t maintenant) {
        if (static_cast<int32_t>(maintenant - this->essai_) < 0)
            return false;
        this->essai_ = maintenant + 1000;
        if (pris)
            return false;
        return pris = this->tenu_ = true;
    }
    void rendre() {
        if (this->tenu_)
            pris = this->tenu_ = false;
    }
    bool tenu() const { return this->tenu_; }
    void essayer_des(uint32_t maintenant) { this->essai_ = maintenant; }

protected:
    static inline bool pris = false;
    bool tenu_{false};
    uint32_t essai_{0};
};

// i2s_audio_microphone.cpp : ouvert tant que quelqu'un le demande. Un arrêt reçu pendant qu'il
// s'ouvre ne compte qu'une fois ouvert.
class Micro : public Component {
public:
    void start() { this->demandes_++; }
    void stop() { this->demandes_--; }
    bool is_running() const { return this->etat_ == OUVERT; }
    void loop() override {
        const uint32_t t = millis();
        if (this->etat_ == FERME && this->demandes_ > 0) {
            this->etat_ = OUVRE;
            this->bus_.essayer_des(t);
        } else if (this->etat_ == OUVRE) {
            if (!this->bus_.tenu()) {
                if (this->bus_.prendre(t)) {
                    this->depuis_ = t;
                    this->tours_ = 0;
                }
            } else if (++this->tours_ > 3 && t - this->depuis_ >= DELAI_MS) {
                this->etat_ = OUVERT;
            }
        } else if (this->etat_ == OUVERT && this->demandes_ == 0) {
            this->etat_ = SE_FERME;
            this->depuis_ = t;
        } else if (this->etat_ == SE_FERME && t - this->depuis_ >= DELAI_MS) {
            this->bus_.rendre();
            this->etat_ = FERME;
        }
    }

protected:
    enum Etat : uint8_t { FERME,
                          OUVRE,
                          OUVERT,
                          SE_FERME };
    // Un ordre de grandeur, pas une mesure : bien moins que les 250 ms que la sonnerie laisse.
    static constexpr uint32_t DELAI_MS = 40;
    Etat etat_{FERME};
    int demandes_{0};
    uint32_t depuis_{0};
    // Un tour de boucle trop long ne doit pas l'ouvrir avant que l'assistant ait réagi.
    uint8_t tours_{0};
    Bus bus_;
};

// microphone_source.cpp : la prise de chacun sur le micro.
class Prise {
public:
    explicit Prise(Micro* micro) : micro_(micro) {}
    void start() {
        if (!this->prise_)
            this->micro_->start();
        this->prise_ = true;
    }
    void stop() {
        if (this->prise_)
            this->micro_->stop();
        this->prise_ = false;
    }
    bool is_running() const { return this->prise_ && this->micro_->is_running(); }

protected:
    Micro* micro_;
    bool prise_{false};
};

// micro_wake_word : écoute, ou non.
class MotDeReveil : public rendu_muet::ReveilMuet {
public:
    void set_prise(Prise* prise) { this->prise_ = prise; }
    void start() {
        this->prise_->start();
        this->en_marche_ = true;
    }
    void stop() {
        this->prise_->stop();
        this->en_marche_ = false;
    }
    bool is_running() const { return this->en_marche_; }
    // Le micro est ouvert pour lui : il entendrait « Stop ».
    bool entend() const { return this->prise_->is_running(); }

protected:
    Prise* prise_{nullptr};
    bool en_marche_{false};
};

// voice_assistant.cpp (2026.12.2), les états qui touchent au micro. Personne ne répond : une
// écoute ouverte le reste. Le défaut d'ESPHome y est, STOP_MICROPHONE dans loop().
class Assistant : public rendu_muet::AssistantMuet {
public:
    void set_prise(Prise* prise) { this->prise_ = prise; }
    bool is_running() const { return this->etat_ != IDLE; }
    bool ouvre_le_micro() const { return this->etat_ == STARTING_MICROPHONE; }
    Trigger<std::string, std::string>* get_error_trigger() { return &this->error_trigger_; }
    void request_start() {
        if (this->etat_ == IDLE)
            this->etat_ = START_MICROPHONE;
    }
    void request_stop() {
        if (this->etat_ != IDLE && this->etat_ != STOPPING_MICROPHONE)
            this->etat_ = STOP_MICROPHONE;
    }
    // Une erreur envoyée par Home Assistant (on_event, VOICE_ASSISTANT_ERROR).
    void erreur() {
        this->request_stop();
        this->error_trigger_.trigger("essai", "essai");
    }
    void loop() override {
        switch (this->etat_) {
            case START_MICROPHONE:
                this->prise_->start();
                this->etat_ = STARTING_MICROPHONE;
                break;
            case STARTING_MICROPHONE:
                if (this->prise_->is_running())
                    this->etat_ = STREAMING_MICROPHONE;
                break;
            case STOP_MICROPHONE:
                if (this->prise_->is_running()) {
                    this->prise_->stop();
                    this->etat_ = STOPPING_MICROPHONE;
                } else {
                    this->etat_ = IDLE;  // la prise reste prise si le micro s'ouvrait
                }
                break;
            case STOPPING_MICROPHONE:
                if (!this->prise_->is_running())
                    this->etat_ = IDLE;
                break;
            default:
                break;
        }
    }

protected:
    enum Etat : uint8_t {
        IDLE,
        START_MICROPHONE,
        STARTING_MICROPHONE,
        STREAMING_MICROPHONE,
        STOP_MICROPHONE,
        STOPPING_MICROPHONE
    };
    Etat etat_{IDLE};
    Prise* prise_{nullptr};
    Trigger<std::string, std::string> error_trigger_;
};

class HautParleur : public Component {
public:
    // En marche tant que la mélodie joue (composants/rtttl), comme le vrai : la sonnerie attend
    // qu'il démarre, et un haut-parleur toujours à l'arrêt lui ferait perdre 5 s par passage.
    static inline bool en_marche = false;
    // Celui du codec, que la mélodie et le lecteur écrivent tous les deux : le dernier gagne.
    static inline float volume = 1.0f;
    void set_volume(float v) { volume = v; }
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
            HautParleur::volume = this->volume = *call.get_volume();
        // Toute autre adresse est morte : aucun son.
        if (call.get_media_url().has_value() && call.get_media_url()->find("piste-longue") != std::string::npos)
            this->jouer_("PISTE", PISTE_MS);
        if (call.get_command().has_value()) {
            if (*call.get_command() == media_player::MEDIA_PLAYER_COMMAND_STOP)
                this->se_taire_();
            if (*call.get_command() == media_player::MEDIA_PLAYER_COMMAND_MUTE)
                this->couper_(true);
            else if (*call.get_command() == media_player::MEDIA_PLAYER_COMMAND_UNMUTE)
                this->couper_(false);
        }
        this->publish_state();
    }
    // Une voix envoyée par Home Assistant : « en annonce » dès l'adresse reçue, un son quand elle
    // arrive et que le bus est libre. Sans toucher au volume, comme speaker_media_player.cpp.
    void parler() { this->jouer_("VOIX", VOIX_MS); }
    void loop() override {
        if (this->state != media_player::MEDIA_PLAYER_STATE_ANNOUNCING)
            return;
        const uint32_t t = millis();
        if (!this->bus_.tenu()) {
            if (!this->bus_.prendre(t))
                return;
            this->depuis_ = t;
            HautParleur::en_marche = true;
        }
        if (HautParleur::volume != this->entendu_) {
            this->entendu_ = HautParleur::volume;
            ESP_LOGI("essai", "%s volume=%.3f", this->son_, this->entendu_);
        }
        if (t - this->depuis_ >= this->duree_) {
            this->se_taire_();
            this->publish_state();
        }
    }

protected:
    static constexpr uint32_t ARRIVEE_MS = 500;
    static constexpr uint32_t VOIX_MS = 3000;
    static constexpr uint32_t PISTE_MS = 200000;  // plus que les 90 s d'un passage
    // Un son en remplace un autre sans que le lecteur quitte « en annonce », comme le vrai.
    void jouer_(const char* son, uint32_t duree) {
        this->son_ = son;
        this->duree_ = duree;
        this->entendu_ = -1.0f;
        this->state = media_player::MEDIA_PLAYER_STATE_ANNOUNCING;
        this->publish_state();
        this->depuis_ = millis();
        this->bus_.essayer_des(this->depuis_ + ARRIVEE_MS);
    }
    void se_taire_() {
        if (this->state != media_player::MEDIA_PLAYER_STATE_ANNOUNCING)
            return;
        this->state = media_player::MEDIA_PLAYER_STATE_IDLE;
        if (this->bus_.tenu())
            HautParleur::en_marche = false;
        this->bus_.rendre();
    }
    void couper_(bool sourdine) {
        this->haut_parleur_->set_mute_state(sourdine);
        this->sourdine_ = sourdine;
        this->pref_.save(&sourdine);
    }
    HautParleur* haut_parleur_{nullptr};
    ESPPreferenceObject pref_;
    bool sourdine_{false};
    Bus bus_;
    const char* son_{""};
    uint32_t depuis_{0};
    uint32_t duree_{0};
    float entendu_{-1.0f};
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
