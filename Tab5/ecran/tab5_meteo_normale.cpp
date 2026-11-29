/**
 * [AI-CONTEXT]
 * @file tab5_meteo_normale.cpp
 * @role Page « Normale » du popup Météo (ADR-0087, 29/11/2026, esquisse D choisie par Axel) :
 *       aujourd'hui face aux normales du mois (fiches climatologiques de Météo-France,
 *       1991-2020), d'après le capteur « Écart à la normale » de l'intégration Vigie, que HA
 *       pousse par tab5_maj_normale (sensor.tab5_normale, packages/tab5_meteo_sources.yaml).
 *         - un titre à la couleur du jugement du capteur (« Plus doux que la normale de
 *           novembre », « Record de froid de novembre battu »…) et les écarts du jour et de
 *           la nuit au dixième (« +2,7° le jour, +5,4° la nuit ») ;
 *         - un thermomètre horizontal gradué tous les 5° (10° sur un écart de plus de 60°) :
 *           la bande des normales (mini → maxi du mois) et leurs valeurs dessous, la journée
 *           prévue en dégradé des couleurs de la température, le record de froid et le
 *           record de chaleur avec leur date, le maxi prévu ; l'échelle est bornée par ce qui
 *           est connu, avec une marge (normale_echelle, tab5_parse.h), jamais fixe ;
 *         - la pluie prévue du jour et le record de pluie en un jour du mois ;
 *         - la station, sa distance et la source, en pied.
 *       Ne dit que ce qui est connu : un champ inconnu cache son élément, jamais « 0 ».
 * @architecture_constraint Lecture, échelle, textes et étalement des étiquettes sont dans le
 *       socle (normale_lire, normale_echelle, normale_titre, normale_ecarts_texte,
 *       normale_nombre, normale_date_texte, etiquettes_etaler : testés et fuzzés sur PC).
 *       Ici, seulement les widgets : créés UNE fois dans meteo_zone_normale à la première
 *       ouverture du popup (normale_construire, appelée par tab5_meteo.cpp), écrits par les
 *       helpers qui comparent (ui_text, ui_poser…). Aucune couleur en dur : UIColor (règle 1).
 *       L'onglet et la page n'existent que si normale_recue() (tab5_meteo.cpp : nombre_pages,
 *       meteo_afficher_page, meteo_normale_changee). Pas d'lv_chart (désactivé) : des
 *       rectangles (ui_rectangle).
 * @geometry Dessinée pour la zone du Tab5 (1166 × 578, sous une carte de verre du corps
 *       entier) ; sur une autre carte (7B, 1024×600) les positions verticales et la piste sont
 *       ramenées au corps (hauteur_carte, largeur_carte) et chaque rangée de texte se pose sous
 *       la précédente à la hauteur réelle de sa police (roboto_22 ne rétrécit pas) : rien ne
 *       se chevauche, le pied reste dans la zone (tests/test_meteo_popup.py).
 * @ai_instruction Un texte affiché passe par tr() (Tab5/lang/*.yaml, gen_i18n.py). Un champ
 *       de plus au payload : à la fin (normale_lire), puis son élément ici.
 */
#include "tab5_internal.h"
#include "tab5_geometrie.h"
#include "tab5_parse.h"
#include "lvgl.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

NormaleLue s_n;            // la dernière normale lue (presente = la page existe)
std::string s_recu;        // son payload : le même, revenu, ne repeint rien

// Zone de la page (meteo_popup.yaml : meteo_zone_normale), sous la carte de verre.
constexpr int32_t kZoneNormaleH = kCorpsH - 2 * hauteur_carte(10);
constexpr int32_t kL = kGraphiqueL;
// Thermomètre : piste de x kPisteX à kPisteX + kPisteL, à y kPisteY ; la journée en barre plus
// fine dedans ; repères des records et du maxi au-dessus, graduations dessous.
constexpr int32_t kPisteX = largeur_carte(56);
constexpr int32_t kPisteL = kL - 2 * kPisteX;
constexpr int32_t kPisteY = hauteur_carte(246);
constexpr int32_t kPisteH = hauteur_carte(30);
constexpr int32_t kJourH = kPisteH - 2 * hauteur_carte(8);
constexpr int32_t kRepereH = hauteur_carte(14);
constexpr int32_t kRepereY = kPisteY - kRepereH - 2;
constexpr int32_t kGradH = 8;
constexpr int kGradMax = 16;             // 130° d'écart au plus, tous les 10° : 14
constexpr int32_t kEcartEtiquettes = 24; // entre deux blocs d'étiquettes au-dessus de la piste

