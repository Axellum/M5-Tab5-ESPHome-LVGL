/**
 * [AI-CONTEXT]
 * @file tab5_fetes.h
 * @role Décors animés des thèmes festifs (Noël, Nouvel An, Anniversaire) et capsules de
 *       contraste automatiques sur les fonds de jour saturés (tab5_fetes.cpp).
 * @architecture_constraint Inclus par tab5_custom.h et listé sous `includes:` des deux
 *       configurations racine (tab5-ha-hmi.yaml, tab5-rendu-host.yaml). Chaque fonction
 *       déclarée ici est appelée depuis un YAML (règle 12 de check_tab5_code_rules.py).
 */
#pragma once
#include "esphome.h"
#include "tab5_economie.h"

// Met à jour les capsules de contraste (fonds vifs en mode clair) et les décors festifs
// du thème actif sur `page_main`, juste sous `ancre_popups` (reglables_liste) pour ne
// jamais recouvrir les popups ni les roues. `zone_vocal` sert à masquer la capsule micro
// quand la zone gauche affiche autre chose que le vocal. `decors_actifs` = switch HA.
void fetes_appliquer(lv_obj_t* page_main, lv_obj_t* ancre_popups, lv_obj_t* zone_vocal, bool decors_actifs);

// Synchronise la mise en pause du timer d'animation avec le niveau d'animations (Full /
// Essential / None) et l'état du rétroéclairage (appelé par tab5_economie_appliquer).
void fetes_etat_ecran(ChoixAnimations animations, bool ecran_allume);

// Alimente la boule à neige interactive (Saint-Nicolas) avec les 3 axes bruts du BMI270
// en g (appelé localement par tab5-imu.yaml, zéro trafic Home Assistant).
void fetes_imu_echantillon(float ax, float ay, float az);

// Vrai quand le décor actif sur l'accueil utilise l'IMU (boule à neige Saint-Nicolas) :
// lu par imu_cadence_a_changer() (tab5_registry.cpp) pour passer le BMI270 à 20 Hz.
bool fetes_besoin_imu();
