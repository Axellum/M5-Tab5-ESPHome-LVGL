/**
 * [AI-CONTEXT]
 * @file tab5_core.h
 * @role Logique PURE partagée par le HMI et le réveil : données calendrier /
 *       prévisions poussées par HA, dates locales (J+n, numéro de jour civil),
 *       jours et mois en toutes lettres. Et la présence de la batterie
 *       (PresenceBatterie, décidée par tab5_batterie.h depuis le 08/10/2026), le texte
 *       de la ligne « Batterie » et le calcul de la « Charge CPU » de la console système
 *       (06/10/2026).
 * @architecture_constraint Aucune dépendance ESPHome ni LVGL : ce fichier et
 *       tab5_core.cpp se compilent sur PC (tools/test_alarm_clock.cpp, g++ en CI).
 *       C'est ce qui permet de tester le moteur du réveil sans l'appareil — audit
 *       du 25/09/2026, lot 8b. `tab5_custom.h` l'inclut : le contrat YAML ne change pas.
 * @ai_instruction L'heure courante passe par `tab5_time_source` (par défaut
 *       `time`), jamais par `time(nullptr)` directement : c'est le seul moyen pour
 *       un test de simuler « aujourd'hui », un changement d'heure ou une nuit sans HA.
 *       « L'heure est-elle réglée ? » : tab5_heure_valide(), un seul seuil. Dates
 *       civiles (jour_civil, jours_du_mois) et heures « HH:MM » (hhmm_minutes) : ici,
 *       jamais une copie locale (audit du 07/10/2026, lot L5).
 */
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <string>

// Source de l'heure courante des fonctions de dates ci-dessous. Le firmware garde
// `time` (horloge SNTP) ; un test la remplace pour fixer « maintenant ».
extern time_t (*tab5_time_source)(time_t*);

struct DayForecastData {
    std::string nom_jour;
    std::string condition;
    float tmin = 0.0f;
    float tmax = 0.0f;
    bool est_repos = false;
    bool est_dimanche = false;
    bool est_passe = false;
    std::string heures_ouverture;
    // Style « Nuages » (ADR-0088), inconnus par défaut : vent (km/h), d'où il vient (degrés), pluie
    // du jour (mm), puis par tranche de 3 h : nuages hauts, moyens, bas (0 à 9) et force de la
    // pluie (0 à 4) ; -1 = inconnu.
    static constexpr int kTranches = 8;
    float vent = NAN, direction = NAN, pluie = NAN;
    int8_t nuages[3][kTranches] = {{-1, -1, -1, -1, -1, -1, -1, -1}, {-1, -1, -1, -1, -1, -1, -1, -1}, {-1, -1, -1, -1, -1, -1, -1, -1}};
    int8_t averses[kTranches] = {-1, -1, -1, -1, -1, -1, -1, -1};
    // Température de chaque heure, de 0 à 61 entre 5 degrés sous `tmin` et 5 au-dessus de `tmax` ;
    // -1 = inconnue. Lue par temperature_heure().
    static constexpr int kEchelle = 61;
    int8_t temperatures[24] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
    float temperature_heure(int h) const {
        if (temperatures[h] < 0 || std::isnan(tmax)) return NAN;
        const float ecart = tmax > tmin ? tmax - tmin : 0.0f;
        return tmin - 5.0f + temperatures[h] * (ecart + 10.0f) / kEchelle;
    }
};

struct HourForecastData {
    std::string heure_texte;
    std::string condition;
    float temp = 0.0f;
    float pluvio = 0.0f;
    // Styles météo (ADR-0088) : NAN = inconnu, jamais dessiné.
    float vent = NAN, rafale = NAN;       // km/h
    float direction = NAN;                // degrés, d'où vient le vent
    float nuages = NAN;                   // couverture totale, %
    float nuages_bas = NAN, nuages_moyens = NAN, nuages_hauts = NAN;  // par étage, %
    float lumiere = NAN;                  // rayonnement solaire, W/m²
};

// Le soleil du jour (style « Ciel dessiné », ADR-0091) : minutes depuis minuit, heure locale.
struct SoleilJour {
    enum class Cycle : uint8_t { INCONNU,
                                 NORMAL,
                                 JOUR,
                                 NUIT };  // JOUR / NUIT : soleil de minuit, nuit polaire
    Cycle cycle = Cycle::INCONNU;
    int lever = 0, coucher = 0;
    float midi = NAN;                     // hauteur du soleil à midi, degrés
};
extern SoleilJour cal_soleil;

