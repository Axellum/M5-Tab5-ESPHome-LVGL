/**
 * [AI-CONTEXT]
 * @file tab5_camera_interne.h
 * @role Interrupteur général « Caméra » de la caméra intégrée du Tab5 (26/12/2026) :
 *       coupée, aucune image ne sort, ni vers l'écran, ni vers Home Assistant, ni
 *       pour la détection de mouvement. Inclus par tab5-camera-interne.yaml seul (aucun octet
 *       dans un firmware sans la caméra).
 * @architecture_constraint Le composant `mipi_csi` d'ESPHome 2026.12.2 n'a pas d'arrêt : son
 *       flux démarre dans setup() et sa tâche de capture tourne sans fin. Deux arrêts, donc :
 *         - coupée depuis le démarrage (le défaut) : demarrer() met le composant hors boucle
 *           AVANT son setup() (Component::call() ne fait rien à l'état LOOP_DONE). Ni horloge,
 *           ni flux, ni tampon ; le capteur reste en reset (output tab5_camera_reset, qui tire
 *           sa broche à l'état bas au démarrage). Le premier allumage joue setup() ;
 *         - coupée en marche : VIDIOC_STREAMOFF par une seconde ouverture du même périphérique
 *           (esp_video rend le même objet) : capteur en veille, récepteur CSI et ISP arrêtés.
 *           Restent jusqu'au redémarrage : l'horloge de 24 MHz, la mémoire des tampons et la
 *           tâche de capture, endormie. L'alimentation du capteur n'est pas coupée : ne pas
 *           écrire « éteinte » dans une notice.
 *       Hors boucle, le composant ne sert plus aucune demande d'image : verrou logiciel, même
 *       si STREAMOFF échouait.
 * @ai_warning [AI-WARNING] Relire mipi_csi.cpp à chaque montée d'ESPHome : ce fichier dépend
 *       de l'ordre setup() / boucle et du nombre de tampons (`frame_buffer_count`).
 */
#pragma once

#include "esphome/components/mipi_csi/mipi_csi.h"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/ioctl.h>

#include <esp_video_device.h>
#include <linux/videodev2.h>

namespace camera_interne {

constexpr uint32_t kTampons = 2;   // frame_buffer_count de tab5-camera-interne.yaml

inline esphome::mipi_csi::MipiCsiCamera* s_cam = nullptr;   // nul : avant demarrer()
inline bool s_montee = false;   // setup() joué, ou à jouer par ESPHome au démarrage
inline bool s_flux = false;     // le flux tourne (ou va démarrer dans setup())
inline bool s_refus = false;    // le dernier allumage a raté
inline bool s_arret_refuse = false;   // STREAMOFF refusé : état du capteur inconnu
inline int s_fd = -1;           // seconde ouverture du périphérique, gardée

// Arrête ou relance le flux du capteur. Faux si le pilote refuse.
inline bool flux(bool marche) {
    if (s_fd < 0) s_fd = open(ESP_VIDEO_MIPI_CSI_DEVICE_NAME, O_RDWR);
    if (s_fd < 0) {
        ESP_LOGE("tab5.camera", "ouverture du capteur refusée : %s", strerror(errno));
        return false;
    }
    int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (marche) {
        // STREAMOFF a vidé les files : chaque tampon est rendu au pilote. EINVAL = déjà rendu
        // par la tâche de capture, qui en tenait un pendant l'arrêt.
        for (uint32_t i = 0; i < kTampons; i++) {
            v4l2_buffer tampon{};
            tampon.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            tampon.memory = V4L2_MEMORY_MMAP;
            tampon.index = i;
            if (ioctl(s_fd, VIDIOC_QBUF, &tampon) != 0 && errno != EINVAL)
                ESP_LOGW("tab5.camera", "tampon %u non rendu : %s", static_cast<unsigned>(i), strerror(errno));
        }
    }
    if (ioctl(s_fd, marche ? VIDIOC_STREAMON : VIDIOC_STREAMOFF, &type) != 0) {
        ESP_LOGE("tab5.camera", "%s du flux refusé : %s", marche ? "démarrage" : "arrêt", strerror(errno));
        return false;
    }
    return true;
}

// Au démarrage, interrupteurs restaurés et setup() de la caméra pas encore joué.
inline void demarrer(esphome::mipi_csi::MipiCsiCamera* cam, bool active) {
    s_cam = cam;
    s_montee = s_flux = active;
    if (!active) cam->disable_loop();
}

// L'interrupteur a changé. Sans effet pendant le démarrage (l'état restauré) ou sans changement.
inline void appliquer(bool active) {
    if (s_cam == nullptr) return;
    if (active) s_refus = false;
    if (active && s_cam->is_failed()) {
        s_refus = true;
        return;
    }
    if (active == s_flux) {
        // Après un arrêt refusé, le flux est peut-être mort : panne dite, et l'interrupteur
        // qui revient sur « coupée » retente l'arrêt.
        if (active && s_arret_refuse) s_refus = true;
        else if (active) s_cam->enable_loop();
        return;
    }
    if (!active) {
        // disable_loop() effacerait l'état « en échec » du composant : rien à arrêter ici.
        if (s_cam->is_failed()) {
            s_flux = false;
            return;
        }
        // Un arrêt refusé : plus aucune image servie, tout de suite. Sinon arret_fini().
        s_arret_refuse = !flux(false);
        if (!s_arret_refuse) {
            s_flux = false;
            ESP_LOGI("tab5.camera", "caméra coupée, capteur en veille");
        } else {
            s_cam->disable_loop();
            ESP_LOGW("tab5.camera", "caméra coupée, mais le capteur tourne encore : redémarrer la tablette");
        }
        return;
    }
    if (!s_montee) {
        s_montee = true;
        s_cam->setup();
        s_flux = !s_cam->is_failed();
    } else {
        s_flux = flux(true);
    }
    s_refus = !s_flux;
    if (s_flux) {
        s_cam->enable_loop();
        ESP_LOGI("tab5.camera", "caméra en marche");
    }
}

// Une demi-seconde après la coupure : l'image prise juste avant est partie, la boucle s'arrête.
inline void arret_fini(bool active) {
    if (s_cam != nullptr && !active && !s_cam->is_failed()) s_cam->disable_loop();
}

// Vrai si la caméra n'a pas pu démarrer : l'interrupteur doit revenir sur « coupée ».
inline bool en_panne() { return s_cam != nullptr && (s_refus || s_cam->is_failed()); }

}  // namespace camera_interne
