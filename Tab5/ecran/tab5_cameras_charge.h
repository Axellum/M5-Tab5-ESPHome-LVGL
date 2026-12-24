#pragma once
/**
 * [AI-CONTEXT]
 * @file tab5_cameras_charge.h
 * @role Chargeur d'images du popup Caméras (ADR-0049, « 2026-10-10 : hors de la boucle ») :
 *       télécharge un JPEG et le décode dans une tâche FreeRTOS à part, pendant que la
 *       boucle principale (LVGL, tactile, API) continue. Seul utilisateur :
 *       tab5_cameras.cpp, qui lance une image, sonde l'état et prend l'image prête.
 *         - Téléchargement : esp_http_client d'ESP-IDF, une connexion gardée ouverte d'une
 *           image à l'autre (pas de poignée de main TLS à chaque image), 12 s au plus.
 *         - Décodage : le décodeur JPEG MATÉRIEL de l'ESP32-P4 (esp_driver_jpeg), en
 *           RGB565 petit-boutiste, le format natif de LVGL : aucune conversion après.
 *         - Flux vidéo (ADR-0073, 09/11/2026) : camera_charge_lancer_flux() ouvre un flux MJPEG
 *           de HA et le GARDE ouvert ; chaque appel rend l'image la plus récente reçue (les
 *           plus anciennes, déjà arrivées, sont lues et jetées sans décodage). Lecture sans
 *           attente (délai 0) : esp_http_client_read() remplit sinon son tampon avant de
 *           rendre la main. L'analyse du flux (partie pure) : socle/tab5_flux_mjpeg.h.
 *         - Tampon de sortie (ADR-0057, 10/10/2026) : la tâche décode dans SON tampon ;
 *           camera_charge_prendre() le DONNE à la boucle principale (l'écran garde la
 *           dernière image de chaque caméra), qui le rend par camera_image_rendre() quand
 *           elle n'en veut plus : gardé pour le décodage suivant s'il est libre, sinon libéré.
 * @architecture_constraint Aucun lv_* ici, ni rien d'ESPHome hors du journal : la tâche ne
 *       touche qu'à ses tampons. Partage avec la boucle : un état atomique (LIBRE →
 *       EN_COURS → PRETE / ECHEC → LIBRE). Tant qu'il vaut EN_COURS, la boucle ne lit ni
 *       n'écrit rien du chargeur ; hors EN_COURS, la tâche dort.
 *       HTTPS sans vérifier le certificat : CONFIG_ESP_TLS_SKIP_SERVER_CERT_VERIFY, posé par
 *       le client http_request `assist_http` (verify_ssl: false, tab5-assist.yaml).
 *       Hors tablette (rendu, plateforme host) : un bouchon sans réseau qui rend tout de
 *       suite une mire calculée (une teinte par caméra, à la taille demandée) : les
 *       captures du rendu montrent la mise en page avec des images (ADR-0057).
 * @ai_warning [AI-WARNING] Une image prise appartient à l'écran : LVGL la lit tant qu'un
 *       widget la montre. Ne la rendre (camera_image_rendre) qu'après avoir retiré la source
 *       du widget et vidé le cache d'images de LVGL. Ne pas mettre la pile de la tâche en
 *       PSRAM (une écriture en flash, NVS par exemple, coupe le cache pendant que la tâche
 *       tourne).
 */
#include "tab5_camera_mouvement.h"
#include <cstddef>
#include <cstdint>

// Image décodée, prête à montrer (lv_image_dsc_t de tab5_cameras.cpp).
struct CameraImage {
    uint8_t* pixels = nullptr;   // RGB565 petit-boutiste, alloué par le pilote JPEG (PSRAM)
    size_t octets = 0;           // taille allouée (à rendre avec le tampon)
    uint32_t taille = 0;         // octets écrits par le décodeur
    int largeur = 0;             // pixels utiles
    int hauteur = 0;
    int pas = 0;                 // octets par ligne : largeur arrondie au bloc JPEG (8 ou 16)
};

enum class CameraCharge : uint8_t {
    LIBRE,
    EN_COURS,
    PRETE,
    ECHEC,
};

// Réduction sur le cœur 0, juste après le décodage, quand max_l et max_h > 0 : par le PPA
// matériel de l'ESP32-P4 (facteur au 1/16, camera_local::choisir_reduction), la moyenne de
// zone en entiers (camera_local::reduire_rgb565_moyenne_en_place) en repli ; jamais
// d'agrandissement. L'image rendue est tassée en tête de son tampon (pas = largeur × 2).
enum class CameraReduction : uint8_t {
    CONTENIR,   // une taille qui TIENT dans max_l × max_h, image entière (vue en grand) : la plus
                // grande au 1/16 près par le PPA, la plus grande exacte par le repli
    COUVRIR,    // la plus petite qui COUVRE max_l × max_h (vignette : LVGL la recadre dans sa
                // case) ; le PPA coupe d'abord au centre ce que LVGL aurait caché
};