extern DayForecastData cal_jours_data[15];
extern HourForecastData cal_heures_data[15];

// Jour local (numéro de jour civil, cf. local_day_number_today) auquel correspond
// cal_jours_data[0], posé par parse_and_update_jours_bulk() au moment du push ;
// -1 tant qu'aucun push n'a été reçu avec l'heure synchronisée. Sans lui, la case 0
// était « aujourd'hui » quel que soit l'âge des données : HA muet depuis minuit, le
// réveil appliquait le planning de la veille (audit du 25/09/2026, §2.2).
extern int32_t cal_jours_anchor_day;

// Embauche "tôt" = heure de début < 9h (même seuil partout : tuiles, popup, bandeau).
// Faux si le début n'est pas une heure « HH:MM » lisible.
bool cal_is_early_shift(const std::string& heures_hhmm_hhmm);

// Couleur `c` (0xRRGGBB) lisible sur les `n` fonds donnés : contraste d'au moins `cible`
// (WCAG) avec chacun. Inchangée si elle l'est déjà, sinon foncée vers le noir ou éclaircie
// vers le blanc, juste ce qu'il faut. kContrasteGros suffit à une icône ou à de gros chiffres.
constexpr float kContrasteTexte = 4.5f;
constexpr float kContrasteGros = 3.2f;  // 3 (WCAG), et la marge de l'arrondi en 16 bits
float couleur_contraste(uint32_t a, uint32_t b);
uint32_t couleur_lisible_sur(uint32_t c, const uint32_t* fonds, int n, float cible = kContrasteTexte);
// Couleur d'une icône posée sur la page d'un thème clair à page foncée. Trois niveaux, sinon
// une plante à arroser ressemble à une plante hors ligne (Saint-Nicolas), un capteur ouvert à
// un capteur fermé (Chalet d'hiver) : une couleur d'état se lit, un appareil éteint ou fermé
// (TEXT_DIM) moins, un appareil hors ligne (INACTIVE) s'efface, comme dans les autres thèmes.
struct Palette;
uint32_t couleur_icone_sur_page(const Palette& p, uint32_t c);
// Petit texte (roboto_22) de couleur `c` posé sur une carte de verre, de la page, d'un popup ou
// dans un popup : foncé ou éclairci juste ce qu'il faut pour les trois, sinon tel quel.
uint32_t couleur_petit_texte(const Palette& p, uint32_t c);
// Palette de l'horloge en mode clair. Avec un fond, celle que le thème a choisie
// (`zones_sombres:`). Sans fond, l'heure est posée sur la page : la même si elle s'y lit
// (kContrasteTexte), sinon celle des deux qui s'y lit le mieux. L'heure blanche d'une horloge
// sombre se perdait sur une page claire (Obsidienne), l'heure foncée sur une page sombre
// (Art Déco).
struct Theme;
struct Palette;
const Palette& palette_horloge(const Theme& t, bool clair, bool fond);

// ─── Dates et heures : les seules copies du projet (audit du 07/10/2026, lot L5) ───
// Avant la synchro SNTP (et sans l'horloge RX8130), l'heure part de 1970 : une heure
// antérieure au 01/01/2020 00:00 UTC n'est pas la vraie. Le seul seuil du projet
// (il y en avait trois : année 2020, 1577836800, 1600000000).
constexpr time_t kHeureValideMin = 1577836800;
bool tab5_heure_valide(time_t t);
// Jours depuis le 01/01/1970 d'une date civile (algorithme days_from_civil de
// H. Hinnant) : arithmétique entière, sans fuseau ni jours de 23 h/25 h.
int32_t jour_civil(int annee, int mois, int jour);
bool annee_bissextile(int annee);
// Jours du mois (1-12) de l'année ; 31 pour un mois hors bornes (le maximum : une boucle
// bornée par lui ne coupe aucun jour réel).
int jours_du_mois(int annee, int mois);
// Minutes depuis minuit d'une heure « HH:MM » (00:00 à 23:59) lue à `s` ; -1 si ce n'en
// est pas une (chiffre manquant, pas de « : », heure ou minute hors bornes, texte court).
int hhmm_minutes(const char* s);
inline int hhmm_minutes(const std::string& s, size_t pos = 0) {
    return pos < s.size() ? hhmm_minutes(s.c_str() + pos) : -1;
}

