#pragma once
/**
 * [AI-CONTEXT]
 * @file tab5_ciel_page.h
 * @role Style « Ciel dessiné » de la page « Aujourd'hui » du popup Météo (ADR-0091) : l'image du
 *       ciel (peinte par tab5_ciel.cpp, pur) dans un tampon en PSRAM, et l'objet qui la pose en
 *       colonnes arrondies avec les heures, les températures, la pluie et le vent. On glisse le
 *       doigt sur les heures : la carte du haut suit (tab5_meteo.cpp).
 */
#include "lvgl.h"

// Les heures ont changé, ou le style vient d'être choisi : le ciel est à repeindre, en tâche de
// fond, popup ouvert ou non. Rien hors du style « Ciel dessiné ».
void ciel_page_actualiser();
// Montre le ciel dans la zone des heures ; faux si sa mémoire a été refusée (l'appelant garde
// « Nuages »). `n` heures, l'heure en cours dans la colonne `en_cours` (-1 : aucune).
bool ciel_page_montrer(int n, int en_cours);
void ciel_page_cacher();
// Heure sous le doigt, -1 : aucune (la carte du haut montre « Maintenant »).
int ciel_page_heure();
void ciel_page_oublier_heure();
