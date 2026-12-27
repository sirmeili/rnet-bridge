#!/usr/bin/env bash
# Mutation testing for the integration. Runs in the python:3.14 container, with the repo at /src (read-only)
# and the report written to /out. Usage: docs/agents/mutation-testing.md.
#   run.sh <module>...           e.g. run.sh discovery api    default: every module
#   run.sh --killers <mutant>    every test that catches one mutant, named as in results.txt
# JOBS sets how many mutants run at once (default 8).
set -euo pipefail

export PATH=/venv/bin:$PATH
mkdir /work && cd /work
cp -r /src/{pyproject.toml,custom_components,tools,tests} .

run_mutmut() {
  mutmut run --max-children "${JOBS:-8}" "$@" > /out/run.log 2>&1 && return
  tr '\r' '\n' < /out/run.log | tail -8
  exit 1
}

if [ "${1:-}" = --killers ]; then
  mutant=${2:?usage: run.sh --killers <mutant>}
  run_mutmut "$mutant"
  mapfile -t tests < <(mutmut tests-for-mutant "$mutant")
  cd mutants
  MUTANT_UNDER_TEST=$mutant pytest -q -p no:cacheprovider --show-capture=no --tb=line "${tests[@]}"
  exit
fi

modules=("$@")
[ $# -gt 0 ] || modules=(custom_components/rnet_bridge/*.py)
patterns=()
for m in "${modules[@]}"; do
  m=$(basename "$m" .py)
  [ -e "custom_components/rnet_bridge/$m.py" ] || { echo "no such module: $m" >&2; exit 2; }
  # mutmut names the mutants of __init__.py after the package itself.
  if [ "$m" = __init__ ]; then patterns+=("custom_components.rnet_bridge.x*"); else patterns+=("custom_components.rnet_bridge.$m.*"); fi
done
run_mutmut "${patterns[@]}"

mutmut results --all true | sed 's/^ *//' | grep -v ': not checked$' > /out/results.txt
{ grep -v ': killed$' /out/results.txt || true; } | sed 's/: [^:]*$//' | xargs -r -P 8 -I{} sh -c 'mutmut show "$1" > "/tmp/$1.diff"' _ {}
find /tmp -name '*mutmut_*.diff' | sort -V | xargs -r cat > /out/survivors.diff
sed 's/.*: //' /out/results.txt | sort | uniq -c