// Repères au-dessus de la piste, dans cet ordre.
enum Repere : int { REPERE_FROID = 0,
                    REPERE_MAXI = 1,
                    REPERE_CHAUD = 2,
                    NB_REPERES = 3 };

struct Page {
    lv_obj_t* titre = nullptr;
    lv_obj_t* ecarts = nullptr;
    lv_obj_t* piste = nullptr;
    lv_obj_t* bande = nullptr;             // normales du mois
    lv_obj_t* jour = nullptr;              // mini → maxi prévus
    lv_obj_t* grad[kGradMax] = {};
    lv_obj_t* grad_txt[kGradMax] = {};
    lv_obj_t* repere[NB_REPERES] = {};
    lv_obj_t* valeur[NB_REPERES] = {};
    lv_obj_t* libelle[NB_REPERES] = {};
    lv_obj_t* trait_normales = nullptr;
    lv_obj_t* normales = nullptr;          // « 7,9° – 15,4° »
    lv_obj_t* normales_txt = nullptr;      // « normales du mois »
    lv_obj_t* pluie = nullptr;
    lv_obj_t* pluie_record = nullptr;
    lv_obj_t* pied = nullptr;
    // Rangées de texte, posées à la hauteur réelle des polices (normale_construire).
    int32_t titre_y = 0, ecarts_y = 0, valeur_y = 0, libelle_y = 0, grad_y = 0, normales_y = 0,
            normales_txt_y = 0, pluie_y = 0, pluie_record_y = 0, pied_y = 0;
    int32_t ligne22 = 26, ligne32 = 38, ligne45 = 53;
};
Page s_p;

int32_t hauteur_police(lv_obj_t* o, int32_t defaut) {
    const lv_font_t* f = o != nullptr ? lv_obj_get_style_text_font(o, LV_PART_MAIN) : nullptr;
    return f != nullptr ? lv_font_get_line_height(f) : defaut;
}

// Un texte non cliquable, masqué, dans sa police ; posé ensuite par poser_texte / une_ligne.
lv_obj_t* etiquette(lv_obj_t* z, esphome::font::Font* police, lv_text_align_t align) {
    lv_obj_t* l = lv_label_create(z);
    if (police != nullptr) esphome::lvgl::lv_obj_set_style_text_font(l, police, LV_PART_MAIN);
    lv_label_set_text(l, "");
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_CLIP);
    lv_obj_set_style_text_align(l, align, LV_PART_MAIN);
    lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN);
    return l;
}

// Une ligne de toute la largeur, coupée par « … » si elle ne tient pas (titre, écarts, pied).
lv_obj_t* une_ligne(lv_obj_t* z, esphome::font::Font* police, lv_text_align_t align) {
    lv_obj_t* l = etiquette(z, police, align);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    return l;
}

// Pose un texte à sa largeur naturelle (bornée à la zone), le bord gauche à `x` ; "" le cache.
void poser_texte(lv_obj_t* l, const char* txt, int32_t x, int32_t y) {
    if (l == nullptr) return;
    if (txt == nullptr || txt[0] == '\0') {
        ui_hidden(l, true);
        return;
    }
    ui_text(l, txt);
    int32_t w = ui_largeur_texte(l, txt) + 2;
    if (w > kL) w = kL;
    if (x > kL - w) x = kL - w;
    if (x < 0) x = 0;
    ui_poser(l, x, y, w, LV_SIZE_CONTENT);
}

// Pose une ligne de toute la largeur (hauteur d'une ligne : « … » au bout) ; "" la cache.
void poser_ligne(lv_obj_t* l, const std::string& txt, int32_t y, int32_t hauteur) {
    if (txt.empty()) {
        ui_hidden(l, true);
        return;
    }
    ui_text(l, txt.c_str());
    ui_poser(l, 0, y, kL, hauteur);
}

