// [AI-CONTEXT] Voir tab5_diag_blocage.h. Build d'essai seulement.
// Méthode : celle du gestionnaire de plantage d'ESPHome (esp32/crash_handler.cpp), appliquée à
// toutes les tâches et pas seulement à celle qui tournait : une valeur de la pile est retenue
// si elle tombe dans le code et si l'instruction qui la précède est un appel (JAL/JALR vers ra,
// ou c.jalr). Les deux premiers mots du cadre sauvegardé (mepc, ra) sont écrits tels quels.
// Tout passe par esp_rom_printf : on est dans l'interruption du chien de garde, juste avant
// le panic, la file du logger d'ESPHome ne serait jamais vidée.

#include "tab5_diag_blocage.h"

#include <cstdint>
#include <cstring>

#include "esp_attr.h"
#include "esp_rom_sys.h"
#include "esp_task_wdt.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "freertos/freertos_debug.h"
#include "soc/soc.h"
#include "esphome/core/log.h"
#include "lvgl.h"

extern "C" char _instruction_reserved_start;
extern "C" char _instruction_reserved_end;

namespace {

constexpr UBaseType_t DIAG_MAX_TACHES = 64;
constexpr uint32_t DIAG_MOTS_MAX = 4096;      // 16 Ko de pile lus au plus par tâche
constexpr int DIAG_ADRESSES_BOUCLE = 48;      // loopTask : on veut toute la chaîne
constexpr int DIAG_ADRESSES_AUTRES = 12;      // les autres : le haut de la chaîne suffit

TaskSnapshot_t s_instantanes[DIAG_MAX_TACHES];  // statique : pas d'allocation dans l'ISR

// Dernière zone envoyée à l'écran (x1, y1, x2, y2 compris) : LV_EVENT_FLUSH_START part juste
// avant flush_cb, donc avant la rotation PPA. Un blocage là-dedans donne la zone fautive.
volatile int32_t s_zone[4] = {-1, -1, -1, -1};
volatile uint32_t s_zones_envoyees = 0;

void diag_zone_envoyee(lv_event_t* e) {
    const auto* a = static_cast<const lv_area_t*>(lv_event_get_param(e));
    if (a == nullptr) return;
    s_zone[0] = a->x1;
    s_zone[1] = a->y1;
    s_zone[2] = a->x2;
    s_zone[3] = a->y2;
    s_zones_envoyees = s_zones_envoyees + 1;
}

bool diag_dans_code(uint32_t debut, uint32_t fin) {
    const auto irom_debut = reinterpret_cast<uint32_t>(&_instruction_reserved_start);
    const auto irom_fin = reinterpret_cast<uint32_t>(&_instruction_reserved_end);
    return (debut >= irom_debut && fin <= irom_fin) || (debut >= SOC_IRAM_LOW && fin <= SOC_IRAM_HIGH) ||
           (debut >= SOC_IROM_MASK_LOW && fin <= SOC_IROM_MASK_HIGH);
}

bool diag_adresse_de_retour(uint32_t adr) {
    if (adr < 4 || !diag_dans_code(adr - 4, adr))
        return false;
    uint32_t inst;
    memcpy(&inst, reinterpret_cast<const void*>(adr - 4), sizeof(inst));
    const uint32_t opcode = inst & 0x7f;
    if ((opcode == 0x6f || opcode == 0x67) && (inst & 0xf80) == 0x80)
        return true;
    uint16_t c_inst;
    memcpy(&c_inst, reinterpret_cast<const void*>(adr - 2), sizeof(c_inst));
    return (c_inst & 0xf07f) == 0x9002 && (c_inst & 0x0f80) != 0;
}

void diag_tache(const TaskSnapshot_t& snap) {
    auto* tcb = static_cast<TaskHandle_t>(snap.pxTCB);
    const char* nom = pcTaskGetName(tcb);
    const bool boucle = nom != nullptr && strcmp(nom, "loopTask") == 0;
    auto* haut = reinterpret_cast<uint32_t*>(snap.pxTopOfStack);
    auto* fin = reinterpret_cast<uint32_t*>(snap.pxEndOfStack);
    if (haut == nullptr || fin == nullptr || fin <= haut) {
        esp_rom_printf("DIAG-BLOCAGE %s pile illisible\n", nom ? nom : "?");
        return;
    }
    // Cadre sauvegardé au changement de tâche (RvExcFrame) : mepc puis ra.
    esp_rom_printf("DIAG-BLOCAGE %s cadre mepc=0x%08x ra=0x%08x pile=%u mots\n", nom ? nom : "?",
                   (unsigned) haut[0], (unsigned) haut[1], (unsigned) (fin - haut));
    const int max_adr = boucle ? DIAG_ADRESSES_BOUCLE : DIAG_ADRESSES_AUTRES;
    const uint32_t mots = (uint32_t) (fin - haut) < DIAG_MOTS_MAX ? (uint32_t) (fin - haut) : DIAG_MOTS_MAX;
    int trouvees = 0;
    esp_rom_printf("DIAG-BLOCAGE %s bt:", nom ? nom : "?");
    for (uint32_t i = 2; i < mots && trouvees < max_adr; i++) {
        if (diag_adresse_de_retour(haut[i])) {
            esp_rom_printf(" 0x%08x", (unsigned) haut[i]);
            trouvees++;
        }
    }
    esp_rom_printf("\n");
}

}  // namespace

