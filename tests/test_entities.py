"""Entities on the fake bridge: media players, numbers, switch, buttons, sensors."""

from __future__ import annotations

import asyncio
from collections.abc import Callable
from typing import Any
from unittest.mock import AsyncMock, patch

from homeassistant.components.media_player import (
    ATTR_INPUT_SOURCE,
    ATTR_INPUT_SOURCE_LIST,
    ATTR_MEDIA_VOLUME_LEVEL,
    ATTR_MEDIA_VOLUME_MUTED,
    MediaPlayerEntityFeature,
)
from homeassistant.const import ATTR_ENTITY_ID, STATE_OFF, STATE_ON, STATE_UNAVAILABLE
from homeassistant.core import HomeAssistant
from homeassistant.exceptions import HomeAssistantError, ServiceValidationError
from homeassistant.helpers import entity_registry as er
import pytest

from custom_components.rnet_bridge.const import CONF_SOURCES, DOMAIN

from .conftest import BRIDGE_ID, FakeBridge, default_options, make_entry


async def _wait_for(predicate: Callable[[], bool], within: float = 3.0) -> None:
    """Poll HA state set by pushes (no event to wait on)."""
    async with asyncio.timeout(within):
        while not predicate():  # noqa: ASYNC110
            await asyncio.sleep(0.02)


def _entity_id(hass: HomeAssistant, platform: str, unique_suffix: str) -> str:
    entity_id = er.async_get(hass).async_get_entity_id(
        platform, DOMAIN, f"{BRIDGE_ID}_{unique_suffix}"
    )
    assert entity_id is not None, f"no {platform} for {unique_suffix}"
    return entity_id


def _state(hass: HomeAssistant, entity_id: str) -> Any:
    state = hass.states.get(entity_id)
    assert state is not None, entity_id
    return state


async def _setup(
    hass: HomeAssistant, bridge: FakeBridge, options: dict[str, Any] | None = None
) -> Any:
    entry = make_entry(bridge.port, options)
    entry.add_to_hass(hass)
    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()
    return entry


async def test_entities_created(hass: HomeAssistant, fake_bridge: FakeBridge) -> None:
    """Six zones' entities plus the controller's; hidden ones are disabled."""
    await _setup(hass, fake_bridge)
    registry = er.async_get(hass)
    for zone in range(1, 7):
        assert _entity_id(hass, "media_player", f"zone{zone}")
        for key in ("bass", "treble", "balance", "turn_on_volume"):
            assert _entity_id(hass, "number", f"zone{zone}_{key}")
        assert _entity_id(hass, "switch", f"zone{zone}_loudness")

    media = _state(hass, _entity_id(hass, "media_player", "zone1"))
    assert media.attributes["friendly_name"] == "Zone 1"  # named after the device
    bass = _state(hass, _entity_id(hass, "number", "zone1_bass"))
    assert bass.attributes["friendly_name"] == "Zone 1 Bass"

    all_on = registry.async_get(_entity_id(hass, "button", "all_on"))
    assert all_on is not None
    assert all_on.disabled_by is er.RegistryEntryDisabler.INTEGRATION
    for key in ("checksum_errors", "timeouts", "duplicate_replies"):
        sensor = registry.async_get(_entity_id(hass, "sensor", key))
        assert sensor is not None
        assert sensor.disabled_by is er.RegistryEntryDisabler.INTEGRATION
    assert (
        _state(hass, _entity_id(hass, "binary_sensor", "rnet_link")).state == STATE_ON
    )
    assert (
        _state(hass, _entity_id(hass, "button", "all_off")).state != STATE_UNAVAILABLE
    )


