#pragma once
/**
 * [AI-CONTEXT]
 * @file tab5_ciel_page.h
 * @role Style « Ciel dessiné » du popup Météo (ADR-0091), pages « Aujourd'hui » (une colonne par
 *       heure) et « N jours » (une colonne par jour) : l'image du ciel (peinte par tab5_ciel.cpp,
 *       pur) dans un tampon en PSRAM, et l'objet qui la pose en colonnes arrondies avec les
 *       noms, les températures, la pluie et le vent. On glisse le doigt sur les colonnes : la
 *       carte du haut suit (tab5_meteo.cpp) ; au-delà de sept jours, glisser fait défiler et
 *       toucher choisit.
 */
#include <cstdint>

enum class CielVue : uint8_t { HEURES = 0,
                               JOURS = 1 };

// La prévision de cette vue a changé, ou le style vient d'être choisi : son ciel est à repeindre,
// en tâche de fond, popup ouvert ou non. Rien hors du style « Ciel dessiné ».
void ciel_page_actualiser(CielVue vue);
// Montre le ciel dans la zone des heures ; faux si sa mémoire a été refusée (l'appelant garde
// « Nuages »). `n` colonnes, celle du moment `en_cours` (-1 : aucune).
bool ciel_page_montrer(CielVue vue, int n, int en_cours);
void ciel_page_cacher();
// Colonne sous le doigt dans la vue montrée, -1 : aucune (la carte du haut montre le moment présent).
int ciel_page_choisie();
void ciel_page_oublier_choix();
