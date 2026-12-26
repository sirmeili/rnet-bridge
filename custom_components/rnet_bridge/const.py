"""Constants for the Russound RNET Bridge integration."""

from __future__ import annotations

from typing import Final

DOMAIN: Final = "rnet_bridge"

# docs/protocol.md
SUPPORTED_PROTO: Final = 1
DEFAULT_PORT: Final = 80
NUM_ZONES: Final = 6
NUM_SOURCES: Final = 6
MAX_VOLUME: Final = 50  # raw volume / turn-on volume; keypads show x2 (0-100)
MIN_TONE: Final = -10  # bass, treble, balance
MAX_TONE: Final = 10

CONF_ZONES: Final = "zones"
CONF_SOURCES: Final = "sources"
CONF_ENABLED: Final = "enabled"

# Commands wait this long for their `result`.
# The bridge has no timeout error: `ok` means sent,
# so it never waits for the controller to answer a command.
COMMAND_TIMEOUT_S: Final = 5.0
CONNECT_TIMEOUT_S: Final = 10.0
# The bridge sends `link` at least every 30 s (docs/protocol.md), so silence for more
# than two of those means the connection is dead.
LISTEN_TIMEOUT_S: Final = 75.0

# Reconnect backoff.
RECONNECT_MIN_S: Final = 1.0
RECONNECT_MAX_S: Final = 60.0
# After this many failed reconnects in a row (and every as many after), look the
# bridge up over mDNS in case its address changed and the rediscovery was missed.
MOVED_CHECK_EVERY: Final = 3

MANUFACTURER: Final = "Russound"
CONTROLLER_NAME: Final = "Russound Controller"
CONTROLLER_MODEL: Final = "RNET Bridge"
