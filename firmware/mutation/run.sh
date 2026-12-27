#!/usr/bin/env bash
# Runs in the container (Dockerfile here), with firmware/ at /src (read-only) and reports written to /out.
# Usage: mutate <source under lib/, or "lib/"> [test suite...]    default: every suite
set -euo pipefail

target=${1:?usage: mutate lib/rnet/rnet_codec.cpp [test_codec ...]}
shift
cd /src
[ -e "$target" ] || { echo "no such file: firmware/$target" >&2; exit 2; }
suites=("$@")
[ ${#suites[@]} -gt 0 ] || suites=(test/test_*/)

build=/tmp/build
mkdir -p "$build"
export MULL_CONFIG=$build/mull.yml
printf "includePaths:\n  - '^/src/%s'\nquiet: true\n" "${target//./\\.}" > "$MULL_CONFIG"

flags=(-O0 -g -isystem /opt/ArduinoJson/src -isystem /opt/Unity/src -Ilib/rnet -Ilib/bridge -Iinclude)
mull=(-fpass-plugin=/usr/lib/mull-ir-frontend-19 -grecord-command-line)

pids=()
clang-19 "${flags[@]}" -c /opt/Unity/src/unity.c -o "$build/unity.o" & pids+=($!)
for f in lib/*/*.cpp; do
  clang++-19 -std=gnu++17 "${flags[@]}" "${mull[@]}" -c "$PWD/$f" -o "$build/$(basename "$f").o" & pids+=($!)
done
for s in "${suites[@]}"; do
  s=$(basename "$s")
  # The plugin is on here too: a header's inline code is compiled into the tests.
  clang++-19 -std=gnu++17 "${flags[@]}" "${mull[@]}" -c "$PWD/test/$s/$s.cpp" -o "$build/$s.o" & pids+=($!)
done
for p in "${pids[@]}"; do wait "$p"; done

rm -f /out/mull.sqlite /out/killed.txt
for s in "${suites[@]}"; do
  s=$(basename "$s")
  clang++-19 "$build/$s.o" "$build"/*.cpp.o "$build/unity.o" -o "$build/$s"
  "$build/$s" > "$build/$s.log" || { cat "$build/$s.log"; echo "$s fails without mutations" >&2; exit 1; }
  mull-runner --no-cache --allow-surviving --reporters SQLite --report-dir /out --report-name mull "$build/$s" \
    > "$build/mull.log" 2>&1 || { cat "$build/mull.log"; exit 1; }
done
[ -e /out/mull.sqlite ] || { echo "no mutants in $target" >&2; exit 1; }

# Unity runs every test even after a failure, so this names every test that caught the mutant. A mutant that
# crashed or hung a suite has no such list for it: those rows show the exit status instead.
sqlite3 -separator $'\t' /out/mull.sqlite "
  SELECT substr(filename, 6) || ':' || line_number || ':' || column_number, mutator, exit_status, stdout
  FROM mutant WHERE exit_status <> 0 ORDER BY filename, line_number, column_number, mutator" |
  awk -F'\t' '
    NF >= 4 { key = $1 " " $2; status = $3; line = $4; print key " (exit " status ")" }
    NF < 4  { line = $0 }
    line ~ /:FAIL/ { sub(/^\/src\//, "", line); print "    " line }' > /out/killed.txt
mull-reporter --allow-surviving --reporters IDE /out/mull.sqlite | sed 's|^/src/||'