// Date locale à J+jour_offset (0-14) via l'heure système SNTP, normalisée à midi
// par mktime() : immunisé contre les bascules heure d'été/hiver (une journée de
// 23 h ou 25 h décalerait la date d'un jour près de minuit). Renvoie false si
// l'heure n'est pas encore synchronisée ou si l'offset est hors bornes.
// Partagé avec alarm_clock.cpp (calcul de la prochaine sonnerie) — c'était un
// `static` de tab5_custom.cpp jusqu'au 05/08/2026 : le réveil DOIT utiliser
// exactement la même arithmétique de dates que les tuiles météo, sinon les deux
// divergent d'un jour deux fois par an.
bool local_day_from_offset(int jour_offset, struct tm& out);

// Epoch d'une heure murale locale. `mur` : date et heure valides (année - 1900, mois 0-11) ;
// ses autres champs sont ignorés. Heure sautée au passage à l'heure d'été : une heure plus
// tard ; heure doublée à l'automne : la première.
// [AI-WARNING] Jamais mktime() pour cela : ESPHome donne le fuseau à localtime() seulement,
// pas à la bibliothèque C. Sur la tablette, mktime() calcule en UTC : tous les réveils
// sonnaient une heure trop tard, deux en été (trouvé le 29/12/2026). Il ne sert ici qu'à
// ranger une date (jour, mois, jour de la semaine), jamais à obtenir une heure.
time_t epoch_local(const struct tm& mur);

// Numéro du jour civil local d'aujourd'hui (jours depuis le 01/01/1970 dans le
// calendrier local, pas une division d'epoch : insensible aux jours de 23 h/25 h).
// -1 si l'heure SNTP n'est pas encore synchronisée. Deux valeurs se soustraient
// pour obtenir un écart en jours (cf. cal_jours_anchor_day).
int32_t local_day_number_today();

// Case de cal_jours_data[] qui correspond à J+offset (offset compté depuis AUJOURD'HUI),
// recalée par cal_jours_anchor_day ; -1 si ce jour n'est pas couvert, si aucun lot daté
// n'a été reçu ou si l'heure n'est pas synchronisée. Ne JAMAIS indexer cal_jours_data[]
// par un décalage depuis aujourd'hui sans passer par elle.
int cal_index_for_offset(int offset);

// Jours et mois en toutes lettres, UTF-8, minuscules (en français ils ne
// prennent pas de majuscule hors début de phrase). wday : 0 = dimanche.
// Partagés avec alarm_clock.cpp (« demain, mercredi 6 août ») — une seule table
// pour tout le projet, sinon deux orthographes finissent par diverger.
const char* fr_day_long_utf8(int wday);
const char* fr_month_long_utf8(int mois_1_12);
// « Dim » … « Sam » (wday : 0 = dimanche) et « Janv » … « Déc » (1-12) : la date sous
// l'horloge. "" hors bornes. Glyphes couverts par la police de lbl_date (règle 6).
const char* fr_day_short_utf8(int wday);
const char* clock_month_short_utf8(int month);
// Première lettre en majuscule : « dimanche » → « Dimanche » (début de libellé).
// Seulement une première lettre ASCII : une langue dont un jour ou un mois
// commence par une lettre accentuée doit l'écrire déjà en majuscule dans sa
// traduction.
std::string fr_capitalized(const char* s);
// Tout en majuscules, sur place : les lettres ASCII et les minuscules accentuées du
// Latin-1 en UTF-8 (« é » → « É », « œ » → « Œ » ; « ÿ » et « ß » restent, leur majuscule
// n'a pas la même longueur). Un titre de carte en capitales (« BATTERIE RÉSEAU ·
// OCTOBRE », ADR-0062). nullptr : rien.
void texte_majuscules(char* s);

