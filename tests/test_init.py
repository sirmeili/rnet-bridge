"""Setup, unload, the controller device, pushes, reconnect and command errors."""

from __future__ import annotations

import asyncio
from collections.abc import Callable
from types import SimpleNamespace
from unittest.mock import AsyncMock, patch

from homeassistant.config_entries import ConfigEntryState
from homeassistant.const import CONF_TOKEN, MAJOR_VERSION, MINOR_VERSION
from homeassistant.core import HomeAssistant
from homeassistant.exceptions import HomeAssistantError
from homeassistant.helpers import device_registry as dr
import pytest

from custom_components.rnet_bridge.api import RnetBridgeConnectionError
from custom_components.rnet_bridge.const import DOMAIN

from .conftest import BRIDGE_ID, FakeBridge, make_entry


async def _wait_for(predicate: Callable[[], bool], within: float = 3.0) -> None:
    """Poll coordinator state set by pushes (no event to wait on)."""
    async with asyncio.timeout(within):
        while not predicate():  # noqa: ASYNC110
            await asyncio.sleep(0.02)


async def test_setup_and_unload(hass: HomeAssistant, fake_bridge: FakeBridge) -> None:
    """The entry loads, registers the controller device, and unloads cleanly."""
    entry = make_entry(fake_bridge.port)
    entry.add_to_hass(hass)
    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()
    assert entry.state is ConfigEntryState.LOADED

    # Works on the hacs.json minimum (2026.3) and current releases alike.
    devices = dr.async_entries_for_config_entry(dr.async_get(hass), entry.entry_id)
    by_id = {next(iter(d.identifiers))[1]: d for d in devices}
    assert set(by_id) == {BRIDGE_ID} | {f"{BRIDGE_ID}_zone{z}" for z in range(1, 7)}
    device = by_id[BRIDGE_ID]
    assert device.identifiers == {(DOMAIN, BRIDGE_ID)}
    # Zone devices hang off the controller (via_device / via_device_id by HA version).
    zone1 = by_id[f"{BRIDGE_ID}_zone1"]
    assert zone1.via_device_id == device.id
    assert zone1.name == "Zone 1"
    # suggested_area is only set before HA 2026.9, which deprecates it.
    if (MAJOR_VERSION, MINOR_VERSION) < (2026, 9):
        assert zone1.suggested_area == "Zone 1"
    assert device.name == "Russound Controller"
    assert device.model == "RNET Bridge"
    assert device.sw_version == "0.0.0-fake"
    assert device.configuration_url == f"http://127.0.0.1:{fake_bridge.port}/"

    coordinator = entry.runtime_data
    data = coordinator.data
    assert data.connected
    assert data.available
    assert sorted(data.zones) == [1, 2, 3, 4, 5, 6]

    assert await hass.config_entries.async_unload(entry.entry_id)
    await hass.async_block_till_done()
    assert entry.state is ConfigEntryState.NOT_LOADED
    assert not coordinator.client.connected


async def test_setup_not_ready(hass: HomeAssistant, fake_bridge: FakeBridge) -> None:
    """Bridge unreachable at startup: retry later."""
    port = fake_bridge.port
    await fake_bridge.stop()
    entry = make_entry(port)
    entry.add_to_hass(hass)
    await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()
    assert entry.state is ConfigEntryState.SETUP_RETRY


@pytest.mark.parametrize(
    ("token", "proto"),
    [(None, 1), ("wrong", 1), (None, 2)],
    ids=["none", "wrong", "proto"],
)
async def test_setup_error(
    hass: HomeAssistant, fake_bridge: FakeBridge, token: str | None, proto: int
) -> None:
    """Bad token or another proto: a setup error the user must fix."""
    fake_bridge.proto = proto
    if proto == 1:
        fake_bridge.token = "s3cret"
    entry = make_entry(fake_bridge.port, **({CONF_TOKEN: token} if token else {}))
    entry.add_to_hass(hass)
    await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()
    assert entry.state is ConfigEntryState.SETUP_ERROR


async def test_setup_with_token(hass: HomeAssistant, fake_bridge: FakeBridge) -> None:
    """The stored token is sent."""
    fake_bridge.token = "s3cret"
    entry = make_entry(fake_bridge.port, **{CONF_TOKEN: "s3cret"})
    entry.add_to_hass(hass)
    assert await hass.config_entries.async_setup(entry.entry_id)
    await hass.async_block_till_done()
    assert entry.state is ConfigEntryState.LOADED


