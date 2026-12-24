#pragma once
// [AI-CONTEXT] Diagnostic temporaire du blocage de loopTask (task watchdog des 22/12/2026,
// ST7121) : build d'essai seulement, branche diag/blocage-boucle, à ne pas fusionner tel quel.
// Quand le chien de garde des tâches se déclenche, le crochet esp_task_wdt_isr_user_handler()
// écrit sur la console série, avant le redémarrage, les adresses de retour trouvées dans la pile
// de chaque tâche (lignes « DIAG-BLOCAGE »), à décoder avec l'ELF du build.

// Bloque la boucle principale sur un sémaphore jamais donné : sert à vérifier le relevé
// (le chien de garde redémarre la tablette au bout de CONFIG_ESP_TASK_WDT_TIMEOUT_S).
void tab5_diag_blocage_tester();

// Note chaque zone envoyée à l'écran, pour que le relevé donne celle du blocage (une seule fois).
void tab5_diag_zone_brancher();