async def test_entity_presentation(
    hass: HomeAssistant, fake_bridge: FakeBridge
) -> None:
    """Device classes, supported features, ranges and entity categories."""
    await _setup(hass, fake_bridge)
    media = _state(hass, _entity_id(hass, "media_player", "zone1")).attributes
    assert media["device_class"] == "speaker"
    assert media["supported_features"] == (
        MediaPlayerEntityFeature.TURN_ON
        | MediaPlayerEntityFeature.TURN_OFF
        | MediaPlayerEntityFeature.VOLUME_SET
        | MediaPlayerEntityFeature.VOLUME_STEP
        | MediaPlayerEntityFeature.VOLUME_MUTE
        | MediaPlayerEntityFeature.SELECT_SOURCE
    )

    ranges = {
        "bass": (-10, 10, 1),
        "treble": (-10, 10, 1),
        "balance": (-10, 10, 1),
        "turn_on_volume": (0, 100, 2),
    }
    for key, expected in ranges.items():
        attrs = _state(hass, _entity_id(hass, "number", f"zone1_{key}")).attributes
        assert (attrs["min"], attrs["max"], attrs["step"]) == expected
        assert attrs["mode"] == "slider"

    link = _state(hass, _entity_id(hass, "binary_sensor", "rnet_link")).attributes
    assert link["device_class"] == "connectivity"

    categories = {
        ("number", "zone1_bass"): "config",
        ("number", "zone1_treble"): "config",
        ("number", "zone1_balance"): "config",
        ("number", "zone1_turn_on_volume"): "config",
        ("switch", "zone1_loudness"): "config",
        ("binary_sensor", "rnet_link"): "diagnostic",
        ("sensor", "checksum_errors"): "diagnostic",
        ("sensor", "timeouts"): "diagnostic",
        ("sensor", "duplicate_replies"): "diagnostic",
        ("media_player", "zone1"): None,
    }
    registry = er.async_get(hass)
    for (platform, suffix), category in categories.items():
        entry = registry.async_get(_entity_id(hass, platform, suffix))
        assert entry is not None
        assert entry.entity_category == category, suffix


async def test_state_waits_for_the_bridge(
    hass: HomeAssistant, fake_bridge: FakeBridge
) -> None:
    """An accepted command changes nothing until the bridge pushes the state."""
    await _setup(hass, fake_bridge)
    media = _entity_id(hass, "media_player", "zone1")
    bass = _entity_id(hass, "number", "zone1_bass")
    loudness = _entity_id(hass, "switch", "zone1_loudness")
    with patch.object(fake_bridge, "_confirm"):  # accept commands, push nothing
        for domain, service, data in (
            ("media_player", "turn_on", {ATTR_ENTITY_ID: media}),
            ("number", "set_value", {ATTR_ENTITY_ID: bass, "value": 5}),
            ("switch", "turn_on", {ATTR_ENTITY_ID: loudness}),
        ):
            await hass.services.async_call(domain, service, data, blocking=True)
        await hass.async_block_till_done()
    assert fake_bridge.zones[1].bass == 5  # the commands did arrive
    assert _state(hass, media).state == STATE_OFF
    assert float(_state(hass, bass).state) == 0
    assert _state(hass, loudness).state == STATE_OFF

    await fake_bridge.set_zone(1)  # the confirming push
    await _wait_for(lambda: _state(hass, media).state == STATE_ON)
    assert float(_state(hass, bass).state) == 5
    assert _state(hass, loudness).state == STATE_ON


async def test_media_player_state(hass: HomeAssistant, fake_bridge: FakeBridge) -> None:
    """Power, volume (raw/50), mute, and the source only while on."""
    await _setup(hass, fake_bridge)
    entity_id = _entity_id(hass, "media_player", "zone1")
    assert _state(hass, entity_id).state == STATE_OFF
    assert _state(hass, entity_id).attributes.get(ATTR_INPUT_SOURCE) is None

    await fake_bridge.set_zone(1, power=True, volume=35, source=2)
    await _wait_for(lambda: _state(hass, entity_id).state == STATE_ON)
    attrs = _state(hass, entity_id).attributes
    assert attrs[ATTR_MEDIA_VOLUME_LEVEL] == pytest.approx(0.7)
    assert attrs[ATTR_INPUT_SOURCE] == "Source 2"
    assert attrs[ATTR_INPUT_SOURCE_LIST] == [f"Source {n}" for n in range(1, 7)]
    assert attrs[ATTR_MEDIA_VOLUME_MUTED] is False


