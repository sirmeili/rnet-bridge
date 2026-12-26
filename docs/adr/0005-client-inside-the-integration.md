# The bridge client lives inside the integration, with no PyPI package

The WebSocket client is part of the integration (`api.py`) and uses the `aiohttp` that Home Assistant already has.
The integration has no external requirements, so nothing outside this repo needs publishing. The cost is that it
can't go into Home Assistant core for now: that would need the client as a PyPI library. Getting into core was
not a goal for v1, and the integration is installed through HACS instead.
