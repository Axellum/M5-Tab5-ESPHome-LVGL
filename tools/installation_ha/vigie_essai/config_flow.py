# -*- coding: utf-8 -*-
"""Ajout de la fausse intégration Vigie : rien à saisir."""
from __future__ import annotations

from typing import Any

from homeassistant.config_entries import ConfigFlow, ConfigFlowResult


class VigieEssaiConfigFlow(ConfigFlow, domain="vigie"):
    VERSION = 1

    async def async_step_user(self, user_input: dict[str, Any] | None = None) -> ConfigFlowResult:
        return self.async_create_entry(title="Vigie (essai)", data={})