// « 18,1° », « −5,7° » ; "" si inconnu.
void degres(char* out, size_t n, float v, bool signe = false) {
    normale_nombre(out, n > 3 ? n - 3 : n, v, signe);
    if (out[0] != '\0') std::strncat(out, "\xC2\xB0", n - std::strlen(out) - 1);
}

uint32_t couleur_titre(NormaleVerdict v) {
    switch (v) {
        case NormaleVerdict::RECORD_CHALEUR: return UIColor.ALERT_RED;
        case NormaleVerdict::PLUS_DOUX: return UIColor.TEMP_MAX;
        case NormaleVerdict::RECORD_FROID:
        case NormaleVerdict::PLUS_FRAIS: return UIColor.TEMP_MIN;
        default: return UIColor.TEXT_PRIMARY;
    }
}

}  // namespace

bool normale_recue() { return s_n.presente; }

void meteo_normale_recue(const std::string& payload) {
    if (payload_trop_long("tab5.meteo", payload.size())) return;
    if (payload == s_recu) return;
    s_recu = payload;
    normale_lire(Champ{payload.data(), payload.size()}, s_n);
    meteo_normale_changee();
}

void normale_construire() {
    lv_obj_t* z = g_meteo_ui.zone_normale;
    if (z == nullptr || s_p.titre != nullptr) return;
    esphome::font::Font* p = g_meteo_ui.police;
    esphome::font::Font* pg = g_meteo_ui.police_grasse;
    // Ordre de création = ordre de dessin : piste, normales, journée, puis les traits et les textes.
    s_p.piste = ui_rectangle(z, LV_OPA_COVER, LV_RADIUS_CIRCLE);
    s_p.bande = ui_rectangle(z, LV_OPA_60, 6);
    s_p.jour = ui_rectangle(z, LV_OPA_COVER, LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_grad_dir(s_p.jour, LV_GRAD_DIR_HOR, LV_PART_MAIN);
    for (int i = 0; i < kGradMax; i++) {
        s_p.grad[i] = ui_rectangle(z, LV_OPA_COVER, 0);
        s_p.grad_txt[i] = etiquette(z, p, LV_TEXT_ALIGN_CENTER);
    }
    s_p.trait_normales = ui_rectangle(z, LV_OPA_COVER, 0);
    for (int r = 0; r < NB_REPERES; r++) {
        s_p.repere[r] = ui_rectangle(z, LV_OPA_COVER, 0);
        s_p.valeur[r] = etiquette(z, pg, LV_TEXT_ALIGN_CENTER);
        s_p.libelle[r] = etiquette(z, p, LV_TEXT_ALIGN_CENTER);
    }
    s_p.normales = etiquette(z, pg, LV_TEXT_ALIGN_CENTER);
    s_p.normales_txt = etiquette(z, p, LV_TEXT_ALIGN_CENTER);
    s_p.titre = une_ligne(z, g_meteo_ui.police_titre != nullptr ? g_meteo_ui.police_titre : pg, LV_TEXT_ALIGN_LEFT);
    s_p.ecarts = une_ligne(z, pg, LV_TEXT_ALIGN_LEFT);
    s_p.pluie = etiquette(z, pg, LV_TEXT_ALIGN_LEFT);
    s_p.pluie_record = etiquette(z, p, LV_TEXT_ALIGN_LEFT);
    s_p.pied = une_ligne(z, p, LV_TEXT_ALIGN_RIGHT);
    // Rangées : à la hauteur réelle des polices (roboto_32_b et roboto_45_b suivent la carte,
    // roboto_22 non), l'espace entre elles ramené au corps.
    Page& g = s_p;
    g.ligne22 = hauteur_police(g.pied, 26);
    g.ligne32 = hauteur_police(g.ecarts, 38);
    g.ligne45 = hauteur_police(g.titre, 53);
    g.titre_y = hauteur_carte(14);
    g.ecarts_y = g.titre_y + g.ligne45 + hauteur_carte(4);
    // Au-dessus de la piste : la valeur, puis son libellé, le bas contre le repère.
    g.libelle_y = kRepereY - 4 - g.ligne22;
    g.valeur_y = g.libelle_y - g.ligne32;
    // Dessous : graduations, puis les normales (valeurs et libellé), la pluie, le pied.
    g.grad_y = kPisteY + kPisteH + kGradH + 4;
    g.normales_y = g.grad_y + g.ligne22 + hauteur_carte(10);
    g.normales_txt_y = g.normales_y + g.ligne32;
    g.pied_y = kZoneNormaleH - g.ligne22 - hauteur_carte(6);
    g.pluie_record_y = g.pied_y - hauteur_carte(30) - g.ligne22;
    g.pluie_y = g.pluie_record_y - g.ligne32 - 2;
    const int32_t sous_normales = g.normales_txt_y + g.ligne22 + hauteur_carte(12);
    if (g.pluie_y < sous_normales) {
        // Corps trop bas (ne se produit ni sur le Tab5 ni sur la 7B) : la pluie suit les normales.
        g.pluie_y = sous_normales;
        g.pluie_record_y = g.pluie_y + g.ligne32 + 2;
    }
    lv_obj_set_size(s_p.titre, kL, g.ligne45);
}

void normale_couleurs() {
    if (s_p.titre == nullptr) return;
    ui_style_couleur(s_p.piste, LV_STYLE_BG_COLOR, UIColor.ARC_TRACK);
    ui_style_couleur(s_p.bande, LV_STYLE_BG_COLOR, UIColor.TEXT_DIM);
    for (int i = 0; i < kGradMax; i++) {
        ui_style_couleur(s_p.grad[i], LV_STYLE_BG_COLOR, UIColor.TEXT_DIM);
        ui_text_color(s_p.grad_txt[i], UIColor.TEXT_DIM);
    }
    ui_style_couleur(s_p.trait_normales, LV_STYLE_BG_COLOR, UIColor.TEXT_PRIMARY);
    for (lv_obj_t* o : s_p.libelle) ui_text_color(o, UIColor.TEXT_DIM);
    ui_text_color(s_p.ecarts, UIColor.TEXT_PRIMARY);
    ui_text_color(s_p.normales, UIColor.TEXT_PRIMARY);
    ui_text_color(s_p.normales_txt, UIColor.TEXT_DIM);
    ui_text_color(s_p.pluie, UIColor.RAIN_VALUE);
    ui_text_color(s_p.pluie_record, UIColor.TEXT_DIM);
    ui_text_color(s_p.pied, UIColor.TEXT_DIM);
}

void normale_peindre() {
    if (s_p.titre == nullptr || !s_n.presente) return;
    const NormaleLue& n = s_n;
    const Page& g = s_p;
    char a[40], b[40], c[96];

    // Titre et écarts.
    poser_ligne(g.titre, normale_titre(n), g.titre_y, g.ligne45);
    ui_text_color(g.titre, couleur_titre(n.verdict));
    poser_ligne(g.ecarts, normale_ecarts_texte(n), g.ecarts_y, g.ligne32);

    // Thermomètre.
    const NormaleEchelle e = normale_echelle(n);
    const auto x_de = [&e](float t) {
        return kPisteX + static_cast<int32_t>(lroundf((t - e.bas) / (e.haut - e.bas) * kPisteL));
    };
    ui_poser(g.piste, kPisteX, kPisteY, kPisteL, kPisteH);
    const float nmin = std::fmin(n.normale_min, n.normale_max), nmax = std::fmax(n.normale_min, n.normale_max);
    const int32_t b0 = x_de(nmin), b1 = x_de(nmax);
    ui_poser(g.bande, b0, kPisteY, b1 - b0 > 4 ? b1 - b0 : 4, kPisteH);
    if (std::isfinite(n.mini) && std::isfinite(n.maxi)) {
        int32_t j0 = x_de(std::fmin(n.mini, n.maxi)), j1 = x_de(std::fmax(n.mini, n.maxi));
        if (j1 - j0 < kJourH) {
            const int32_t m = (j0 + j1) / 2;
            j0 = m - kJourH / 2;
            j1 = m + kJourH / 2;
        }
        ui_style_couleur(g.jour, LV_STYLE_BG_COLOR, get_temperature_color(n.mini));
        ui_style_couleur(g.jour, LV_STYLE_BG_GRAD_COLOR, get_temperature_color(n.maxi));
        ui_poser(g.jour, j0, kPisteY + (kPisteH - kJourH) / 2, j1 - j0, kJourH);
    } else {
        ui_hidden(g.jour, true);
    }

    // Normales : un trait du milieu de la bande vers leurs valeurs, sous les graduations.
    const int32_t xn = (b0 + b1) / 2;
    normale_nombre(a, sizeof(a), nmin, false);
    normale_nombre(b, sizeof(b), nmax, false);
    snprintf(c, sizeof(c), "%s\xC2\xB0 \xE2\x80\x93 %s\xC2\xB0", a, b);
    const int32_t wn = ui_largeur_texte(g.normales, c) + 2;
    poser_texte(g.normales, c, xn - wn / 2, g.normales_y);
    const char* nt = tr("normales du mois");
    poser_texte(g.normales_txt, nt, xn - (ui_largeur_texte(g.normales_txt, nt) + 2) / 2, g.normales_txt_y);
    ui_poser(g.trait_normales, xn - 1, kPisteY + kPisteH, 2, g.normales_y - 4 - (kPisteY + kPisteH));

    // Graduations : tous les `pas` degrés dans l'échelle ; un nombre qui toucherait le trait des
    // normales ou sortirait de la zone est caché (son trait reste).
    int k = 0;
    for (int v = static_cast<int>(std::ceil(e.bas / e.pas)) * e.pas; v <= e.haut && k < kGradMax; v += e.pas, k++) {
        const int32_t x = x_de(static_cast<float>(v));
        ui_poser(g.grad[k], x, kPisteY + kPisteH + 3, 1, kGradH);
        if (v < 0) snprintf(a, sizeof(a), "\xE2\x88\x92%d\xC2\xB0", -v);
        else snprintf(a, sizeof(a), "%d\xC2\xB0", v);
        const int32_t w = ui_largeur_texte(g.grad_txt[k], a) + 2;
        const int32_t x0 = x - w / 2;
        const bool cache = x0 < 0 || x0 + w > kL || std::abs(x - xn) < w / 2 + 6;
        if (cache) {
            ui_hidden(g.grad_txt[k], true);
        } else {
            ui_text(g.grad_txt[k], a);
            ui_poser(g.grad_txt[k], x0, g.grad_y, w, LV_SIZE_CONTENT);
        }
    }
    for (; k < kGradMax; k++) {
        ui_hidden(g.grad[k], true);
        ui_hidden(g.grad_txt[k], true);
    }

    // Repères au-dessus : records (avec leur date) et maxi prévu, étalés sans se toucher. Faute
    // de place : d'abord sans le texte du maxi (son trait reste), puis sans les dates.
    const float vals[NB_REPERES] = {n.record_froid, n.maxi, n.record_chaud};
    const uint32_t teintes[NB_REPERES] = {UIColor.TEMP_MIN, std::isfinite(n.maxi) ? get_temperature_color(n.maxi) : 0,
                                          UIColor.ALERT_RED};
    char val[NB_REPERES][24] = {};
    std::string lib_long[NB_REPERES], lib_court[NB_REPERES];
    const std::string d_froid = normale_date_texte(n.date_froid), d_chaud = normale_date_texte(n.date_chaud);
    lib_court[REPERE_FROID] = tr("record de froid");
    lib_long[REPERE_FROID] = d_froid.empty() ? lib_court[REPERE_FROID]
                                             : tr_fill("record de froid, {date}", {{"date", d_froid}});
    lib_court[REPERE_MAXI] = lib_long[REPERE_MAXI] = tr("maxi prévu");
    lib_court[REPERE_CHAUD] = tr("record de chaleur");
    lib_long[REPERE_CHAUD] = d_chaud.empty() ? lib_court[REPERE_CHAUD]
                                             : tr_fill("record de chaleur, {date}", {{"date", d_chaud}});
    int32_t centre[NB_REPERES], largeur[NB_REPERES], gauche[NB_REPERES];
    int idx[NB_REPERES], m = 0;
    for (int r = 0; r < NB_REPERES; r++) {
        if (!std::isfinite(vals[r])) {
            for (lv_obj_t* o : {g.repere[r], g.valeur[r], g.libelle[r]}) ui_hidden(o, true);
            continue;
        }
        degres(val[r], sizeof(val[r]), vals[r]);
        const int32_t x = x_de(vals[r]);
        ui_style_couleur(g.repere[r], LV_STYLE_BG_COLOR, teintes[r]);
        ui_poser(g.repere[r], x - 1, kRepereY, 3, kRepereH);
        ui_text_color(g.valeur[r], teintes[r]);
        idx[m] = r;
        centre[m++] = x;
    }
    bool avec_maxi = true, avec_dates = true;
    for (int essai = 0; essai < 3; essai++) {
        avec_maxi = essai == 0;
        avec_dates = essai < 2;
        int q = 0;
        for (int i = 0; i < m; i++) {
            const int r = idx[i];
            if (r == REPERE_MAXI && !avec_maxi) continue;
            const std::string& l = avec_dates ? lib_long[r] : lib_court[r];
            const int32_t wv = ui_largeur_texte(g.valeur[r], val[r]), wl = ui_largeur_texte(g.libelle[r], l.c_str());
            largeur[q] = (wv > wl ? wv : wl) + 4;
            centre[q] = x_de(vals[r]);
            q++;
        }
        if (q == 0 || etiquettes_etaler(centre, largeur, q, kL, kEcartEtiquettes, gauche) || essai == 2) {
            q = 0;
            for (int i = 0; i < m; i++) {
                const int r = idx[i];
                if (r == REPERE_MAXI && !avec_maxi) {
                    ui_hidden(g.valeur[r], true);
                    ui_hidden(g.libelle[r], true);
                    continue;
                }
                const int32_t mil = gauche[q] + largeur[q] / 2;
                const std::string& l = avec_dates ? lib_long[r] : lib_court[r];
                poser_texte(g.valeur[r], val[r], mil - (ui_largeur_texte(g.valeur[r], val[r]) + 2) / 2, g.valeur_y);
                poser_texte(g.libelle[r], l.c_str(), mil - (ui_largeur_texte(g.libelle[r], l.c_str()) + 2) / 2,
                            g.libelle_y);
                q++;
            }
            break;
        }
    }

    // Pluie du jour et record en un jour du mois.
    if (std::isfinite(n.pluie)) {
        normale_nombre(a, sizeof(a), n.pluie, false);
        const std::string t = tr_fill("Pluie du jour {mm} mm", {{"mm", a}});
        poser_texte(g.pluie, t.c_str(), 0, g.pluie_y);
    } else {
        ui_hidden(g.pluie, true);
    }
    if (std::isfinite(n.record_pluie)) {
        normale_nombre(a, sizeof(a), n.record_pluie, false);
        const std::string d = normale_date_texte(n.date_pluie);
        const std::string t = d.empty() ? tr_fill("record en un jour : {mm} mm", {{"mm", a}})
                                        : tr_fill("record en un jour : {mm} mm ({date})", {{"mm", a}, {"date", d}});
        poser_texte(g.pluie_record, t.c_str(), 0, g.pluie_record_y);
    } else {
        ui_hidden(g.pluie_record, true);
    }

    // Pied : la station et sa distance, la source.
    std::string pied;
    if (n.station[0] != '\0') {
        if (std::isfinite(n.distance_km)) {
            normale_nombre(a, sizeof(a), n.distance_km, false);
            pied = tr_fill("Station {station}, à {km} km", {{"station", n.station}, {"km", a}});
        } else {
            pied = tr_fill("Station {station}", {{"station", n.station}});
        }
        pied += " \xC2\xB7 ";
    }
    pied += tr("Météo-France, normales 1991-2020");
    poser_ligne(g.pied, pied, g.pied_y, g.ligne22);
}