async def test_media_player_services(
    hass: HomeAssistant, fake_bridge: FakeBridge
) -> None:
    """Every media player service reaches the bridge and the push updates state."""
    await _setup(hass, fake_bridge)
    entity_id = _entity_id(hass, "media_player", "zone2")
    target = {ATTR_ENTITY_ID: entity_id}

    await hass.services.async_call("media_player", "turn_on", target, blocking=True)
    await _wait_for(lambda: _state(hass, entity_id).state == STATE_ON)

    await hass.services.async_call(
        "media_player",
        "volume_set",
        {**target, ATTR_MEDIA_VOLUME_LEVEL: 0.5},
        blocking=True,
    )
    await _wait_for(lambda: fake_bridge.zones[2].volume == 25)
    await _wait_for(
        lambda: _state(hass, entity_id).attributes[ATTR_MEDIA_VOLUME_LEVEL] == 0.5
    )

    await hass.services.async_call("media_player", "volume_up", target, blocking=True)
    await _wait_for(lambda: fake_bridge.zones[2].volume == 26)
    await hass.services.async_call("media_player", "volume_down", target, blocking=True)
    await _wait_for(lambda: fake_bridge.zones[2].volume == 25)

    await hass.services.async_call(
        "media_player",
        "volume_mute",
        {**target, ATTR_MEDIA_VOLUME_MUTED: True},
        blocking=True,
    )
    await _wait_for(lambda: _state(hass, entity_id).attributes[ATTR_MEDIA_VOLUME_MUTED])
    await hass.services.async_call(
        "media_player",
        "volume_mute",
        {**target, ATTR_MEDIA_VOLUME_MUTED: False},
        blocking=True,
    )
    await _wait_for(lambda: fake_bridge.zones[2].volume == 25)

    await hass.services.async_call(
        "media_player",
        "select_source",
        {**target, ATTR_INPUT_SOURCE: "Source 3"},
        blocking=True,
    )
    await _wait_for(
        lambda: _state(hass, entity_id).attributes.get(ATTR_INPUT_SOURCE) == "Source 3"
    )

    await hass.services.async_call("media_player", "turn_off", target, blocking=True)
    await _wait_for(lambda: _state(hass, entity_id).state == STATE_OFF)
    commands = [c["cmd"] for c in fake_bridge.commands]
    assert commands == [
        "set_power",
        "set_volume",
        "volume_up",
        "volume_down",
        "set_mute",
        "set_mute",
        "set_source",
        "set_power",
    ]


async def test_source_names_and_disabled_sources(
    hass: HomeAssistant, fake_bridge: FakeBridge
) -> None:
    """Configured names; a disabled source picked at a keypad shows as Source N."""
    options = default_options()
    options[CONF_SOURCES]["2"]["name"] = "Sonos"
    options[CONF_SOURCES]["6"]["enabled"] = False
    await _setup(hass, fake_bridge, options)
    entity_id = _entity_id(hass, "media_player", "zone1")

    await fake_bridge.set_zone(1, power=True, source=2)
    await _wait_for(
        lambda: _state(hass, entity_id).attributes.get(ATTR_INPUT_SOURCE) == "Sonos"
    )
    assert _state(hass, entity_id).attributes[ATTR_INPUT_SOURCE_LIST] == [
        "Source 1",
        "Sonos",
        "Source 3",
        "Source 4",
        "Source 5",
    ]
    await fake_bridge.set_zone(1, source=6)
    await _wait_for(
        lambda: _state(hass, entity_id).attributes.get(ATTR_INPUT_SOURCE) == "Source 6"
    )

    with pytest.raises(ServiceValidationError) as err:
        await hass.services.async_call(
            "media_player",
            "select_source",
            {ATTR_ENTITY_ID: entity_id, ATTR_INPUT_SOURCE: "Source 6"},
            blocking=True,
        )
    assert err.value.translation_key == "unknown_source"

    await hass.services.async_call(
        "media_player",
        "select_source",
        {ATTR_ENTITY_ID: entity_id, ATTR_INPUT_SOURCE: "Sonos"},
        blocking=True,
    )
    await _wait_for(lambda: fake_bridge.zones[1].source == 2)