// Crochet faible d'ESP-IDF (esp_system/task_wdt/task_wdt.c), appelé dans l'ISR du chien de
// garde après la liste des tâches fautives et avant le panic.
extern "C" void esp_task_wdt_isr_user_handler(void) {
    UBaseType_t taille_tcb = 0;
    const UBaseType_t n = uxTaskGetSnapshotAll(s_instantanes, DIAG_MAX_TACHES, &taille_tcb);
    esp_rom_printf("DIAG-BLOCAGE debut, %u taches\n", (unsigned) n);
    esp_rom_printf("DIAG-BLOCAGE derniere zone x=%d..%d y=%d..%d (%d x %d), zones envoyees=%u\n", (int) s_zone[0],
                   (int) s_zone[2], (int) s_zone[1], (int) s_zone[3], (int) (s_zone[2] - s_zone[0] + 1),
                   (int) (s_zone[3] - s_zone[1] + 1), (unsigned) s_zones_envoyees);
    // loopTask d'abord : si la sortie est coupée, c'est elle qu'on veut.
    for (UBaseType_t i = 0; i < n; i++) {
        const char* nom = pcTaskGetName(static_cast<TaskHandle_t>(s_instantanes[i].pxTCB));
        if (nom != nullptr && strcmp(nom, "loopTask") == 0)
            diag_tache(s_instantanes[i]);
    }
    for (UBaseType_t i = 0; i < n; i++) {
        const char* nom = pcTaskGetName(static_cast<TaskHandle_t>(s_instantanes[i].pxTCB));
        if (nom == nullptr || strcmp(nom, "loopTask") != 0)
            diag_tache(s_instantanes[i]);
    }
    esp_rom_printf("DIAG-BLOCAGE fin\n");
}

void tab5_diag_zone_brancher() {
    static bool branche = false;
    lv_display_t* d = lv_display_get_default();
    if (branche || d == nullptr) return;
    lv_display_add_event_cb(d, diag_zone_envoyee, LV_EVENT_FLUSH_START, nullptr);
    branche = true;
    ESP_LOGI("tab5.diag", "Releve de la derniere zone envoyee a l'ecran : actif");
}

void tab5_diag_blocage_tester() {
    ESP_LOGW("tab5.diag", "Test du releve de blocage : la boucle attend un semaphore jamais donne");
    static SemaphoreHandle_t jamais = xSemaphoreCreateBinary();
    xSemaphoreTake(jamais, portMAX_DELAY);
}