async def test_pushes_update_coordinator(
    hass: HomeAssistant, fake_bridge: FakeBridge
) -> None:
    """Keypad changes and link changes reach the coordinator."""
    entry = make_entry(fake_bridge.port)
    entry.add_to_hass(hass)
    assert await hass.config_entries.async_setup(entry.entry_id)
    coordinator = entry.runtime_data

    await fake_bridge.set_zone(4, power=True, volume=33)
    await _wait_for(lambda: coordinator.data.zones[4].volume == 33)
    assert coordinator.data.zones[4].power

    await fake_bridge.set_link(False)
    await _wait_for(lambda: not coordinator.data.link.up)
    assert coordinator.data.connected
    assert not coordinator.data.available


async def test_reconnects_after_drop(
    hass: HomeAssistant, fake_bridge: FakeBridge
) -> None:
    """A dropped connection marks the bridge unavailable, then reconnects."""
    entry = make_entry(fake_bridge.port)
    entry.add_to_hass(hass)
    with patch("custom_components.rnet_bridge.coordinator.RECONNECT_MIN_S", 0.05):
        assert await hass.config_entries.async_setup(entry.entry_id)
        coordinator = entry.runtime_data
        await fake_bridge.drop_clients()
        await _wait_for(lambda: not coordinator.data.connected)
        await _wait_for(lambda: coordinator.data.connected)
    # State changed while away is picked up from the new snapshot.
    await fake_bridge.set_zone(2, volume=11)
    await _wait_for(lambda: coordinator.data.zones[2].volume == 11)


async def _reconnect_delays(
    hass: HomeAssistant, fake_bridge: FakeBridge, count: int
) -> list[float]:
    """Drop the connection and record the first `count` waits, without waiting."""
    delays: list[float] = []
    done = asyncio.Event()

    async def sleep(delay: float) -> None:
        delays.append(delay)
        if len(delays) == count:
            done.set()
            await asyncio.Event().wait()  # hold here until the entry unloads

    with patch(
        "custom_components.rnet_bridge.coordinator.asyncio",
        SimpleNamespace(sleep=sleep),
    ):
        await fake_bridge.drop_clients()
        await asyncio.wait_for(done.wait(), 5)
    return delays


async def test_reconnect_backoff_and_address_lookup(
    hass: HomeAssistant, fake_bridge: FakeBridge, mock_zeroconf_and_lookup: AsyncMock
) -> None:
    """Waits double from 1 s to 60 s; every third failure looks for a new address."""
    entry = make_entry(fake_bridge.port)
    entry.add_to_hass(hass)
    assert await hass.config_entries.async_setup(entry.entry_id)
    with patch.object(
        entry.runtime_data.client,
        "connect",
        AsyncMock(side_effect=RnetBridgeConnectionError("no answer")),
    ):
        delays = await _reconnect_delays(hass, fake_bridge, 9)
    assert delays == [1, 2, 4, 8, 16, 32, 60, 60, 60]
    assert mock_zeroconf_and_lookup.await_count == 2  # after failures 3 and 6 of 8
    assert await hass.config_entries.async_unload(entry.entry_id)


@pytest.mark.parametrize(
    "refusal",
    [{"token": "s3cret"}, {"proto": 2}],
    ids=["token", "proto"],
)
async def test_refused_reconnect_retries_every_60_s(
    hass: HomeAssistant, fake_bridge: FakeBridge, refusal: dict[str, str | int]
) -> None:
    """A bridge that answers but refuses us is retried slowly, not with backoff."""
    entry = make_entry(fake_bridge.port)
    entry.add_to_hass(hass)
    assert await hass.config_entries.async_setup(entry.entry_id)
    for name, value in refusal.items():
        setattr(fake_bridge, name, value)
    assert await _reconnect_delays(hass, fake_bridge, 4) == [1, 60, 60, 60]
    assert await hass.config_entries.async_unload(entry.entry_id)


async def test_send_command(hass: HomeAssistant, fake_bridge: FakeBridge) -> None:
    """Commands go through; errors become translated HomeAssistantErrors."""
    entry = make_entry(fake_bridge.port)
    entry.add_to_hass(hass)
    assert await hass.config_entries.async_setup(entry.entry_id)
    coordinator = entry.runtime_data

    await coordinator.async_send("set_volume", 1, 25)
    await _wait_for(lambda: coordinator.data.zones[1].volume == 25)

    with pytest.raises(HomeAssistantError) as err:
        await coordinator.async_send("set_volume", 1, 99)
    assert err.value.translation_key == "command_invalid"

    await fake_bridge.set_link(False)
    with pytest.raises(HomeAssistantError) as err:
        await coordinator.async_send("set_power", 1, True)
    assert err.value.translation_key == "command_link_down"

    await coordinator.client.close()
    with pytest.raises(HomeAssistantError) as err:
        await coordinator.async_send("refresh")
    assert err.value.translation_key == "not_connected"