async def test_numbers(hass: HomeAssistant, fake_bridge: FakeBridge) -> None:
    """Tone values pass through; turn-on volume is shown x2 as a percentage."""
    await _setup(hass, fake_bridge)
    bass = _entity_id(hass, "number", "zone3_bass")
    tov = _entity_id(hass, "number", "zone3_turn_on_volume")
    assert float(_state(hass, tov).state) == 40  # fake default raw 20
    assert _state(hass, tov).attributes["unit_of_measurement"] == "%"

    await hass.services.async_call(
        "number", "set_value", {ATTR_ENTITY_ID: bass, "value": -4}, blocking=True
    )
    await _wait_for(lambda: float(_state(hass, bass).state) == -4)
    assert fake_bridge.zones[3].bass == -4

    await hass.services.async_call(
        "number", "set_value", {ATTR_ENTITY_ID: tov, "value": 70}, blocking=True
    )
    await _wait_for(lambda: float(_state(hass, tov).state) == 70)
    assert fake_bridge.zones[3].turn_on_volume == 35

    balance = _entity_id(hass, "number", "zone3_balance")
    await fake_bridge.set_zone(3, balance=-10)
    await _wait_for(lambda: float(_state(hass, balance).state) == -10)


async def test_loudness_switch(hass: HomeAssistant, fake_bridge: FakeBridge) -> None:
    """Loudness on and off."""
    await _setup(hass, fake_bridge)
    entity_id = _entity_id(hass, "switch", "zone4_loudness")
    assert _state(hass, entity_id).state == STATE_OFF
    await hass.services.async_call(
        "switch", "turn_on", {ATTR_ENTITY_ID: entity_id}, blocking=True
    )
    await _wait_for(lambda: _state(hass, entity_id).state == STATE_ON)
    await hass.services.async_call(
        "switch", "turn_off", {ATTR_ENTITY_ID: entity_id}, blocking=True
    )
    await _wait_for(lambda: _state(hass, entity_id).state == STATE_OFF)


async def test_buttons(hass: HomeAssistant, fake_bridge: FakeBridge) -> None:
    """All Zones Off turns everything off; Resync sends refresh for all zones."""
    await _setup(hass, fake_bridge)
    await fake_bridge.set_zone(1, power=True)
    await fake_bridge.set_zone(5, power=True)
    zone5 = _entity_id(hass, "media_player", "zone5")
    await _wait_for(lambda: _state(hass, zone5).state == STATE_ON)

    await hass.services.async_call(
        "button",
        "press",
        {ATTR_ENTITY_ID: _entity_id(hass, "button", "all_off")},
        blocking=True,
    )
    await _wait_for(lambda: _state(hass, zone5).state == STATE_OFF)

    await hass.services.async_call(
        "button",
        "press",
        {ATTR_ENTITY_ID: _entity_id(hass, "button", "resync")},
        blocking=True,
    )
    assert fake_bridge.commands[-1]["cmd"] == "refresh"
    assert "zone" not in fake_bridge.commands[-1]


async def test_entities_disabled_by_default_work_once_enabled(
    hass: HomeAssistant, fake_bridge: FakeBridge
) -> None:
    """All Zones On sends its command; counters follow link pushes, link up or down."""
    entry = await _setup(hass, fake_bridge)
    all_on = _entity_id(hass, "button", "all_on")
    timeouts = _entity_id(hass, "sensor", "timeouts")
    registry = er.async_get(hass)
    for entity_id in (all_on, timeouts):
        registry.async_update_entity(entity_id, disabled_by=None)
    assert await hass.config_entries.async_reload(entry.entry_id)
    await hass.async_block_till_done()

    await hass.services.async_call(
        "button", "press", {ATTR_ENTITY_ID: all_on}, blocking=True
    )
    assert fake_bridge.commands[-1]["cmd"] == "all_on"

    assert _state(hass, timeouts).state == "0"
    assert _state(hass, timeouts).attributes["state_class"] == "total_increasing"
    fake_bridge.stats["timeouts"] = 5
    await fake_bridge.set_link(False)
    await _wait_for(lambda: _state(hass, timeouts).state == "5")


