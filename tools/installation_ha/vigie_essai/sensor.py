# -*- coding: utf-8 -*-
"""Le capteur « niveau maximal » de la vraie intégration (options et attributs de
VigieMaxLevelSensor), figé sur un vent orange."""
from __future__ import annotations

from homeassistant.components.sensor import SensorDeviceClass, SensorEntity
from homeassistant.config_entries import ConfigEntry
from homeassistant.core import HomeAssistant
from homeassistant.helpers.entity_platform import AddConfigEntryEntitiesCallback


async def async_setup_entry(hass: HomeAssistant, entry: ConfigEntry,
                            async_add_entities: AddConfigEntryEntitiesCallback) -> None:
    async_add_entities([NiveauMaximal(entry)])


class NiveauMaximal(SensorEntity):
    _attr_name = "Vigie essai niveau maximal"
    _attr_device_class = SensorDeviceClass.ENUM
    _attr_options = ["none", "yellow", "orange", "red"]
    _attr_native_value = "orange"
    _attr_should_poll = False
    _attr_extra_state_attributes = {
        "by_phenomenon": {"wind": "orange"},
        "by_family": {"wind": "orange"},
        "sources": [{"source": "meteofrance", "country": "FR", "status": "ok"}],
    }

    def __init__(self, entry: ConfigEntry) -> None:
        self._attr_unique_id = f"{entry.entry_id}_niveau_maximal"
