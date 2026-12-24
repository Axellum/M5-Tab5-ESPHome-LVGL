# -*- coding: utf-8 -*-
"""Fausse intégration Vigie du job « Installation dans un HA neuf », qui tombe en panne à la
demande.

[AI-CONTEXT]
@role Refaire dans un vrai Home Assistant ce que fait la vraie intégration (dépôt vigie-api,
      custom_components/vigie, async_config_entry_first_refresh) quand Vigie ne répond pas au
      démarrage : ConfigEntryNotReady, HA réessaie plus tard et ne charge aucune entité.
      preparer_config.py la copie dans custom_components/vigie ; rien n'est chargé tant que
      verifier_installation.py (verifier_source_pas_chargee) n'ajoute pas l'entrée.
@contraintes Essai seulement : ni l'archive de la release ni l'intégration HACS ne la prennent.
"""
from __future__ import annotations

from pathlib import Path

from homeassistant.config_entries import ConfigEntry
from homeassistant.const import Platform
from homeassistant.core import HomeAssistant
from homeassistant.exceptions import ConfigEntryNotReady

# Présent dans config/ : Vigie ne répond pas (verifier_installation.py, PANNE_VIGIE).
PANNE = "ci_vigie_en_panne"


async def async_setup_entry(hass: HomeAssistant, entry: ConfigEntry) -> bool:
    if await hass.async_add_executor_job(Path(hass.config.path(PANNE)).exists):
        raise ConfigEntryNotReady("Vigie ne répond pas (essai)")
    await hass.config_entries.async_forward_entry_setups(entry, [Platform.SENSOR])
    return True


async def async_unload_entry(hass: HomeAssistant, entry: ConfigEntry) -> bool:
    return await hass.config_entries.async_unload_platforms(entry, [Platform.SENSOR])