async def test_link_down(hass: HomeAssistant, fake_bridge: FakeBridge) -> None:
    """Link down: zones and buttons unavailable, the link sensor reads off."""
    await _setup(hass, fake_bridge)
    media = _entity_id(hass, "media_player", "zone1")
    link = _entity_id(hass, "binary_sensor", "rnet_link")
    button = _entity_id(hass, "button", "all_off")

    await fake_bridge.set_link(False)
    await _wait_for(lambda: _state(hass, link).state == STATE_OFF)
    assert _state(hass, media).state == STATE_UNAVAILABLE
    assert _state(hass, button).state == STATE_UNAVAILABLE

    await fake_bridge.set_link(True)
    await _wait_for(lambda: _state(hass, media).state != STATE_UNAVAILABLE)


async def test_zone_not_polled_is_unavailable(
    hass: HomeAssistant, fake_bridge: FakeBridge
) -> None:
    """valid:false (not polled yet) makes that zone's entities unavailable."""
    fake_bridge.zones[6].valid = False
    await _setup(hass, fake_bridge)
    assert _state(hass, _entity_id(hass, "media_player", "zone6")).state == (
        STATE_UNAVAILABLE
    )
    assert _state(hass, _entity_id(hass, "number", "zone6_bass")).state == (
        STATE_UNAVAILABLE
    )
    assert _state(hass, _entity_id(hass, "media_player", "zone5")).state == STATE_OFF


async def test_unavailable_while_disconnected(
    hass: HomeAssistant, fake_bridge: FakeBridge
) -> None:
    """A dropped connection makes everything unavailable until it reconnects."""
    with patch("custom_components.rnet_bridge.coordinator.RECONNECT_MIN_S", 0.3):
        await _setup(hass, fake_bridge)
        media = _entity_id(hass, "media_player", "zone1")
        link = _entity_id(hass, "binary_sensor", "rnet_link")
        await fake_bridge.drop_clients()
        await _wait_for(lambda: _state(hass, media).state == STATE_UNAVAILABLE)
        assert _state(hass, link).state == STATE_UNAVAILABLE
        await _wait_for(lambda: _state(hass, media).state != STATE_UNAVAILABLE)


async def test_command_error_is_raised(
    hass: HomeAssistant, fake_bridge: FakeBridge
) -> None:
    """A bridge error surfaces as a translated HomeAssistantError."""
    await _setup(hass, fake_bridge)
    entity_id = _entity_id(hass, "number", "zone1_bass")
    fake_bridge.link_up = False  # without a push, the entity still looks available
    with pytest.raises(HomeAssistantError) as err:
        await hass.services.async_call(
            "number",
            "set_value",
            {ATTR_ENTITY_ID: entity_id, "value": 1},
            blocking=True,
        )
    assert err.value.translation_key == "command_link_down"


async def test_busy_bridge_is_raised(
    hass: HomeAssistant, fake_bridge: FakeBridge
) -> None:
    """A full command queue on the bridge has its own message."""
    await _setup(hass, fake_bridge)
    with (
        patch.object(fake_bridge, "_apply", return_value="busy"),
        pytest.raises(HomeAssistantError) as err,
    ):
        await hass.services.async_call(
            "button",
            "press",
            {ATTR_ENTITY_ID: _entity_id(hass, "button", "all_off")},
            blocking=True,
        )
    assert err.value.translation_key == "command_busy"


async def test_unanswered_command_times_out(
    hass: HomeAssistant, fake_bridge: FakeBridge
) -> None:
    """A command the bridge never answers fails instead of hanging."""
    await _setup(hass, fake_bridge)
    with (
        patch.object(fake_bridge, "_handle", AsyncMock()),
        patch("custom_components.rnet_bridge.api.COMMAND_TIMEOUT_S", 0.05),
        pytest.raises(HomeAssistantError) as err,
    ):
        await hass.services.async_call(
            "button",
            "press",
            {ATTR_ENTITY_ID: _entity_id(hass, "button", "all_off")},
            blocking=True,
        )
    assert err.value.translation_key == "command_timeout"
