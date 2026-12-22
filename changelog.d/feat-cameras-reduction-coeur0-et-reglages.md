### Ajouté

- **Caméra interne du Tab5 (optionnelle, `-s tab5_camera_interne oui`)** : paquet optionnel `Tab5/paquets/tab5-camera-interne.yaml` (`tab5_camera_interne: non` par défaut, absent des binaires précompilés) exposant la caméra frontale `SC2356` via le pilote officiel `mipi_csi` / `SC202CS` (`YUV422`, `5 fps`, `idle_framerate: 0 fps`), l'aperçu local dans le popup Caméras, la détection de mouvement 16×9 avec réveil d'écran et 6 entités Home Assistant reprises automatiquement dans la vue Réglages du tableau de bord Tab5 ([notice Caméras](docs/notice/cameras.md)).

### Modifié

- **Caméras externes (vidéo MJPEG et images fixes) : réduction RGB565 sur le cœur 0** : la réduction en place déjà utilisée pour la caméra interne (`Tab5/ecran/tab5_cameras_charge.cpp`) s'applique désormais aussi aux flux MJPEG et images fixes externes de Home Assistant plus grands que leur cadre d'affichage (vue en grand ou vignette de mosaïque), soulageant LVGL sur le cœur 1 (discussion #278).