// Lance le téléchargement et le décodage de `url` (http:// ou https://) dans la tâche.
// Faux si un chargement est déjà en cours ou si la tâche ou le décodeur n'ont pas pu
// être créés (à traiter comme un échec). Si max_l/max_h > 0, réduit l'image RGB565 sur
// le cœur 0 avant de la rendre à LVGL, selon `mode`.
bool camera_charge_lancer(const char* url, int max_l = 0, int max_h = 0,
                          CameraReduction mode = CameraReduction::CONTENIR);
// Vidéo (ADR-0073) : `url` est un flux MJPEG de Home Assistant (camera_flux_url()). Même
// contrat que camera_charge_lancer() — EN_COURS puis PRETE ou ECHEC —, mais la connexion
// reste ouverte d'une image à l'autre : le premier appel (ou une autre caméra) ouvre le
// flux et attend sa première image, les suivants rendent la PLUS RÉCENTE reçue entre-temps
// (les plus anciennes sont lues et jetées, sans décodage : pas de retard qui s'accumule).
// Le jeton de l'URL ne sert qu'à l'ouverture : un flux ouvert continue à son changement.
// ECHEC ferme le flux (flux fini, pas du JPEG, image trop grande, décodage refusé).
// Si max_l/max_h > 0, réduit l'image RGB565 sur le cœur 0, selon `mode`.
bool camera_charge_lancer_flux(const char* url, int max_l = 0, int max_h = 0,
                               CameraReduction mode = CameraReduction::CONTENIR);
// Un flux est-il ouvert (connexion à HA gardée) ?
bool camera_flux_ouvert();
// Décode un JPEG déjà en mémoire (caméra interne MIPI-CSI, zéro réseau) dans la tâche
// de décodage matériel, avec le même contrat LIBRE → EN_COURS → PRETE / ECHEC.
// Si max_l/max_h > 0, réduit l'image RGB565 sur le cœur 0 selon `mode` (pas de
// transformation logicielle LVGL sur le cœur 1). La grille de mouvement est extraite AVANT.
bool camera_charge_decoder_jpeg(const uint8_t* data, size_t n, int max_l = 0, int max_h = 0,
                                CameraReduction mode = CameraReduction::CONTENIR);
// Décode un JPEG en mémoire sur le cœur 0 uniquement pour extraire sa grille 16×9 de
// luminance (détection de mouvement), sans transmettre d'image à LVGL. Ne touche jamais
// à un flux HTTP ouvert.
bool camera_charge_analyser_mouvement(const uint8_t* data, size_t n);
// Récupère la dernière grille 16×9 prête (faux si aucune nouvelle grille depuis la
// dernière lecture).
bool camera_charge_prendre_grille(uint8_t out[camera_local::kGrilleN]);
// Ferme le flux ouvert, et avec lui le travail de HA pour la caméra. Faux pendant EN_COURS
// (rien n'est fait : l'appelant réessaie à la fin du chargement).
bool camera_flux_fermer();
// Lu par la boucle principale (sondage) : EN_COURS tant que la tâche travaille.
CameraCharge camera_charge_etat();
// PRETE : *img décrit l'image décodée, dont le tampon APPARTIENT désormais à l'appelant
// (à rendre par camera_image_rendre) ; l'état repasse à LIBRE. Faux si rien n'était prêt.
bool camera_charge_prendre(CameraImage* img);
// ECHEC ou PRETE (image non prise) → LIBRE.
void camera_charge_acquitter();
// Rend le tampon d'une image prise (aucun widget ne doit plus le montrer, [AI-WARNING]) :
// gardé pour le décodage suivant si le chargeur n'en a pas et ne travaille pas, sinon
// libéré. garder = false : toujours libéré (place rendue à la PSRAM, vues_borner()).
// *img est vidé. Sans effet sur une image vide.
void camera_image_rendre(CameraImage* img, bool garder = true);
// Rend la mémoire du chargeur : son tampon de sortie, le JPEG, la connexion (les images
// prises restent à l'écran, qui les rend). Sans effet pendant EN_COURS (renvoie faux).
bool camera_charge_liberer();
// PSRAM libre (octets) : l'écran borne les images gardées (ADR-0057). Hors tablette : SIZE_MAX.
size_t camera_psram_libre();