// Texte venu de Home Assistant → les glyphes des polices de texte (jeu &latin1 de
// tab5-styles.yaml : Latin-1, ponctuation de Windows-1252, İ ō ř et les lettres turques) ;
// un autre caractère s'afficherait en rectangle vide. Une seule table (kHorsLatin1,
// tab5_core.cpp), pour les noms des tuiles (texte_ha_copier) comme pour le popup vocal.
// Point de code UTF-8 suivant (U+FFFD si la séquence est invalide) ; avance `p`.
uint32_t utf8_suivant(const char*& p, const char* fin);
// Copie `src` (UTF-8, `n` octets) dans `dst` (`cap` octets, zéro final compris) : une espace
// Unicode (U+00A0 insécable, que le STT fr-FR de HA Cloud met devant « ? » ; U+202F fine
// insécable, U+2009 fine…) devient une espace, un caractère que les polices n'ont pas
// disparaît, la coupe tombe sur une frontière de caractère. `lignes` : les « \n » restent.
void texte_glyphes_copier(char* dst, size_t cap, const char* src, size_t n, bool lignes = false);
// Vrai si le filtre ne retire aucun caractère de `src` : les polices écrivent tout le texte.
// Une espace Unicode devenue une espace n'est pas une perte ; la longueur ne compte pas.
bool texte_glyphes_entier(const char* src, size_t n);
// La même copie pour un nom : trop long pour `dst`, il finit par « … » (« Chambre d'amis à
// l'… ») au lieu d'être tranché net. `cap` : 5 au moins.
void texte_glyphes_copier_nom(char* dst, size_t cap, const char* src, size_t n);
// Le même filtre sur tout le texte (le résultat n'est jamais plus long que `s`).
std::string texte_glyphes(const std::string& s, bool lignes = false);

// Les mêmes libellés dans la langue de l'écran (tab5_i18n, lot 4 du 27/09/2026) :
// ce sont EUX qu'on affiche. Les fr_* restent la source (clés de traduction dans
// Tab5/lang/*.yaml) et ce que vérifient les tests en français.
const char* day_long_utf8(int wday);
const char* month_long_utf8(int mois_1_12);
const char* day_short_utf8(int wday);
const char* month_short_utf8(int month);

// Nom de jour poussé par HA dans le lot des prévisions (« Auj », « Lun »…), traduit
// au moment de l'affichage : cal_jours_data garde le texte reçu. Un texte inconnu
// passe inchangé : le pointeur rendu est alors celui de `nom`, qui doit vivre
// au moins aussi longtemps que son usage.
const char* ha_day_name(const std::string& nom);

// Titres de jour des pages de prévisions, dans la langue de l'écran : « Lun 16 » et
// « mercredi 5 août » (« 1er » pour le premier du mois) ; en anglais « Mon 16 » et
// « Wednesday, August 5 ». "" si l'heure n'est pas synchronisée.
std::string format_short_day_label(int jour_offset);
std::string format_long_day_label(int jour_offset);
// « Mercredi 05 » : le jour en entier, pour une colonne large (page des jours de la météo).
std::string format_full_day_label(int jour_offset);

// ─── Découpe de texte (audit du 26/09/2026, lot 7.1) ───
// Copie de `s` sans les espaces, tabulations, CR et LF de début et de fin ; ""
// s'il n'y a que cela.
std::string trim_ws(const std::string& s);
// Découpe EN PLACE `s` sur `sep` : chaque séparateur rencontré devient '\0' et
// out[0..n-1] pointent sur les champs (vides compris, contrairement à strtok_r).
// Au plus `max` champs : le séparateur qui suit le dernier est lui aussi coupé,
// le reste de la chaîne est ignoré. Renvoie n (0 si max <= 0).
int split_fields(char* s, char sep, char* out[], int max);

// ─── Nombres reçus de Home Assistant (audit du 30/09/2026, lot A) ───
// Convertir en entier un flottant hors des bornes de `int` (« inf », « 1e30 »…) est un
// comportement indéfini en C++ : UBSan l'a relevé sur la tablette virtuelle pour la
// consigne et les bornes de la clim, la luminosité d'une lampe et l'humidité (sur la
// tablette la conversion sature, sur PC elle donne INT_MIN et LVGL déborde ensuite).
// `v` s'il est fini, NAN sinon : un « inf » reçu est traité comme une valeur inconnue.
float tab5_fini_ou_nan(float v);
// Partie entière de `v` (troncature, comme un cast) bornée à [bas, haut] ; `defaut`
// si `v` n'est pas fini. Toute valeur de HA convertie en entier passe par ici.
int tab5_float_vers_int(float v, int bas, int haut, int defaut);
// Luminosité 0-255 d'une lampe allumée, en % (CPP-3, audit du 07/10/2026) : la seule
// formule de la carte, du popup lumière (arc compris) et de la roue — arrondie (127 → 50),
// bornée à 1..100 : une lampe allumée n'affiche jamais 0 %. Inconnue (NaN, infini) : -1.
int lum_pct(float v);

