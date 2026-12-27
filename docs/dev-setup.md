# Dev setup (Windows)

Everything needed to run every test suite and build the firmware on Windows. The firmware tools run on Windows
itself. The integration's checks run in Docker, because Home Assistant imports `fcntl`, which Windows doesn't have.

The commands are for **Git Bash**, from the repo root unless they say otherwise.

## Tools

| Tool | Install | For |
|---|---|---|
| [uv](https://docs.astral.sh/uv/) | See its site | Installing PlatformIO |
| PlatformIO 6.2.0 | `uv tool install platformio==6.2.0` | Firmware builds and tests, as `pio`. The version matches `ci.yml` |
| WinLibs g++ | `winget install BrechtSanders.WinLibs.POSIX.UCRT` | Host compiler for the native firmware tests |
| Docker Desktop | See its site | Integration tests, ruff and mypy |
| OpenSCAD 2021.01 | See its site | Only for the enclosure. It installs to `C:\Program Files\OpenSCAD\openscad.exe`, not on PATH |

Open a new terminal after installing, so the PATH changes apply. `pio --version` and `g++ --version` should both work.

## Firmware

```bash
cd firmware
pio test -e native          # unit tests, on the PC
pio run -e esp32            # device firmware
pio run -e esp32-console    # bring-up console (CI builds it too)
```

With a board on USB, `pio device list` shows its port (a CH340). The number can change between sessions.

```bash
pio run -e esp32 -t upload
pio device monitor -b 115200
```

In the monitor, type `help` for the device firmware's USB commands. To check the
[status light](../README.md#status-light) without causing real faults, type `led` and a state:

| Command | Previews |
|---|---|
| `led updating` | Updating or restarting |
| `led portal` | The setup portal is open |
| `led starting` | Starting |
| `led no-network` | No network |
| `led link-down` | The bridge can't reach the controller |
| `led no-client` | Nothing is connected to the bridge |
| `led well` | All is well |

A preview hides everything else, including a real update, until `led auto` or a reboot.

## Integration

The Python packages live in Docker volumes, so they are installed once. The image is `python:3.14`, which has the
compiler some of them need. `MSYS_NO_PATHCONV=1` stops Git Bash from rewriting the container paths, and `pwd -W`
gives Docker a Windows path.

### Current Home Assistant

Create the volume. Repeat this when `requirements_test.txt` changes:

```bash
MSYS_NO_PATHCONV=1 docker run --rm -v rnet-bridge-venv:/venv -v "$(pwd -W):/src" -w /src python:3.14 \
  bash -c "python -m venv /venv && /venv/bin/pip install -r requirements_test.txt"
```

Run the tests:

```bash
MSYS_NO_PATHCONV=1 docker run --rm -v rnet-bridge-venv:/venv -v "$(pwd -W):/src" -w /src python:3.14 \
  /venv/bin/pytest tests/
```

Run ruff and mypy:

```bash
MSYS_NO_PATHCONV=1 docker run --rm -v rnet-bridge-venv:/venv -v "$(pwd -W):/src" -w /src python:3.14 \
  bash -c ". /venv/bin/activate && ruff check . && ruff format --check . && mypy custom_components/rnet_bridge tools"
```

### Oldest supported Home Assistant

CI also runs the tests on the minimum version in `hacs.json`. The plugin version here must match the
`integration-minimum` job in `.github/workflows/ci.yml`:

```bash
MSYS_NO_PATHCONV=1 docker run --rm -v rnet-bridge-venv-min:/venv python:3.14 \
  bash -c "python -m venv /venv && /venv/bin/pip install pytest-homeassistant-custom-component==0.13.317"
MSYS_NO_PATHCONV=1 docker run --rm -v rnet-bridge-venv-min:/venv -v "$(pwd -W):/src" -w /src python:3.14 \
  /venv/bin/pytest tests/
```

HACS and hassfest validation run only in GitHub Actions (`validate.yml`).

## Tools without hardware

`tools/fake_bridge.py` stands in for a bridge. It and `tools/rnet_cli.py` run on Windows with Python 3.14:

```bash
pip install -r tools/requirements.txt
python tools/fake_bridge.py --port 8080
```
