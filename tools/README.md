# Outils du dépôt (`tools/`)

Une ligne par outil, tirée de son en-tête (à lire avant de s'en servir : usage, options, pièges). Tout se lance depuis la racine du dépôt. `python -m pytest` joue déjà les tests et les garde-fous : il n'y a rien à lancer à la main pour vérifier un changement, sauf ce que dit la colonne « Quand ».

## Ce qui réécrit un fichier dès qu'on le lance

Ces outils écrivent dans le dépôt **sans option** : à lancer exprès, puis relire le diff. Leur option `--check` (quand elle existe) ne fait que comparer, et `pytest` la joue.

| Outil | Réécrit | Quand |
|---|---|---|
| `gen_i18n.py` | `Tab5/socle/tab5_i18n_data.h`, depuis `Tab5/lang/*.yaml` | après un nouveau `tr("…")` ou une traduction (`--check` : à jour ?) |
| `gen_themes.py` | `Tab5/socle/tab5_themes_data.h` et les parties générées de `Tab5/socle/tab5_tokens.h`, `Tab5/paquets/tab5-themes.yaml` et `Tab5/ecran/tab5_theme.cpp`, depuis `Tab5/themes/*.yaml` | après un thème ou un rôle de couleur (`--check`) |
| `gen_tuiles_icones.py` | `Tab5/socle/tab5_tuiles_icones.h`, les glyphes de trois polices MDI de `Tab5/paquets/tab5-styles.yaml`, deux tables du blueprint | après `Tab5/tuiles_icones.yaml` (`--check`) |
| `gen_blueprint_emplacements.py` | les parties répétées du blueprint « Tab5 — emplacements » (une par pièce, par ligne) | après un changement de ces parties |
| `police_theme.py` | `Tab5/themes/_polices.yaml` (télécharge et mesure les polices Google Fonts des thèmes) | après une police de thème, avant `gen_themes.py` |
| `cartographie_counts.py --write` | les comptes de lignes de `CARTOGRAPHIE_TAB5.md` | quand `pytest` le demande, ou après une fusion de `main` en conflit sur ces comptes (sans `--write` : vérifie seulement) |
| `changelog_assembler.py` | `CHANGELOG.md` (fragments de `changelog.d/` rangés sous `[Unreleased]` ou `--section X.Y.Z`), puis supprime les fragments | à la release seulement ; `--nouveau Ajouté` crée le fragment de la branche, `--dry-run` montre sans écrire, `--check` valide |
| `prochain_adr.py --write` | le nombre d'ADR du README (EN, FR) et de `CARTOGRAPHIE_TAB5.md` | après un nouvel ADR ou une fusion de `main` qui en ajoute ; sans `--write` : affiche le prochain numéro libre, PR ouvertes comprises |
| `render_ha_config.py` | `HomeAssistant_Config/rendered/` (gitignoré) | copie déployable ; `--check` = garde-fou de fuite, n'écrit rien |
| `make_chess_font.py` | `Tab5/fonts/ChessPieces.ttf` (12 glyphes) | seulement si les pièces d'échecs changent |
| `rendu/maj_references.py` | les PNG de `docs/images/rendu/` (télécharge les captures d'un run) | quand un changement d'écran voulu doit devenir la référence |
| `site/images_notice.py` | les images WebP de la notice (`docs/images/notice/`), depuis les captures d'un run du rendu | après un changement d'écran montré par la notice |

## Garde-fous (joués par `pytest` ou par les hooks pre-commit)

| Outil | Vérifie |
|---|---|
| `check_tab5_code_rules.py` | les règles de code du firmware (`snprintf`, pas de `lv_*` dans le contrat, pas d'entité HA en dur, glyphes MDI, couleurs par la palette…) |
| `check_tab5_modal_chrome.py` | chaque popup utilise le chrome partagé (ADR-0009) |
| `check_tab5_registry.py` | une seule liste des consoles et des fenêtres modales (ADR-0013) |
| `check_marble_rooms.py` | les 6 salles de « Fil d'Or » restent traversables |
| `check_lode_levels.py` | les 10 niveaux de « Coureur d'Or » restent jouables |
| `check_arkanoid_levels.py` | les 8 niveaux d'« Arcanoïde » complets, aucune brique emmurée |
| `check_trivia_questions.py` | la banque de « Trial Poursuite » : ni entrée manquante, ni question vide ou en double |
| `cartographie_counts.py` | les comptes de lignes de `CARTOGRAPHIE_TAB5.md`, à 20 % près |
| `changelog_assembler.py --check` | les fragments de `changelog.d/` : nom, sous-titres permis, puces, assemblage possible (`tests/test_changelog_fragments.py`) |
| `verifier_secrets_config.py` | aucun secret en clair dans un fichier suivi (hook pre-commit) |
| `i18n_keys.py` | relève les clés de `tr()` du firmware ; lu par `tests/test_i18n.py`, lancé seul il liste les clés manquantes de chaque langue |

## Tests des moteurs (sans la tablette)

| Outil | Vérifie |
|---|---|
| `test_go_engine.cpp` | règles du Go contre le vrai `go_engine.cpp` (g++, job `python` de la CI) ; seul test du Go depuis le 08/10/2026 |
| `test_chess_engine.cpp` | le vrai `chess_ai.cpp` contre la suite perft et une recherche courte, sous ASan + UBSan (g++, job `python`) |
| `test_draughts_engine.cpp` | le `Draughts::Engine` de `draughts_engine.cpp` contre les perft 10×10 et 8×8 et les règles, sous ASan + UBSan (g++, job `python`) |
| `test_chess_perft.py` | miroir Python de `test_chess_engine.cpp`, pour un poste sans g++ |
| `test_draughts_engine.py` | miroir Python de `test_draughts_engine.cpp`, pour un poste sans g++ |
| `test_alarm_clock.cpp` | le vrai moteur du réveil, `tab5_core` et `tab5_economie.h`, horloge simulée (g++, job `python` de la CI) |
| `test_tab5_socle.cpp` | le socle commun `tab5_champs` + `tab5_core` (payloads, dates, heures, géométrie, tuiles) (g++, job `python` de la CI) |
| `test_parse.cpp` | la lecture des payloads de HA, `tab5_parse` (prévisions, vigilance, alertes, pluie, calendrier, emplacements, clim) : cas normaux, champs vides, tronqués, extrêmes, « nan »/« inf » (g++ sous ASan + UBSan, job `python` de la CI) |
| `fuzz/fuzz_parse.cpp` | harnais libFuzzer des mêmes parseurs ; graines par `fuzz/graines.py`, témoin `fuzz/temoin.txt` (clang, job `fuzz-parseurs` de `sanitizers.yml`) |

Le test C++ fait foi. Un miroir Python ne prouve le C++ que s'il est tenu à jour à chaque changement du C++ ; `tests/test_moteurs_hote.py` tient ses perft égaux à ceux du test C++ et vérifie que la CI compile et lance chaque `test_*.cpp`.

## Parler à la tablette depuis le PC

| Outil | Rôle |
|---|---|
| `tab5_cle_api.py` | trouve la clé API de la tablette (gardée par Home Assistant depuis la 3.0) sans jamais l'afficher ; utilisé par les deux suivants |
| `tab5_logs.py` | les journaux de la tablette, comme `esphome logs`, avec cette clé |
| `tab5_redonner_cle.py` | redonne cette clé à une tablette réinstallée avec effacement, dans sa fenêtre d'appairage ; reste à recharger son entrée ESPHome dans HA ([dépannage](../docs/troubleshooting.md)) |
| `prouver_flash.py` | preuve d'un flash par l'API : instantané avant (`--avant`), puis contrôles après (`--apres`) : même MAC, version et heure de compilation attendues, un seul redémarrage, aucune entité perdue, aucun réglage changé ; code de sortie non nul si un contrôle échoue |
| `capture_serie.py` | écoute le port série USB sans réinitialiser la puce, repère un plantage et décode la pile avec l'ELF (`--elf`) |
| `improv_serie.py` | règle le Wi-Fi d'une tablette par Improv sur l'USB |
| `migrer_vers_3.py` | passe une tablette 2.x à la 3.0 par le réseau (seul outil qui lit encore un ancien `secrets.yaml`) |
| `mesure_conso.py` | consommation sur batterie, scénario par scénario (écran 100 / 50 / 10 % ou éteint, micro, haut-parleur), par l'API REST de Home Assistant et un jeton longue durée ; écrit un CSV et remet les réglages à la fin ; une lecture par minute |
| `fnb58.py` | lit le testeur USB FNIRSI FNB58 par son port micro-USB « PC » (HID, paquet `hidapi`) : 100 échantillons/s, résumé ou CSV ; décodage testé par `tests/test_fnb58.py` |
| `campagne_mesures.py` | consommation d'un écran alimenté par USB, au FNB58, pendant qu'il est piloté par son API : rétroéclairage, chaque écran, redémarrages ; remet l'état de départ ; `--analyser` résume une campagne (docs/consumption.md, Waveshare 7B) |

## Préparer une release

| Outil | Rôle |
|---|---|
| `gestes_maj.py` | `python tools/gestes_maj.py v3.9.0 v3.9.1 [--en]` : ce que la release demande à l'utilisateur, par façon d'avoir installé (intégration HACS / zip à la main), d'après les fichiers changés entre les deux révisions et l'ordre du contrat (`contrat_api.py`) : chaque geste requis, recommandé, facultatif ou fait par l'intégration, les fichiers HA apportés, les gestes comptés (bloc « À faire » des notes ; lecture seule) ; testé par `tests/test_gestes_maj.py` |

## Lus par les autres outils et les tests

| Fichier | Rôle |
|---|---|
| `tab5_sources.py` | où sont rangées les sources de `Tab5/` ; retrouve un fichier par son nom |
| `voitures_charges.py` | référence en Python de l'analyse des charges des voitures (ADR-0074), à laquelle est comparé le package HA |

## Sous-dossiers

| Dossier | Rôle |
|---|---|
| `ci/` | `pip_reessai.sh` : `pip install` avec réessais, utilisé par tous les workflows |
| `demo/` | mode démo : `demo_pusher.py` pousse des données synthétiques à une tablette sans HA ; `--dry-run` vérifie les payloads contre le contrat sans matériel ; `scenarios.py` (données, module pur) |
| `hote/` | compiler un moteur sur PC : `esphome.h` minimal (journal, `millis()`), pour le moteur d'échecs |
| `installation_ha/` | job « installation dans un HA neuf » : `preparer_config.py` (dossier `config/` d'un HA neuf), `verifier_installation.py` (installation et vérifications), `verifier_integration.py` (intégration HACS, ADR-0035), `verifier_marketplace.py` (première installation par le Marketplace de HA 2026.11, avec la release publiée), `captures_ha.py` (images du guide d'installation) |
| `publication/` | release : `preparer.py` (binaires d'une révision d'écran), `archive_ha.py` (`tab5_home_assistant.zip`), `archive_hacs.py` (`tab5_hacs.zip`), `pages.py` (site GitHub Pages, manifestes de mise à jour), `meme_code.py` (une recompilation a-t-elle le même code qu'une image publiée ?) |
| `rendu/` | rendu hors tablette (ADR-0021) : `capturer.py` (captures des scènes et des écrans), `en_parallele.py` (les mêmes captures en quatre parts côte à côte, en CI), `ecrans.py` (plan des écrans), `comparer.py` (comparaison aux références), `maj_references.py` (voir plus haut), `vers_carte.py` et `bilan_carte.py` (les mêmes écrans joués sur une autre carte, puis comparés au Tab5), `planche_reglables.py` (la tuile − / + de chaque pièce sur une image) |
| `reveil/` | le réveil sonne-t-il ? `essai_reveil.py` fait tourner les vrais scripts et le vrai moteur dans la tablette virtuelle (`tablette.yaml`, mélodie simulée dans `composants/`), avance son horloge, touche l'écran, coupe le courant : sonner à l'heure sans Home Assistant, répéter, arrêter, minuit, redémarrage, durée maximale, son coupé depuis Home Assistant (`DEFAUTS_CONNUS` : défauts du firmware qui attendent leur correction, affichés sans faire échouer) ; tâche `reveil` de `esphome-tab5.yml` |
| `sanitizers/` | tablette virtuelle sous ASan + UBSan : `variante.py` et `pio_drapeaux.py` (compilation), `fuzz_services.py` (fuzz des services), `cibles_ub.py` (cas ciblés, fenêtres ouvertes), `rapports.py` (lecture des rapports ; `CONNUS` : défauts amont justifiés, affichés sans faire échouer), `temoin.cpp` (témoin positif). Et, sans sanitizer, `fuites.py` (fuites de mémoire : les mêmes gestes en boucle, `--temoin` pour prouver la détection) avec `compteur_memoire.c`, qui compte les blocs non rendus |
| `site/` | site de documentation (ADR-0030) : `construire.py` (MkDocs, en/ et fr/), `menu.yml` (seule liste des pages publiées), `images_notice.py` (voir plus haut) |
| `web/` | démo web (ADR-0086) : `preparer_build.py` (sources, options et bibliothèques demandées à ESPHome 2026.12), `construire.py` (tablette virtuelle en WebAssembly avec emscripten, puis `demo.json`), `exporter_demo.py` (la maison de la démo pour le Home Assistant simulé de la page, horloge figée), `essai_navigateur.py` (essai dans Chromium : chargement, actions, horloge, une lampe basculée) ; la page est `web/demo/index.html`, la CI `.github/workflows/demo-web.yml` |