// ─── Batterie de la tablette : montée ou pas ? (discussion #278) ───
// Décidée par tab5_batterie.h (08/10/2026) : tension lue chargeur COUPÉ. Jusqu'à la
// 3.7.0, une lecture sous 6,0 V dans les 10 dernières minutes, chargeur allumé ; il
// chargeait alors dans le vide, sans batterie, avec un léger souffle.
enum class PresenceBatterie : uint8_t {
    INCONNUE,  // pas encore de lecture chargeur coupé (30 premières secondes)
    ABSENTE,   // chargeur coupé, la tension lue est sous 3,0 V (1,9 V mesurés)
    PRESENTE,  // chargeur coupé, au moins 3,0 V : une batterie, même vide
};

// ─── Console système : lignes « Batterie » et « Charge CPU » (discussion #278, 06/10/2026) ───
// Texte de la ligne « Batterie » : « Non montée » si l'interrupteur « Tab5 Batterie
// montée » est éteint, « Sur USB » sans batterie détectée, « -- » avant la première
// lecture, sinon « 78% · 7.62 V » (niveau puis tension, « -- » pour une valeur
// inconnue) ; sur batterie, la consommation à la place de la tension : « 78% · 3.1 W »
// (`puissance_w` fini, 08/10/2026). Jamais de pourcentage sans batterie détectée : sans
// elle, le 8,39 V du chargeur donnerait 100 %. Pure, testée par tools/test_alarm_clock.cpp.
void batterie_texte_console(char* buf, size_t n, bool montee, PresenceBatterie presence,
                            float niveau, float tension, float puissance_w);

// ─── Réglages en quatre pages (08/10/2026, demande d'Axel) ───
// Page affichée après un geste dans le popup Réglages (`nb` pages) : vers la gauche la
// suivante, vers la droite la précédente, en boucle aux deux bouts comme les prévisions
// (qui bouclent aussi, forecast_page_suivante dans tab5_central.cpp). Page hors de
// 0..nb-1 : la première. Sert aussi aux popups à pages (tab5_pages.cpp), au carrousel des
// clims et, depuis le 18/10/2026, au rouleau des pièces du mode HA (tuiles_swipe_ha).
// Pure, testée par tools/test_alarm_clock.cpp.
int reglages_page_voisine(int page, int nb, bool gauche);

// ─── Nombre de pièces et pages du bas (ADR-0066, lot A, 18/10/2026) ───
// Pures, testées par tools/test_tab5_socle.cpp.
// « pn|N » de tab5_maj_tuiles : N borné à 1 .. kPiecesMax (tab5_geometrie.h) ; vide,
// illisible ou plus de deux chiffres : kPiecesDefaut (le nombre d'avant l'ADR-0066).
int pieces_nombre_lire(const char* s, size_t n);
// Pièce de la page `page` de la météo, et l'inverse. Pages 0 à 4 : la table de l'ADR-0023
// (R0 = page 2, l'accueil ; R1 = 3, R2 = 4, R3 = 1, R4 = 0, l'ordre où un geste les
// atteint depuis l'accueil). Pages 5 et plus : page = pièce (une page par pièce après les
// jours 10-14). Hors bornes : -1.
int piece_de_page(int page);
int page_de_piece(int r);
// Page de la météo après un geste, `pages` pages en tout (kPagesMeteo, plus une par pièce
// au-delà de la cinquième). [AI-WARNING] de forecast_page_suivante (tab5_central.cpp) :
// vers la droite, toujours 2 → 1 → 0 → 2 ; vers la gauche, 2 → 3 → 4 → 5 … → pages − 1 → 2
// (le côté gauche seul a changé, décision d'Axel du 18/10/2026). Page hors de 0 .. pages − 1
// (le nombre de pièces a baissé) : l'accueil.
int meteo_page_suivante(int page, bool gauche, int pages);
// Page la plus proche de `page` (sur 0 .. pages − 1) dont la pièce a des appareils (bit R de
// `occupees`) ; à égalité, la plus proche de l'accueil. -1 s'il n'y en a aucune.
int page_non_vide_proche(int page, int pages, uint32_t occupees);
// Popup Maison (ADR-0037, ADR-0066) : `n` colonnes, `max` au plus par page. Pages =
// ⌈n / max⌉, colonnes par page = ⌈n / pages⌉ (sept pièces : 4 + 3, pas 5 + 2) ; 0 et 0
// sans colonne.
struct PagesRepartition {
    int pages = 0;
    int par_page = 0;
};
PagesRepartition pages_repartir(int n, int max);

