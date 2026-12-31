/**
 * [AI-CONTEXT]
 * @file tab5_custom.h
 * @role Contrat C++ du HMI : déclarations appelées par les lambdas YAML, structures
 *       des widgets, état partagé. En-tête parapluie de la couche `tab5_*.cpp` : depuis
 *       le 08/10/2026, les déclarations vivent dans un en-tête par module (tab5_forecast.h
 *       … tab5_theme.h, inclus ci-dessous dans l'ordre de leurs dépendances) ; les lambdas
 *       et les unités n'incluent toujours que lui.
 * @architecture_constraint Les jetons (UIColor, UIAnim, UIIdle) vivent dans
 *       `tab5_tokens.h`, inclus ici : les lambdas les voient comme avant, et les
 *       jeux peuvent n'inclure que les jetons (25/09/2026, audit lot 8a).
 * @ai_instruction Ne JAMAIS recréer des constantes de couleurs ailleurs : ajouter
 *       un jeton dans `tab5_tokens.h`. Une déclaration nouvelle va dans l'en-tête de son
 *       module, pas ici ; un module nouveau = un en-tête de plus, inclus ici et listé sous
 *       `includes:` des deux configurations racine.
 */
#pragma once
#include "esphome.h"
#include "tab5_tokens.h"
#include "tab5_core.h"
#include "tab5_batterie.h"  // batterie et chargeur (08/10/2026) : présence, niveau, consommation
#include "tab5_demarrage.h"  // chronologie du démarrage (10/10/2026), publiée vers HA
#include "tab5_i18n.h"
#include <initializer_list>
#include <string>
#include <vector>

// Un en-tête par module (08/10/2026), dans l'ordre de leurs dépendances.
#include "tab5_forecast.h"
#include "tab5_services.h"
#include "tab5_anim.h"
#include "tab5_text.h"
#include "tab5_central.h"
#include "tab5_cards.h"
#include "tab5_console.h"
#include "tab5_clim.h"
#include "tab5_assist.h"
#include "tab5_calendar.h"
#include "tab5_journal.h"
#include "tab5_zones.h"
#include "tab5_tuiles.h"
#include "tab5_rangee.h"
#include "tab5_reglables.h"
#include "tab5_roue.h"
#include "tab5_energie.h"
#include "tab5_reglages.h"
#include "tab5_historique.h"
#include "tab5_meteo.h"
#include "tab5_style_meteo.h"
#include "tab5_ciel_page.h"
#include "tab5_zone_gauche.h"
#include "tab5_interface.h"
#include "tab5_lecteur.h"
#include "tab5_musique.h"
#include "tab5_cameras.h"
#include "tab5_suivi.h"
#include "tab5_froid.h"
#include "tab5_serveur_ia.h"
#include "tab5_voitures.h"
#include "tab5_voitures_charge.h"
#include "tab5_voitures_trajets.h"
#include "tab5_voitures_etat.h"   // la page « État » du popup Voitures (ADR-0081)
#include "tab5_telecommande.h"
#include "tab5_alertes.h"
#include "tab5_maison.h"
#include "tab5_piece_climat.h"
#include "tab5_theme.h"
#include "tab5_fetes.h"  // décors animés des thèmes festifs et capsules de contraste
#include "tab5_barre_demarrage.h"  // barre de chargement du démarrage (16/10/2026)

// Données calendrier/prévisions, dates locales, jours et mois en toutes lettres :
// logique PURE, déclarée dans tab5_core.h (compilable et testable sur PC).
namespace esphome { namespace font { class Font; } }

// Le jeu de bille vit desormais dans marble_game.h / marble_game.cpp
// (namespace Marble). L'ancien prototype `namespace Game` a ete retire.

// setup(), écrite par ESPHome dans main.cpp, construit tout l'écran : une seule fonction de
// ~490 Ko, que GCC mettait 3 à 6 min à optimiser en -O2 pour du code joué UNE fois au
// démarrage. En -O1 (22/12/2026) : main.cpp en ~1 min et ~75 Ko de moins. Seule cette
// fonction change ; les lambdas de main.cpp et tout le reste gardent l'option du projet.
// [AI-WARNING] Ici malgré la règle du haut du fichier : setup() n'est d'aucun module, et
// l'attribut doit être vu avant sa définition dans main.cpp.
// En -O1, GCC ne fait pas de saut terminal (-foptimize-sibling-calls est une option de -O2) :
// setup() garde son cadre de pile, ~2,1 Ko, pendant App.setup(), alors qu'en -O2 elle le rend
// avant. Déduit du code -O2 et des options de GCC, pas mesuré : relire « Tab5 Stack Free Min »
// sur la tablette avant de fusionner, et après tout ajout au démarrage.
#if defined(USE_ESP32) && defined(__GNUC__) && !defined(__clang__)
void setup() __attribute__((optimize("O1")));
#endif

// UIColor (couleurs sémantiques) : voir tab5_tokens.h.
