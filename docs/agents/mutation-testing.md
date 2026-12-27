# Mutation testing

Run by hand, never in CI. Commands are for Git Bash, from the repo root. Reports go to `.mutation/` (git-ignored), and
each run replaces the last one for its area.

## Firmware libraries (`firmware/lib/`)
Tool: Mull 0.40.0 with Clang 19, in Docker (`firmware/mutation/`). `firmware/src/` has no native tests, so it isn't covered.
- Setup, and after any change in `firmware/mutation/`: `docker build -t rnet-bridge-mull firmware/mutation`
- One file or folder:
  ```bash
  MSYS_NO_PATHCONV=1 docker run --rm -v "$(pwd -W)/firmware:/src:ro" -v "$(pwd -W)/.mutation:/out" \
    rnet-bridge-mull lib/rnet/rnet_codec.cpp
  ```
- Changed files: pass each changed file to the one-file command
- Whole area: the same command with `lib/`
- Narrow tests: rarely needed, as every suite runs in seconds. To narrow, add suite names: `lib/rnet/rnet_codec.cpp test_codec`.
  For `red-check`: `cd firmware && pio test -e native -f test_codec`
- Survivors: printed at the end, as `file:line:column`
- Killed by: `.mutation/killed.txt`; complete, except for suites the mutant crashed or hung (`exit -1`)
- Worktree prep: `cd firmware && pio pkg install -e native`
- Cost: ~8 s for one file; whole area ≈ 35 s
- In place: no
- Gotchas:
  - The image pins its own ArduinoJson and Unity. Keep them at the versions `pio test -e native` uses.
  - It builds with Clang, not the g++ PlatformIO uses.

## Integration (`custom_components/rnet_bridge/`)
Tool: mutmut 3.10.0, in Docker (`tools/mutation/`)
- Setup, and when a requirements file changes:
  ```bash
  MSYS_NO_PATHCONV=1 docker run --rm -v rnet-bridge-venv-mutmut:/venv -v "$(pwd -W):/src" -w /src python:3.14 \
    bash -c "python -m venv /venv && /venv/bin/pip install -r tools/mutation/requirements.txt"
  ```
- One file or folder (module names, several allowed):
  ```bash
  MSYS_NO_PATHCONV=1 docker run --rm -v rnet-bridge-venv-mutmut:/venv -v "$(pwd -W):/src:ro" \
    -v "$(pwd -W)/.mutation:/out" python:3.14 bash /src/tools/mutation/run.sh number
  ```
- Changed files: pass each changed module to the one-file command
- Whole area: the same command with no module
- Narrow tests: automatic; each mutant runs only the tests that reach its function. For `red-check`, use the pytest
  command in `docs/dev-setup.md` with test files or `file::test` names
- Survivors: `.mutation/survivors.diff`; every verdict is in `.mutation/results.txt`
- Killed by: not in the report. For one mutant, `run.sh --killers <mutant>` lists them; complete, ~1 min
- Worktree prep: the "Create the volume" command in `docs/dev-setup.md`. Worktrees share the volume, so skip it if
  `rnet-bridge-venv` exists and `requirements_test.txt` hasn't changed
- Cost: ~1,680 mutants × ~1 s; whole area ≈ 30 min (estimated)
- In place: no
- Gotchas:
  - mutmut skips decorated functions, including everything under `@callback`. A module with nothing else, such as
    `services.py`, stops with "could not find any test case for any mutant". Mutate those by hand.
  - `JOBS` (default 8) sets how many mutants run at once: add `-e JOBS=4` before the image name. At 20 it used every core.

## Tools (`tools/`)
Tool: none: mutation-test mutates by hand
- Narrow tests: `tests/test_soak_monitor.py` covers `soak_monitor.py`. `fake_bridge.py` is the tests' own stand-in for a bridge
- Worktree prep: as for the integration