// ─── Rouleaux du popup Réveil (09/10/2026, demande d'Axel) ───
// Un rouleau à pas propose bas, bas + pas, … jusqu'à haut (inclus s'il tombe sur le pas).
// Une valeur hors pas venue de Home Assistant (07:03 alors que le rouleau des minutes va
// de 5 en 5) est insérée à sa place, `extra`, pour que le rouleau la montre telle quelle
// au lieu de l'arrondir en silence ; −1 : aucune. Pures, testées par
// tools/test_alarm_clock.cpp.
// `extra` d'une valeur : elle-même si elle est dans [bas, haut] hors du pas, sinon −1.
int rouleau_extra(int bas, int haut, int pas, int valeur);
// Nombre d'options du rouleau (avec `extra` s'il est valable).
int rouleau_nombre(int bas, int haut, int pas, int extra);
// Valeur de l'option `index` (0 = la première), −1 hors bornes.
int rouleau_valeur(int bas, int haut, int pas, int extra, int index);
// Option qui montre `valeur` : `extra` lui-même, sinon le pas le plus proche (valeur
// ramenée dans [bas, haut]).
int rouleau_index(int bas, int haut, int pas, int extra, int valeur);

// Page Batterie des Réglages, ligne « État » : « Mesure en cours » avant la première
// décision (30 premières secondes), « Pas de batterie détectée », « Sur batterie » (la
// tablette tourne sur elle : courant de décharge lu, tab5_economie.h), « En charge »
// (CHG_STAT), sinon « Sur USB » (batterie pleine, ou en pause par la limite de 80 %).
// Texte traduit. Pure, testée par tools/test_alarm_clock.cpp.
const char* batterie_etat_texte(PresenceBatterie presence, bool en_charge, bool sur_batterie);

// Page Batterie : une valeur mesurée, « 78 % », « 7.62 V » ou « 3.1 W » (même écriture que
// la console), ou « -- » si elle est inconnue ou sans batterie détectée (le chargeur seul
// lit 4,2 à 8,4 V : jamais de niveau, de tension ni de consommation sans elle). Pure,
// testée par tools/test_alarm_clock.cpp.
enum class MesureBatterie : uint8_t { NIVEAU, TENSION, CONSOMMATION };
void batterie_valeur_texte(char* buf, size_t n, PresenceBatterie presence, float valeur, MesureBatterie mesure);

// ─── Un appui sur − ou + (tuile − / +, ADR-0033) ───
// Pures, testées par tools/test_tab5_socle.cpp.
// Un pas de plus (sens > 0) ou de moins, sur la grille du pas à partir du minimum
// (37 % → 40 % ou 30 %, pas 10), borné ; arrondi au centième (pas de « 21.499999 »).
float reglage_suivant(float v, float min, float max, float pas, int sens);
// Ventilateur : la vitesse d'après ou d'avant, en % entier ; `pas` = 100 / nombre de vitesses.
// Home Assistant montre l'entier du dessous (33 pour la première sur trois) et choisit une
// vitesse par excès : 33,33 serait celle où il est déjà, 66,66 arrondi à 67 la troisième.
// L'entier rendu ici est celui que Home Assistant montre pour la vitesse voulue. Entre deux
// vitesses, la voisine du côté de l'appui ; 0 = éteint.
float vitesse_suivante(float v, float pas, int sens);

// Mesure d'une tuile ou de la rangée sous l'horloge : « 21.4 °C », « 45 % », « 1250 W », une
// décimale sous 100 si elle compte, jamais « -0 ». Pure, testée par tools/test_tab5_socle.cpp.
void formater_mesure(char* out, size_t n, float v, const char* unite);

// Charge d'un cœur, en % entier (0 à 100), sur une fenêtre de `duree_us` µs, d'après le
// compteur de temps de sa tâche inactive (FreeRTOS, en µs) lu au début et à la fin.
// Compteur de 32 bits qui reboucle en 71 min : seule la différence compte. -1 si la
// durée est nulle. Pure, testée par tools/test_alarm_clock.cpp.
int cpu_charge_pct(uint32_t inactif_avant, uint32_t inactif_apres, uint32_t duree_us);
