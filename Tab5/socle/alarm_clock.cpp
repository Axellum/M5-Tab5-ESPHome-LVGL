/**
 * [AI-CONTEXT]
 * @file alarm_clock.cpp
 * @role Implémentation du moteur de réveil + annonce des rendez-vous — logique
 *       PURE (ni ESPHome ni LVGL), compilée aussi par tools/test_alarm_clock.cpp
 *       (g++ en CI). Le rendu LVGL est dans alarm_render.cpp (lot 8b, 25/09/2026).
 *       Contrat et justifications d'architecture : voir alarm_clock.h.
 *       [AI-WARNING] L'heure peut reculer ou sauter (SNTP, horloge matérielle) : une date
 *       gardée ici peut être dans le futur. Voir « Horloge corrigée » dans alarm_clock.h.
 */
#include "alarm_clock.h"
#include "tab5_i18n.h"
#include "tab5_core.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

AlarmCfg g_alarm_cfg;

// ═══════════════════════════════════════════════════════════════════════════
// Helpers de bas niveau
// ═══════════════════════════════════════════════════════════════════════════

static int clamp_i(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// "HH:MM-HH:MM" -> minutes depuis minuit du DÉBUT, -1 si illisible.
// Le champ vient de `cal_jours_data[].heures_ouverture`, rempli par
// parse_and_update_jours_bulk() depuis l'automation HA (section 5). Il est vide
// quand la journée est du repos, mais AUSSI quand le service commence la veille
// (le gabarit HA ne remplit les heures que si `target_date in ev_start`) — d'où
// le -1 distinct de « pas de travail », que l'appelant traite différemment.
static int parse_shift_start(const std::string& h) { return hhmm_minutes(h, 0); }

// "HH:MM-HH:MM" -> minutes depuis minuit de la FIN (la « fermeture »), -1 sinon.
static int parse_shift_end(const std::string& h) {
  if (h.size() < 11 || h[5] != '-') return -1;
  return hhmm_minutes(h, 6);
}

// Hier compris (offset -1), que local_day_from_offset() refuse : passé minuit, le réveil à
// rattraper est celui de la veille. `t` est à midi : un jour de moins ne change pas de date
// à une bascule d'heure.
static bool jour_du_reveil(int offset, struct tm& t) {
    if (offset >= 0) return local_day_from_offset(offset, t);
    if (!local_day_from_offset(0, t)) return false;
    t.tm_mday += offset;
    t.tm_isdst = -1;
    return mktime(&t) != static_cast<time_t>(-1);
}

// Case du calendrier de ce jour, -1 si elle n'est pas reçue : celle d'hier précède aujourd'hui.
static int case_du_reveil(int offset) {
    if (offset >= 0) return cal_index_for_offset(offset);
    const int aujourd_hui = cal_index_for_offset(0);
    return aujourd_hui > 0 ? aujourd_hui - 1 : -1;
}

// Epoch local d'une heure murale précise à J+offset. On construit le tm complet
// puis epoch_local() (jamais mktime(), qui ignore le fuseau sur la tablette) : surtout PAS
// « minuit + n×60 », qui décale d'une heure les deux nuits de bascule heure d'été/hiver. Un réveil se règle sur l'heure de
// l'horloge murale, pas sur une durée depuis minuit.
static time_t epoch_at(int day_offset, int minute_of_day) {
  struct tm t;
  if (!jour_du_reveil(day_offset, t)) return 0;
  t.tm_hour = minute_of_day / 60;
  t.tm_min = minute_of_day % 60;
  t.tm_sec = 0;
  return epoch_local(t);
}

// bit 0 = lundi … bit 6 = dimanche (tm_wday : 0 = dimanche).
static bool day_selected(uint8_t mask, int tm_wday) {
  const int bit = (tm_wday + 6) % 7;
  return (mask >> bit) & 1;
}

// cal_index_for_offset() : tab5_core.cpp (partagée avec le planning de la carte centrale).

// Prêt = calendrier reçu ET couvrant aujourd'hui.
bool alarm_calendar_ready() {
  return !cal_jours_data[0].nom_jour.empty() && cal_index_for_offset(0) >= 0;
}

// ═══════════════════════════════════════════════════════════════════════════
// Cache de la prochaine sonnerie
// ═══════════════════════════════════════════════════════════════════════════
// Le tick d'1 s ne doit pas balayer 8 jours à chaque passage. On calcule une
// fois, on garde, et on ne recalcule que si (a) un réglage ou le calendrier a
// bougé, ou (b) plus d'une minute s'est écoulée — ce second filet rattrape tout
// seul une resynchro SNTP ou une bascule d'heure sans qu'aucun appelant n'ait à
// y penser.
static bool s_dirty = true;
static time_t s_cached_at = 0;
static time_t s_next_ts = 0;
static int s_next_offset = -1;
static int s_next_min = -1;

// Plancher de recherche : aucune sonnerie ne peut être programmée à ou avant
// cette date. C'est ce qui empêche un réveil arrêté à 05:16 de re-sonner
// immédiatement, et ce qui est sauvegardé en NVS pour couvrir un redémarrage.
static time_t s_skip_before = 0;
// Plancher dans le futur : l'horloge était fausse quand il a été posé, ou elle l'est
// maintenant. Ignoré tant qu'on ne sait pas laquelle croire (verifier_plancher()).
static bool s_plancher_suspect = false;
static time_t s_suspect_depuis = 0;  // début du doute, ou dernier saut de l'horloge depuis

// Dernière fois que la tablette a vraiment sonné, à l'heure qu'elle croyait (0 depuis le
// démarrage). Le plancher ne le dit pas : éteindre le réveil le pose aussi.
static time_t s_derniere_sonnerie = 0;

static time_t s_snooze_until = 0;
static int s_snooze_count = 0;
static time_t s_snooze_duree = 0;  // secondes demandées par le dernier « Répéter »

// Heure prévue de la sonnerie planifiée en cours, 0 si aucune (alarm_reprise()).
static time_t s_sonnerie_ts = 0;
// s_snooze_until vient d'alarm_restaurer_reprise(), pas d'un appui sur « Répéter ».
static bool s_reprise_restauree = false;
static bool s_restauration_faite = false;

// Horodatage du dernier passage d'alarm_due(). Sert à distinguer le temps qui
// s'est écoulé PENDANT que l'appareil tournait (rien à rattraper : le tick d'1 s
// a déjà vu chaque seconde) du temps écoulé SANS tick — appareil éteint, boucle
// bloquée, sonnerie en cours. Seul le second justifie de rattraper une sonnerie
// dont l'heure vient de passer. 0 = premier passage depuis le démarrage.
static time_t s_last_tick = 0;

void alarm_invalidate() { s_dirty = true; }

uint32_t alarm_skip_floor() { return static_cast<uint32_t>(s_skip_before); }
void alarm_set_skip_floor(uint32_t v) {
  s_skip_before = static_cast<time_t>(v);
  s_plancher_suspect = false;
  s_dirty = true;
}

// Heure de sonnerie retenue pour le jour J+offset, en minutes depuis minuit.
// -1 = ce jour-là, le réveil ne sonne pas.
static int ring_minute_for_day(int offset, const struct tm& day) {
  const AlarmCfg& c = g_alarm_cfg;
  // idx = la case de cal_jours_data[] qui correspond à ce jour-là (cf.
  // cal_index_for_offset) : jamais `offset` directement.
  const int idx = case_du_reveil(offset);
  const bool cal_ok = alarm_calendar_ready() && idx >= 0;
  // Sans données calendrier (boot, HA jamais connecté, ou données trop vieilles
  // pour couvrir ce jour), les deux modes calendrier retombent sur l'heure fixe :
  // rater une embauche coûte plus cher qu'une sonnerie en trop, et l'utilisateur
  // peut toujours arrêter.
  const bool travaille = cal_ok && !cal_jours_data[idx].est_repos;
  // int, PAS bool : c'est une heure en minutes depuis minuit (ou -1). Déclarée
  // `bool` par erreur, elle valait 1 dès que fixed_min était non nul, et tous
  // les modes à heure fixe sonnaient à 00:01 — attrapé par -Wint-in-bool-context
  // à la compilation du 05/08/2026, jamais par un test fonctionnel.
  const int fixe_si_coche = day_selected(c.days_mask, day.tm_wday) ? c.fixed_min : -1;

  if (c.mode == AlarmMode::FIXE || !cal_ok) return fixe_si_coche;

  if (!travaille) {
    // Jour de repos : soit silence, soit l'heure fixe — et dans ce cas le
    // sélecteur de jours s'applique (c'est bien un réveil « à heure fixe »).
    return (c.rest_mode == AlarmRepos::FIXE) ? fixe_si_coche : -1;
  }

  // ── Jour travaillé : c'est le calendrier qui commande, pas le sélecteur de
  // jours. Décocher le samedi ne doit pas faire rater une embauche du samedi.
  if (c.mode == AlarmMode::TRAVAIL) return c.fixed_min;

  // ── Mode EMBAUCHE : ouverture − délai, borné.
  const int start = parse_shift_start(cal_jours_data[idx].heures_ouverture);
  if (start < 0) return c.fixed_min;  // travail confirmé mais horaire inconnu

  int m = clamp_i(start - c.lead_min, c.earliest_min, c.latest_min);

  // ── « Fermeture » de la veille : repos minimum. C'est l'autre moitié de
  // l'horaire du calendrier — après une fermeture à 21:00, un repos de 9 h
  // interdit de sonner avant 06:00. Bornée par `latest_min` : le repos ne peut
  // pas faire arriver en retard.
  // idx >= 1 et non offset >= 1 : avec des données d'hier, la veille d'aujourd'hui
  // est connue (case 0) — elle ne l'était pas avant le recalage.
  if (c.rest_hours > 0 && idx >= 1) {
    const int fin_veille = parse_shift_end(cal_jours_data[idx - 1].heures_ouverture);
    if (fin_veille >= 0 && !cal_jours_data[idx - 1].est_repos) {
      // La veille finit à `fin_veille` minutes après SON minuit, donc
      // fin_veille - 1440 minutes après le minuit du jour visé.
      const int plancher = fin_veille - 1440 + c.rest_hours * 60;
      if (plancher > m) m = clamp_i(plancher, c.earliest_min, c.latest_min);
    }
  }
  return m;
}

// Un plancher se pose toujours à l'heure courante ou avant : plus d'ALARM_REPRISE_S dans
// le futur, il vient d'une horloge fausse.
static bool plancher_futur(time_t now) { return s_skip_before > now + ALARM_REPRISE_S; }

// Jusqu'où les réveils passés ont été examinés : le dernier tick, sauf si l'horloge vient
// d'être corrigée. Dans le futur, il cacherait le réveil de ce matin ; vieux de plusieurs
// heures, il ferait sonner à 14:00 celui de 07:00. Et si la tablette a sonné il y a moins
// d'ALARM_REPRISE_S, avec un jour de retard par exemple, rien n'est à rattraper.
static time_t dernier_examen(time_t now) {
    if (s_last_tick > now) return now - 1;
    if (now - s_last_tick <= ALARM_REPRISE_S) return s_last_tick;
    const time_t depuis = s_last_tick - s_derniere_sonnerie;  // négatif si l'horloge a un peu reculé
    const bool vient_de_sonner = !s_plancher_suspect && depuis > -ALARM_REPRISE_S && depuis < ALARM_REPRISE_S;
    return vient_de_sonner ? now - 1 : now - ALARM_REPRISE_S;
}

time_t alarm_next_ring(time_t now) {
  if (now <= 0) return 0;
  // `now >= s_cached_at` : une horloge en avance de trois jours puis corrigée rendait l'âge
  // négatif, donc « récent », et gardait trois jours la sonnerie de la fausse date.
  if (!s_dirty && now >= s_cached_at && (now - s_cached_at) < 60 && s_cached_at != 0) return s_next_ts;

  s_dirty = false;
  s_cached_at = now;
  s_next_ts = 0;
  s_next_offset = -1;
  s_next_min = -1;
  if (!g_alarm_cfg.enabled) return 0;

  // Plancher de recherche. Deux bornes, on garde la plus tardive :
  //   - `s_skip_before` : la sonnerie déjà consommée ou explicitement arrêtée ;
  //   - le dernier tick : tout ce qui est ANTÉRIEUR a déjà été examiné seconde
  //     par seconde, il n'y a rien à rattraper. C'est ce qui évite qu'un réglage
  //     posé une minute dans le passé (« il est 07:00:30, je règle 07:00 ») ne
  //     déclenche la sonnerie sur-le-champ.
  // Au tout premier passage après un démarrage, `s_last_tick` vaut 0 : là, et
  // seulement là, on ouvre la fenêtre de grâce — un redémarrage ou une OTA à
  // 06:44 ne doit pas avaler le réveil de 06:45.
  // Si l'horloge vient d'être corrigée : voir dernier_examen().
  const time_t not_before = (s_last_tick > 0) ? dernier_examen(now) : (now - ALARM_GRACE_S);
  const time_t plancher = (s_plancher_suspect || plancher_futur(now)) ? 0 : s_skip_before;
  const time_t floor_ts = (not_before > plancher) ? not_before : plancher;

  // 8 jours : couvre toutes les combinaisons jour-de-semaine + une semaine de
  // congés complète en mode calendrier avec repos silencieux. Dès hier : minuit passé, le
  // réveil de 23:50 se rattrape comme un autre (28/12/2026). Le plancher, jamais plus vieux
  // qu'ALARM_REPRISE_S, écarte celui d'hier en temps normal.
  for (int offset = -1; offset <= 8; offset++) {
      struct tm day;
      if (!jour_du_reveil(offset, day)) return 0;  // SNTP pas encore prêt
      const int m = ring_minute_for_day(offset, day);
      if (m < 0) continue;
      const time_t ts = epoch_at(offset, m);
      if (ts == 0 || ts <= floor_ts) continue;
      s_next_ts = ts;
      s_next_offset = offset;
      s_next_min = m;
      return ts;
  }
  return 0;
}

// Corps réel : `s_last_tick` porte encore la valeur du passage PRÉCÉDENT, dont
// alarm_next_ring() se sert comme plancher. C'est pour ça que la mise à jour est
// faite par l'enveloppe ci-dessous, à la sortie, et pas ici — l'écrire au début
// mettrait le plancher à `now` et une sonnerie tombant exactement sur `now` ne
// serait jamais retenue (`ts <= floor_ts`).
// Une heure rendue par la mémoire permanente ne vaut que pour un réveil allumé et récent.
static void oublier_reprise_perimee(time_t now) {
    const time_t ecart = now > s_snooze_until ? now - s_snooze_until : s_snooze_until - now;
    if (!s_reprise_restauree || (g_alarm_cfg.enabled && ecart <= ALARM_REPRISE_S)) return;
    s_snooze_until = 0;
    s_snooze_count = 0;
    s_reprise_restauree = false;
}

// L'horloge vient de reculer de plus d'ALARM_REPRISE_S sous le plancher (ou la flash en a
// rendu un aussi loin) : la sonnerie qu'il marque comme faite a sonné à une fausse heure,
// la vraie doit sonner. Un recul plus petit le garde : le réveil a sonné un peu trop tôt,
// il ne sonne pas une seconde fois.
// Le doute se lève de deux façons :
//   - l'horloge saute par-dessus le plancher : c'est elle qui retardait, la sonnerie est
//     faite, rien d'antérieur à `now` ne repart ;
//   - le temps s'écoule normalement jusqu'au plancher, ou pendant ALARM_REPRISE_S (une
//     sonnerie faite serait alors trop vieille pour être rattrapée) : le plancher était
//     faux, on l'abandonne, en flash aussi. Le dernier tick suffit alors à ne rien répéter,
//     tant que l'horloge ne saute plus.
static void verifier_plancher(time_t now) {
    if (!s_plancher_suspect) {
        const bool recul = s_last_tick - now > ALARM_REPRISE_S && s_skip_before > now;
        if (!recul && !plancher_futur(now)) return;
        s_plancher_suspect = true;
        s_suspect_depuis = now;
    } else {
        const bool saut = now - s_last_tick > 60 || s_last_tick - now > 60;
        if (saut) s_suspect_depuis = now;
        if (now < s_skip_before && now - s_suspect_depuis < ALARM_REPRISE_S) return;
        s_plancher_suspect = false;
        // Jamais 0 : tab5_alarm_memoire (tab5-alarm.yaml) relirait le mauvais plancher en flash.
        s_skip_before = saut ? now - 1 : now - ALARM_REPRISE_S;
    }
    s_dirty = true;
}

// Répétition plus loin que la durée demandée : l'horloge a reculé. Sans ce recalage, elle
// attendrait la fausse date et bloquerait tous les réveils d'ici là.
static void recaler_repetition(time_t now) {
    if (s_snooze_until == 0 || s_reprise_restauree) return;
    if (s_snooze_until - now > s_snooze_duree) s_snooze_until = now + s_snooze_duree;
}

static bool alarm_due_(time_t now) {
  // Désactiver le réveil doit tout couper, y compris une répétition en cours :
  // c'est `alarm_dismiss()` (appelé par la bascule d'activation) qui s'en
  // charge, pas ce test. Ici, un snooze armé passe donc bien avant le reste.
  oublier_reprise_perimee(now);
  verifier_plancher(now);
  recaler_repetition(now);
  if (s_snooze_until > 0) {
    if (now < s_snooze_until) return false;
    s_sonnerie_ts = s_snooze_until;
    s_derniere_sonnerie = now;
    s_snooze_until = 0;
    s_reprise_restauree = false;
    return true;
  }

  if (!g_alarm_cfg.enabled) return false;
  const time_t next = alarm_next_ring(now);
  if (next == 0 || now < next) return false;

  s_skip_before = next;  // cette sonnerie-ci est consommée
  s_plancher_suspect = false;
  s_sonnerie_ts = next;
  s_derniere_sonnerie = now;
  s_snooze_count = 0;
  alarm_invalidate();
  return true;
}

bool alarm_due(time_t now) {
  if (now <= 0) return false;
  const bool ring = alarm_due_(now);
  // Avancé à CHAQUE passage, y compris ceux qui ne sonnent pas : c'est la trace
  // « cette seconde-là a bien été examinée ». alarm_due() n'étant pas appelé
  // pendant qu'une sonnerie retentit, `s_last_tick` peut avoir plusieurs minutes
  // de retard en sortie de sonnerie — sans conséquence, `s_skip_before` est
  // alors plus récent et l'emporte comme plancher.
  s_last_tick = now;
  return ring;
}

void alarm_snooze(time_t now, int minutes) {
  if (minutes < 1) minutes = 1;
  s_snooze_count++;
  s_snooze_duree = static_cast<time_t>(minutes) * 60;
  s_snooze_until = now + s_snooze_duree;
  s_reprise_restauree = false;
}

uint32_t alarm_reprise() { return static_cast<uint32_t>(s_snooze_until > 0 ? s_snooze_until : s_sonnerie_ts); }

void alarm_restaurer_reprise(uint32_t heure) {
    if (s_restauration_faite) return;
    s_restauration_faite = true;
    if (heure == 0) return;
    s_snooze_until = static_cast<time_t>(heure);
    // Une répétition au moins : ni le briefing ni le titre d'une première sonnerie.
    s_snooze_count = 1;
    s_reprise_restauree = true;
}

void alarm_sonnerie_finie() { s_sonnerie_ts = 0; }

int alarm_snooze_count() { return s_snooze_count; }

void alarm_dismiss(time_t now) {
    // Arrêtée pendant qu'elle sonne ou entre deux répétitions : le délai part de l'arrêt.
    if (s_sonnerie_ts != 0 || s_snooze_until != 0) s_derniere_sonnerie = now;
    s_snooze_until = 0;
    s_snooze_count = 0;
    s_sonnerie_ts = 0;
    s_reprise_restauree = false;
    if (now > s_skip_before) s_skip_before = now;
    alarm_invalidate();
}

void alarm_reset_state() {
  s_dirty = true;
  s_cached_at = 0;
  s_next_ts = 0;
  s_next_offset = -1;
  s_next_min = -1;
  s_skip_before = 0;
  s_plancher_suspect = false;
  s_suspect_depuis = 0;
  s_derniere_sonnerie = 0;
  s_snooze_until = 0;
  s_snooze_count = 0;
  s_snooze_duree = 0;
  s_sonnerie_ts = 0;
  s_reprise_restauree = false;
  s_restauration_faite = false;
  s_last_tick = 0;
}

// ═══════════════════════════════════════════════════════════════════════════
// Libellés
// ═══════════════════════════════════════════════════════════════════════════

void alarm_hhmm(int minute_of_day, char* out, size_t n) {
  // Borné à une journée : -O2 sait alors que chaque champ tient sur deux chiffres
  // (sinon -Wformat-truncation). Les appelants passent toujours une heure valide.
  const unsigned m = static_cast<unsigned>(minute_of_day) % 1440u;
  snprintf(out, n, "%02u:%02u", m / 60u, m % 60u);
}

std::string alarm_next_label(time_t now) {
  // Une répétition en cours PASSE DEVANT le prochain réveil calculé : c'est elle
  // qui va sonner. Annoncer « Demain 05:15 » pendant qu'une répétition court
  // dans 6 minutes serait le seul moment où cet écran mentirait.
  if (s_snooze_until > now) {
    struct tm t;
    if (localtime_r(&s_snooze_until, &t) != nullptr) {
      const int reste = static_cast<int>((s_snooze_until - now + 59) / 60);
      char buf[96];
      snprintf(buf, sizeof(buf), tr("R\xC3\xA9p\xC3\xA9tition %02d:%02d (%d min)"), t.tm_hour, t.tm_min, reste);
      return std::string(buf);
    }
  }
  if (!g_alarm_cfg.enabled) return tr("D\xC3\xA9sactiv\xC3\xA9");
  if (alarm_next_ring(now) == 0) return tr("Aucune sonnerie pr\xC3\xA9vue");

  char h[8];
  alarm_hhmm(s_next_min, h, sizeof(h));

  if (s_next_offset == 0) {
    return tr_fill("Aujourd'hui {heure}", {{"heure", h}});
  }
  if (s_next_offset == 1) {
    return tr_fill("Demain {heure}", {{"heure", h}});
  }
  struct tm day;
  if (!local_day_from_offset(s_next_offset, day)) return std::string(h);
  // Majuscule initiale sur le jour : c'est un début de libellé.
  return fr_capitalized(day_long_utf8(day.tm_wday)) + " " + h;
}

std::string alarm_next_detail(time_t now) {
  if (s_snooze_until > now) {
    char buf[128];
    snprintf(buf, sizeof(buf),
             tr("R\xC3\xA9p\xC3\xA9tition n\xC2\xB0%d \xC2\xB7 « Arr\xC3\xAAter » pour reprendre le cycle normal"),
             s_snooze_count);
    return std::string(buf);
  }
  if (!g_alarm_cfg.enabled) return tr("Touchez \xC2\xAB R\xC3\xA9veil \xC3\xA9teint \xC2\xBB pour l'activer");
  if (alarm_next_ring(now) == 0) return tr("Aucun jour retenu dans les 8 prochains");

  // « jeudi 1er octobre » : même libellé que les titres de jours (tab5_core.cpp),
  // qui connaît le seul ordinal du français. Vide si le jour est hors bornes.
  const std::string date = format_long_day_label(s_next_offset);
  if (date.empty()) return "";

  if (!alarm_calendar_ready()) {
    return date + " \xC2\xB7 " + tr("en attente du calendrier");
  }
  // Jour non couvert (données trop vieilles pour aller jusque-là) : la sonnerie a
  // été calculée sur l'heure fixe, comme sans calendrier.
  const int idx = cal_index_for_offset(s_next_offset);
  if (idx < 0) {
    return date + " \xC2\xB7 " + tr("en attente du calendrier");
  }
  if (cal_jours_data[idx].est_repos) {
    return date + " \xC2\xB7 " + tr("repos");
  }
  const std::string& h = cal_jours_data[idx].heures_ouverture;
  if (h.size() >= 11) {
    // « Travail 06:45 – 15:30 » : tiret demi-cadratin UTF-8, comme le popup
    // calendrier (cal_render_day_detail).
    return date + " \xC2\xB7 " + tr("Travail") + " " + h.substr(0, 5) + " \xE2\x80\x93 " + h.substr(6, 5);
  }
  return date + " \xC2\xB7 " + tr("Travail (horaire inconnu)");
}

// ═══════════════════════════════════════════════════════════════════════════
// Préréglages de jours
// ═══════════════════════════════════════════════════════════════════════════
namespace {
// Masque de chaque préréglage, dans l'ordre des options du select « Réveil : jours »
// (tab5-alarm.yaml) : Every day, Monday-Friday, Monday-Saturday, Weekend, Custom. Le
// select est lu et publié par son INDEX (24/10/2026, ADR-0070 : ses options sont le
// texte de HA, en anglais ; les noms français de cette table sont partis avec).
// -1 = « Custom » (« Personnalisé ») : sélectionner cette entrée ne change rien. Elle
// DOIT rester la dernière : alarm_days_preset_index() s'en sert comme valeur de repli
// quand aucun masque ne correspond.
struct DaysPreset {
    int mask;
};
const DaysPreset kPresets[ALARM_DAYS_PRESET_COUNT] = {{0x7F}, {0x1F}, {0x3F}, {0x60}, {-1}};
}  // namespace

int alarm_days_preset_mask(int idx) {
  return kPresets[clamp_i(idx, 0, ALARM_DAYS_PRESET_COUNT - 1)].mask;
}
int alarm_days_preset_index(uint8_t mask) {
  for (int i = 0; i < ALARM_DAYS_PRESET_COUNT; i++) {
    if (kPresets[i].mask >= 0 && static_cast<uint8_t>(kPresets[i].mask) == mask) return i;
  }
  return ALARM_DAYS_PRESET_COUNT - 1;  // « Personnalisé »
}

// ═══════════════════════════════════════════════════════════════════════════
// Mélodies RTTTL
// ═══════════════════════════════════════════════════════════════════════════
// Format : nom:d=durée par défaut,o=octave par défaut,b=tempo:notes.
// Éditer une ligne suffit — aucune police, aucun octet de flash, aucun réglage
// HA ne dépend de leur contenu (seul le NOMBRE d'entrées est repris par le
// select exposé à HA, cf. ALARM_MELODY_COUNT).
// Une ligne par option du select « Réveil : sonnerie », dans son ordre : Gentle (Douce),
// Classic (Classique), Insistent (Insistante), Chime (Carillon). Le select est lu par son
// INDEX (g_alarm_cfg.melody) : ses options sont le texte de HA (anglais depuis le
// 24/10/2026, ADR-0070) ; le nom en tête de partition ne sert qu'au format RTTTL.
namespace {
// Pas de durée écrite ici : le cycle de sonnerie s'arrête sur `rtttl.is_playing`, pas sur
// une estimation (le champ `ms` et alarm_melody_ms(), jamais lus, sont retirés
// le 25/09/2026, audit lot 8a).
struct Melody {
    const char* score;
};
const Melody kMelodies[ALARM_MELODY_COUNT] = {
    {"Douce:d=8,o=6,b=92:c,e,g,c7,p,g,e,c,2p"},
    {"Reveil:d=16,o=6,b=140:c7,c7,p,c7,c7,4p,c7,c7,p,c7,c7,4p"},
    {"Urgence:d=32,o=7,b=180:c,c,c,c,8p,c,c,c,c,8p,c,c,c,c,4p"},
    {"Carillon:d=4,o=5,b=90:e,c,d,1g4,2p,g4,d,e,1c"},
};
}  // namespace

const char* alarm_melody_rtttl(int idx) {
  return kMelodies[clamp_i(idx, 0, ALARM_MELODY_COUNT - 1)].score;
}

namespace {
constexpr uint32_t SILENCE_AVANT_MS = 250;
constexpr uint32_t SILENCE_APRES_MS = 700;

struct Durees {
    uint32_t ronde = 0;  // durée d'une ronde, comme rtttl.cpp : 4 temps
    uint32_t notes = 0;  // fin de la dernière note
    uint32_t total = 0;  // silences de fin compris
};

Durees durees_melodie(const char* s) {
    Durees r;
    uint32_t d = 4, b = 63;  // défauts du format RTTTL
    const char* p = strchr(s, ':');
    const char* notes = p ? strchr(p + 1, ':') : nullptr;
    if (!notes) return r;
    for (; p < notes; p++) {
        if (p[1] == 'd' && p[2] == '=') d = strtoul(p + 3, nullptr, 10);
        if (p[1] == 'b' && p[2] == '=') b = strtoul(p + 3, nullptr, 10);
    }
    if (d == 0 || b == 0) return r;
    r.ronde = 60000UL * 4 / b;
    for (p = notes + 1; *p;) {
        char* fin = nullptr;
        const uint32_t n = strtoul(p, &fin, 10);
        const bool silence = *fin == 'p';
        uint32_t ms = r.ronde / (n ? n : d);
        for (p = fin; *p && *p != ','; p++)
            if (*p == '.') ms += ms / 2;
        if (*p == ',') p++;
        r.total += ms;
        if (!silence) r.notes = r.total;
    }
    return r;
}

// Le plus court silence RTTTL (1p à 32p) qui dure au moins `ms`.
uint32_t silence_rtttl(uint32_t ronde, uint32_t ms) {
    uint32_t n = 32;
    while (n > 1 && ronde / n < ms) n /= 2;
    return n;
}
}  // namespace

std::string alarm_melody_passage(int idx) {
    std::string air = alarm_melody_rtttl(idx);
    const Durees t = durees_melodie(air.c_str());
    if (t.ronde == 0) return air;
    char silence[16];
    if (t.total - t.notes < SILENCE_APRES_MS) {
        snprintf(silence, sizeof silence, ",%up", static_cast<unsigned>(silence_rtttl(t.ronde, SILENCE_APRES_MS - (t.total - t.notes))));
        air += silence;
    }
    snprintf(silence, sizeof silence, "%up,", static_cast<unsigned>(silence_rtttl(t.ronde, SILENCE_AVANT_MS)));
    air.insert(air.rfind(':') + 1, silence);
    return air;
}

uint32_t alarm_melody_passage_notes_ms(int idx) {
    const Durees t = durees_melodie(alarm_melody_rtttl(idx));
    return t.ronde == 0 ? 0 : t.ronde / silence_rtttl(t.ronde, SILENCE_AVANT_MS) + t.notes;
}

// Crescendo : 60 % du volume cible au premier cycle, puis +10 points par cycle
// jusqu'au plein volume au 5e (35 % et 6e jusqu'au 29/12/2026 : trop doux à l'oreille). Le plancher n'est pas 0 : un réveil qu'on
// n'entend pas les 20 premières secondes ne réveille personne.
float alarm_ring_gain(float base, int cycle, bool crescendo) {
  if (base < 0.0f) base = 0.0f;
  if (base > 1.0f) base = 1.0f;
  if (!crescendo) return base;
  constexpr float FLOOR = 0.60f;
  constexpr float STEP = 0.10f;
  float f = FLOOR + STEP * static_cast<float>(cycle < 0 ? 0 : cycle);
  if (f > 1.0f) f = 1.0f;
  return base * f;
}

float alarm_voice_gain(float base, float course_db, float maxi) {
    // La mélodie est un sinus pleine échelle, une voix de synthèse est bien plus faible au même
    // volume : -3,2 contre -19,3 LUFS (voix de Home Assistant Cloud, mesurée le 30/12/2026 ;
    // Piper : -15,8).
    constexpr float VOIX_SOUS_LA_MELODIE_DB = 16.0f;
    if (!(base > 0.0f)) return 0.0f;
    const float v = base + VOIX_SOUS_LA_MELODIE_DB / course_db;
    return v < maxi ? v : maxi;
}

// ═══════════════════════════════════════════════════════════════════════════
// Rendez-vous
// ═══════════════════════════════════════════════════════════════════════════
namespace {
struct Rdv {
  time_t start = 0;
  uint32_t empreinte = 0;
  std::string titre;
};
Rdv s_rdv[ALARM_RDV_MAX];
int s_rdv_n = 0;

// Empreintes des derniers rendez-vous annoncés, la plus récente en tête, 0 = place libre.
// Autant de places que de rendez-vous : aucun n'est oublié tant que la liste ne change pas.
uint32_t s_rdv_annonces[ALARM_RDV_MAX] = {};
bool s_rdv_restaures = false;
time_t s_rdv_derniere = 0;  // heure de la dernière annonce

// FNV-1a de « epoch|titre », sans les zéros de tête. Jamais 0, qui veut dire « place libre ».
uint32_t rdv_empreinte(const std::string& entree) {
    uint32_t h = 2166136261u;
    for (size_t i = entree.find_first_not_of('0'); i < entree.size(); i++) {
        h = (h ^ static_cast<uint8_t>(entree[i])) * 16777619u;
    }
    return h == 0 ? 1 : h;
}

bool rdv_annonce(const Rdv& r) {
    for (const uint32_t e : s_rdv_annonces) {
        if (e == r.empreinte) return true;
    }
    return false;
}

bool rdv_dans_la_liste(uint32_t empreinte) {
    for (int i = 0; i < s_rdv_n; i++) {
        if (s_rdv[i].empreinte == empreinte) return true;
    }
    return false;
}

// [AI-WARNING] La place reprise est celle d'un rendez-vous sorti de la liste, pas la plus
// ancienne : huit annoncés puis un renommé, oublier le plus ancien le faisait annoncer de
// nouveau, ce qui en faisait oublier un autre, et ainsi de suite jusqu'au huitième.
void rdv_marquer_annonce(const Rdv& r) {
    int place = ALARM_RDV_MAX - 1;
    while (place > 0 && rdv_dans_la_liste(s_rdv_annonces[place])) place--;
    for (int i = place; i > 0; i--) s_rdv_annonces[i] = s_rdv_annonces[i - 1];
    s_rdv_annonces[0] = r.empreinte;
}

void rdv_vider_liste() {
    for (Rdv& r : s_rdv) r = Rdv{};
    s_rdv_n = 0;
}
}  // namespace

void rdv_clear() {
    rdv_vider_liste();
    for (uint32_t& e : s_rdv_annonces) e = 0;
    s_rdv_restaures = false;
    s_rdv_derniere = 0;
}

void rdv_restaurer_annonces(const uint32_t (&flash)[ALARM_RDV_MAX]) {
    if (s_rdv_restaures) return;
    s_rdv_restaures = true;
    for (int i = 0; i < ALARM_RDV_MAX; i++) s_rdv_annonces[i] = flash[i];
}

bool rdv_copier_annonces(uint32_t (&flash)[ALARM_RDV_MAX]) {
    bool change = false;
    for (int i = 0; i < ALARM_RDV_MAX; i++) {
        change = change || flash[i] != s_rdv_annonces[i];
        flash[i] = s_rdv_annonces[i];
    }
    return change;
}

void rdv_store(const std::string& payload) {
    rdv_vider_liste();  // pas les annonces faites : HA repousse la même liste toutes les 5 minutes
    size_t pos = 0;
    while (pos < payload.size() && s_rdv_n < ALARM_RDV_MAX) {
        const size_t rec_end = payload.find('~', pos);
        const std::string rec = payload.substr(pos, rec_end == std::string::npos ? std::string::npos : rec_end - pos);
        pos = (rec_end == std::string::npos) ? payload.size() : rec_end + 1;
        if (rec.empty()) continue;

        const size_t bar = rec.find('|');
        if (bar == std::string::npos) continue;
        const time_t ts = static_cast<time_t>(strtoll(rec.substr(0, bar).c_str(), nullptr, 10));
        if (ts <= 0) continue;

        Rdv& r = s_rdv[s_rdv_n];
        r.start = ts;
        r.titre = rec.substr(bar + 1);
        r.empreinte = rdv_empreinte(rec);
        s_rdv_n++;
    }
}

// « 14:30 » depuis un epoch, en heure locale.
static bool rdv_hhmm(time_t ts, char* out, size_t n) {
  struct tm t;
  if (localtime_r(&ts, &t) == nullptr) return false;
  snprintf(out, n, "%02d:%02d", t.tm_hour, t.tm_min);
  return true;
}

bool rdv_due(time_t now, int lead_min, std::string& out_screen, std::string& out_speech) {
  if (now <= 0 || lead_min < 0) return false;
  const time_t lead = static_cast<time_t>(lead_min) * 60;
  // Dans les deux sens : l'horloge recule parfois d'une seconde (SNTP). Un grand recul, lui,
  // ne fait pas attendre la fausse heure.
  const time_t depuis = now - s_rdv_derniere;
  if (s_rdv_derniere > 0 && depuis > -RDV_ECART_S && depuis < RDV_ECART_S) return false;

  for (int i = 0; i < s_rdv_n; i++) {
      const Rdv& r = s_rdv[i];
      if (r.start <= 0 || now < r.start - lead) continue;
      // Rendez-vous déjà commencé depuis plus d'une minute quand on le découvre
      // (poussée tardive, appareil rallumé) : rien à annoncer. Il n'est pas marqué lu :
      // si l'horloge était en avance, il s'annoncera à la bonne heure une fois corrigée.
      if (now > r.start + 60 || rdv_annonce(r)) continue;
      rdv_marquer_annonce(r);
      s_rdv_derniere = now;

      char h[8];
      if (!rdv_hhmm(r.start, h, sizeof(h))) return false;
      const int reste = static_cast<int>((r.start - now + 59) / 60);  // minutes, arrondi au-dessus

      char scr[192];
      if (reste > 0) {
          snprintf(scr, sizeof(scr), tr("%s \xC2\xB7 %s (dans %d min)"), h, r.titre.c_str(), reste);
      } else {
          snprintf(scr, sizeof(scr), tr("%s \xC2\xB7 %s (maintenant)"), h, r.titre.c_str());
      }
    out_screen = scr;

    // Version parlée : « 14 h 30 » plutôt que « 14:30 » (les moteurs TTS
    // français lisent mal le deux-points), et une phrase complète ponctuée pour
    // que la prosodie ne parte pas en liste.
    char spk[224];
    const int hhmm = hhmm_minutes(h);  // écrit par rdv_hhmm : toujours lisible
    const int hh = hhmm < 0 ? 0 : hhmm / 60;
    const int mm = hhmm < 0 ? 0 : hhmm % 60;
    char heure_parlee[24];
    if (mm == 0) {
      snprintf(heure_parlee, sizeof(heure_parlee), tr("%d heures"), hh);
    } else {
      snprintf(heure_parlee, sizeof(heure_parlee), tr("%d heures %d"), hh, mm);
    }
    if (reste > 0) {
      // Deux phrases plutôt qu'un « s » ajouté : le pluriel n'est pas un « s » dans
      // toutes les langues (Minute → Minuten, minuut → minuten).
      snprintf(spk, sizeof(spk),
               reste > 1 ? tr("Rappel : %s, \xC3\xA0 %s, dans %d minutes.")
                         : tr("Rappel : %s, \xC3\xA0 %s, dans %d minute."),
               r.titre.c_str(), heure_parlee, reste);
    } else {
      snprintf(spk, sizeof(spk), tr("Rappel : %s, c'est maintenant."), r.titre.c_str());
    }
    out_speech = spk;
    return true;
  }
  return false;
}

std::string rdv_next_label(time_t now) {
  const Rdv* best = nullptr;
  for (int i = 0; i < s_rdv_n; i++) {
    if (s_rdv[i].start <= now) continue;
    if (best == nullptr || s_rdv[i].start < best->start) best = &s_rdv[i];
  }
  if (best == nullptr) return "";
  char h[8];
  if (!rdv_hhmm(best->start, h, sizeof(h))) return "";
  return std::string(h) + " \xC2\xB7 " + best->titre;
}
